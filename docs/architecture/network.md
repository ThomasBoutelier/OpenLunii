# Portable networking and Audiobookshelf

The client implements the V3 service boundary from ADR 0009 and the playable
model from ADR 0011. Playback and local progress storage can operate offline.
The simulator exercises the client through an in-memory server.

## Transport and polling

A caller owns one `ol_abs_t` per active client. Start Wi-Fi association, poll
until connected, start a client operation and call the port's `poll` from the
super-loop until `busy` clears. Read `status`, `http_status` and `result`
before starting the next operation. A successful begin reserves a handle.
An abort takes effect on poll. Client, receiver, writer and replay queue
storage must outlive the operation. Copy Wi-Fi credentials during connect if
they are needed after it returns.

A port advertises verified TLS support, maximum receive slice and indicative
throughput (zero means unknown). It delivers status and framing metadata before
any bytes, stops on callback errors, and reports completion exactly once.
A socket port can use `ol_http_build` and the incremental `ol_http_parser_t`
for fixed-length, chunked and close-delimited responses. The subset supports
one response per connection, a 512-byte line and 48 header/trailer fields.
It accepts a single chunked transfer coding. Compression and redirect following
are outside this subset.

| Implementation | Status and scope |
| --- | --- |
| In-memory ABS server | Host tests exercise Wi-Fi transitions, bearer authentication, pages, media, PATCH, byte ranges, abort, timeout, 401, 500 and connection loss. |
| Stock ESP-AT over SDIO | HYP per ADR 0009. Verify command availability, custom headers and streaming limits of AT+HTTPCLIENT. Evaluate manual HTTP via AT+CIPSTART "SSL" and AT+CIPSEND, including certificate provisioning, hostname validation, buffer limits and measured throughput. |
| Custom ESP firmware | Planned alternative implementing the same receiver and cancellation contract. |
| POSIX sockets | Optional future desktop adapter for a local HTTP server. |

## Catalogue and API assumptions

The offline fixture models bearer-authenticated `/api/libraries`, zero-based
`/api/libraries/{id}/items?limit=N&page=P`, expanded item details, and
`/api/me/progress/{itemId}` with an additional episode ID for podcasts.
The cover is an API path relative to the configured base. File downloads use
`/api/items/{itemId}/file/{ino}`. HYP pending a live ABS version check:
response variants, file and cover routes, PATCH handling of client-supplied
`lastUpdate`, and byte-range behavior. The caller can inspect the HTTP status
to distinguish authorization, missing items and retryable server failures.

Each detail has one parent item. A book has one playable spanning its file
segments in response order. Chapter times are absolute on that timeline. A
podcast's playables own slices of the shared file array. Each episode carries
its own ID and optional publication time (Unix seconds converted from ABS
milliseconds). Missing optional values use zero or empty text. An ID is
required for each item and episode. Local positions and durations use
milliseconds, PATCH times use decimal seconds, and progress uses millionths.

A frame stack tracks JSON structure across callbacks. jsmn validates quoted
scalar windows before escape decoding. Unknown description strings can pass
through without buffering. Limits per response are 12 rows, 12 playables, 16
files, 32 marks, 16 nesting levels and a 384-byte retained scalar window.
Over-capacity responses fail with OL_ERR_FULL and discard the partial result.
Page library listings to fit. A single oversized podcast detail currently
requires a smaller server-side projection or a future episode enumeration
endpoint.

## Progress and retry

1. Merge local and remote snapshots by latest update time. At equal times
   choose the furthest position, then the remote snapshot on an exact tie.
   Completion survives a merge if either side is finished. An explicit
   mark-unfinished action enqueues a fresh snapshot with the flag cleared.
2. On local edit, pass the last known server timestamp as the anchor.
   Enqueue assigns one plus the greater of that anchor and the persisted
   queue clock. The counter orders disconnected edits across reboots. Without
   an anchor, a later server timestamp can supersede an unanchored edit.
   Counter exhaustion returns OL_ERR_FULL.
3. Enqueue coalesces by item ID or item/episode pair. A full eight-entry
   queue retains its entries and rejects a new key. Use a dedicated slot
   store for /system/sync-queue.a and .b. Each change writes the alternate
   slot with a sequence, logical clock, fixed little-endian records and CRC32.
   The storage port reports success after durable sync. Reload selects the
   newest valid image across sequence wrap and ignores torn images.
4. Replay one snapshot at a time after the caller has resolved any remote
   conflict. A successful PATCH acknowledges the matching local revision.
   Network failure, failed durable acknowledgement or a newer edit keeps a
   pending entry. A lost acknowledgement permits repeated absolute PATCHes.

The download writer receives absolute offsets and must write each entire slice
or report an error. On retry, supply the durable partial file length for the
same item and file revision. The client requires a matching 206 range through
the final byte and verifies the received length. A 200 response to a resume
fails before writing. File identity/version tracking, durable length recovery
and publication of a completed file belong to the storage caller.

## RAM budget

With the default bounds, a Cortex-M7 client occupies about 15 KiB including
the result arrays, JSON state, request strings and 256-byte receive buffer.
The queue takes about 1.4 KiB and a socket HTTP parser about 0.6 KiB. Queue
load/commit also needs a 1,293-byte temporary image plus stack frames.
Allocate the client and queue in long-lived service storage. A socket port
must also budget its raw request and transport buffers. These are compile-time
object sizes; target stack high-water usage and transport buffers still need
measurement when the V3 port is integrated.

## Integration tests

An automated integration suite exercises the portable client code against a real
Audiobookshelf instance running inside a Docker container:

- **Server version**: Audiobookshelf 2.39.0 pinned by digest
  (`ghcr.io/advplyr/audiobookshelf@sha256:2a75a62a6f03133ec03a9464f925269fb97c9ccc2d044a469641d79297cf10ed`).
- **Prerequisites**: Docker and FFmpeg installed on the host. The suite is opt-in
  and separate from standard offline unit tests:
  ```sh
  make test-abs
  ```
  Set `OL_DOCKER_CONTEXT` in the environment if a non-default Docker context is required.

### Covered scenarios

1. **POSIX socket transport (`simulator/ports/posix_net.c`)**:
   Blocking TCP transport with socket-level connection and read timeouts (`SO_RCVTIMEO` / `SO_SNDTIMEO`).
2. **Authentication and headless API keys**:
   Server initialisation, root login, creation of headless API keys. Verification of
   valid authentication, rejected invalid keys, and expiration detection (mapping HTTP
   401/403 to `OL_ERR_AUTH`).
3. **Catalogue and media exploration**:
   Discovery of libraries (`book` and `podcast`), book details (2 audio files with
   chapter markers), and podcast details (3 episodes with unique IDs).
4. **File download and HTTP Range resumption**:
   Full file download verified bit-for-bit against the source audio file. Interrupted
   download (simulated interruption via `--max-bytes`), followed by resume using
   `Range: bytes=N-`, verifying byte-identical integrity.
5. **Progress tracking**:
   Bidirectional sync (`progress-put` and `progress-get`) for books and podcast episodes.
6. **Offline persistence and queue replay**:
   Enqueuing progress into dual-slot durable storage (`/progress.a` and `.b`),
   testing network suspension via `docker pause`, verifying queued retention during
   outage, and draining queue updates on `docker unpause`.
7. **Network error classification**:
   Distinct status codes for connection refused (`OL_ERR_COMM`), timeout
   (`OL_ERR_TIMEOUT`), truncated framing (`OL_ERR_FORMAT`), and auth errors (`OL_ERR_AUTH`).


### Findings against the real server (2026-12-15, Audiobookshelf 2.39.0)

- `POST /init` answers plain text (`OK`), not JSON.
- Audiobookshelf may mark a book **finished by itself** (and reset `currentTime` to 0) when an
  update leaves very little time remaining; with a 2 s test duration, a position of 1.6 s was
  stored as finished. Tests use realistic durations; the client must not assume that a PATCH
  is stored verbatim and should re-read progress after sync when it matters.
- Podcast episode progress uses `/api/me/progress/<itemId>/<episodeId>` and works as expected.
- Expired or invalid API keys answer 401: the client reports `OL_ERR_AUTH` via `ol_abs_status()`.
- A bug in the test driver (episode id detection by first character; UUIDs may start with a
  digit) made the episode test flaky; fixed by checking the whole argument. Five consecutive
  full runs passed (27 checks each).
