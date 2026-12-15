# 0011 — Media library model: audiobooks, podcasts, music

Status: accepted (2026-12-15). The on-device format v1 (audiobooks only,
`docs/architecture/storage-format.md`) stays supported.

## Context

Podcasts are a core feature; music and ambient sounds follow. The current
model assumes "a book made of chapters, one file per chapter". Audiobookshelf
(ABS) distinguishes `mediaType: "book"` (several audio files, chapters as
time marks across the concatenated timeline) and `mediaType: "podcast"`
(a container of episodes, each with its own file, duration, publication
date and progress).

## Decision

### Entities

| Entity | Kind | Key fields |
|---|---|---|
| Item | `AUDIOBOOK`, `PODCAST`, `ALBUM`, `COLLECTION` (ambient/noise set) | `id`, `kind`, `title`, `author`/`artist`, `cover`, `abs_id`, `added_at` |
| Playable | `AUDIOBOOK` (itself), `EPISODE`, `TRACK` | `id`, `parent_id`, `title`, `duration_ms`, `published_at` (Unix s, 0 = unknown), `segments[]`, `chapters[]` |
| Segment | audio file | `file`, `duration_ms` (timeline = concatenation of segments) |
| Chapter mark | optional | `title`, `start_ms` on the playable timeline (may fall inside a segment) |
| Progress | per **playable** id | `position_ms`, `finished`, `updated_at` (server time if known) + local sequence, `favorite` |

- An audiobook is a playable with N segments and M chapter marks
  (today's format is the special case N = M, one file per chapter).
- A podcast is an item whose playables are episodes (1 segment each,
  usually no chapters); listened/unlistened = `finished` + position.
- An album is an item whose playables are tracks.
- Progress is keyed by playable id (`<podcast-id>/<episode-id>` for
  episodes, matching ABS `/api/me/progress/<itemId>/<episodeId>`).

### On-device layout (format v2, additive)

```
/audiobooks/<id>/metadata.json        v1 or v2 ("kind": "audiobook")
/podcasts/<podcast-id>/podcast.json   title, author, cover, abs_id, retention
/podcasts/<podcast-id>/<episode-id>/episode.json + audio files
/music/<album-id>/album.json + tracks
/system/progress.a|b, /system/settings.a|b, /system/sync-queue.a|b
```

Large lists (episodes) are enumerated from the directory tree, never loaded
whole in RAM; summaries are bounded (`OL_*_MAX` constants).

### Podcast policies (later, documented now)

- Subscriptions mirrored from ABS; new episodes downloaded automatically
  (V3 Wi-Fi) or by the desktop sync tool (V2, USB).
- Retention per podcast: keep the N most recent unplayed, delete played
  episodes after D days, global disk quota; favourites never deleted.
- Private RSS feeds are handled by ABS (OpenLunii never stores feed
  credentials).

### Sync

- **V2:** desktop tool (`tools/sync/`, future) talks to ABS and writes the
  SD card in this format; it reads back `/system/progress.*` to push progress.
- **V3:** on-device client (`firmware/app/net/ol_abs`) over the original
  ESP-AT firmware (ADR 0009), offline-first queue of progress updates.
- Conflict rule: latest `updated_at` wins; ties → furthest position;
  `finished` only cleared by an explicit user action.

### Engine reuse

All kinds play through the same Media Engine (playlist of segments +
chapter marks) and Audio Engine; only the browsing UI differs per app.

## Consequences

- `ol_book_t` remains the audiobook view; a generic `ol_playable_t` will be
  introduced in architecture step 2 (ADR 0010), without breaking format v1.
- The ABS client must parse both media types from the start.
