/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_ABS_H
#define OL_ABS_H
#include "ol_net.h"
#include "progress/ol_progress.h"

#define OL_ABS_MAX_ID 64
#define OL_ABS_MAX_KEY (2 * OL_ABS_MAX_ID + 1)
#define OL_ABS_MAX_PLAYABLES 12
#define OL_ABS_MAX_ROWS 12
#define OL_ABS_MAX_CHAPTERS 32
#define OL_ABS_MAX_FILES 16
#define OL_ABS_MAX_DEPTH 16
#define OL_ABS_MAX_SCALAR 384
#define OL_ABS_MAX_PENDING 8

typedef struct {
    uint64_t current_ms, duration_ms, last_update_ms;
    uint32_t progress_ppm; /* Fraction in millionths. */
    bool finished;
} ol_abs_progress_t;

typedef enum { OL_ABS_UNKNOWN, OL_ABS_BOOK, OL_ABS_PODCAST } ol_abs_kind_t;
typedef struct {
    ol_abs_kind_t kind;
    char id[OL_ABS_MAX_ID+1], title[97], author[81];
    uint64_t duration_ms;
} ol_abs_row_t;
typedef struct { char title[97]; uint64_t start_ms, end_ms; } ol_abs_chapter_t;
typedef struct {
    char id[OL_ABS_MAX_ID+1], title[97];
    uint64_t duration_ms;
    uint64_t published_at; /* Unix seconds, zero when unavailable. */
    size_t first_segment, segment_count;
} ol_abs_playable_t;
typedef struct { uint64_t duration_ms; char ino[OL_ABS_MAX_ID+1], filename[129]; } ol_abs_file_t;
typedef struct {
    ol_abs_row_t rows[OL_ABS_MAX_ROWS];
    size_t count, chapter_count, file_count, playable_count;
    ol_abs_playable_t playables[OL_ABS_MAX_PLAYABLES];
    ol_abs_chapter_t chapters[OL_ABS_MAX_CHAPTERS];
    ol_abs_file_t files[OL_ABS_MAX_FILES];
    char cover[193];
    ol_abs_progress_t progress;
} ol_abs_result_t;

/* Commit the entire slice at its absolute offset or return an error. */
typedef struct {
    void *ctx;
    ol_status_t (*write)(void *, uint64_t offset, const uint8_t *, size_t);
} ol_abs_writer_t;
typedef enum { OL_ABS_LIBRARIES, OL_ABS_ITEMS, OL_ABS_DETAIL, OL_ABS_GET_PROGRESS,
               OL_ABS_PATCH, OL_ABS_DOWNLOAD } ol_abs_op_t;
typedef struct {
    unsigned context, phase, key;
    bool array;
} ol_abs_frame_t;
typedef struct {
    ol_abs_frame_t frames[OL_ABS_MAX_DEPTH];
    size_t depth, used;
    unsigned lex, hex_left;
    bool escape, root_done, list_seen, time_seen;
    char scalar[OL_ABS_MAX_SCALAR+1];
} ol_abs_json_t;
typedef struct ol_abs_queue ol_abs_queue_t;
typedef struct { char id[OL_ABS_MAX_KEY+1]; ol_abs_progress_t value; } ol_abs_pending_t;
typedef struct {
    ol_abs_queue_t *replay_queue;
    ol_abs_pending_t sent;
    ol_net_port_t net;
    ol_net_handle_t handle;
    ol_net_request_t request;
    ol_net_receiver_t receiver;
    ol_net_header_t headers[3];
    char base[193], bearer[320], url[448], body[256], range[48];
    uint8_t buffer[256];
    ol_abs_result_t result;
    ol_abs_json_t json;
    ol_abs_op_t op;
    ol_status_t status; /* Final when busy clears. */
    unsigned http_status;
    bool busy, expected_known;
    uint64_t offset, expected;
    ol_abs_writer_t writer;
} ol_abs_t;

ol_status_t ol_abs_init(ol_abs_t *, ol_net_port_t, const char *base, const char *token);
/* Map HTTP 401/403 to OL_ERR_AUTH, HTTP 404 to OL_ERR_NOT_FOUND, or return c->status.
 * Returns OL_ERR_BUSY while the client is busy. */
ol_status_t ol_abs_status(const ol_abs_t *);
/* Update bearer token for subsequent requests without full re-initialisation. */
ol_status_t ol_abs_set_token(ol_abs_t *, const char *token);
ol_status_t ol_abs_libraries(ol_abs_t *);
ol_status_t ol_abs_items(ol_abs_t *, const char *library, unsigned limit, unsigned page);
ol_status_t ol_abs_detail(ol_abs_t *, const char *item);
/* Progress keys contain either an item ID or an item ID / episode ID pair. */
ol_status_t ol_abs_get_progress(ol_abs_t *, const char *item);
ol_status_t ol_abs_patch(ol_abs_t *, const char *item, const ol_abs_progress_t *);
ol_status_t ol_abs_download(ol_abs_t *, const char *item, const char *ino,
                            uint64_t offset, ol_abs_writer_t);
ol_abs_progress_t ol_abs_merge_progress(ol_abs_progress_t local, ol_abs_progress_t remote);
uint64_t ol_abs_next_stamp(uint64_t last_local, uint64_t last_server);

struct ol_abs_queue {
    ol_slot_store_t store;
    ol_abs_pending_t entries[OL_ABS_MAX_PENDING];
    unsigned count, slot;
    uint32_t sequence;
    uint64_t clock_ms;
};
ol_status_t ol_abs_queue_load(ol_abs_queue_t *, ol_slot_store_t);
/* Stamp a local change after the queue clock and the supplied server anchor. */
ol_status_t ol_abs_enqueue(ol_abs_queue_t *, const char *playable_key, ol_abs_progress_t value);
/* Replay the oldest snapshot. A failed transfer leaves it queued. */
ol_status_t ol_abs_replay(ol_abs_t *, ol_abs_queue_t *);
/* Acknowledge the exact snapshot after a successful PATCH. */
ol_status_t ol_abs_ack(ol_abs_queue_t *, const ol_abs_pending_t *sent);
#endif
