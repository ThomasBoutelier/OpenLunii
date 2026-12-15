/* SPDX-License-Identifier: GPL-3.0-only */
#include "net/ol_abs.h"
#include "posix_net.h"
#include "ports/host_ports.h"
#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    const char *server;
    const char *token;
    uint32_t timeout_ms;
    const char *cmd;
    uint64_t max_bytes;
    bool has_max_bytes;
} ol_cli_options_t;

typedef struct {
    FILE *fp;
    uint64_t max_bytes;
    uint64_t total_written;
    bool limit_hit;
} ol_file_writer_ctx_t;

static const char *ol_status_name(ol_status_t st, unsigned http_st)
{
    if (http_st == 401 || http_st == 403 || st == OL_ERR_AUTH) return "AUTH_ERROR";
    if (http_st == 404 || st == OL_ERR_NOT_FOUND) return "NOT_FOUND";
    if (st == OL_OK) return "OK";
    if (st == OL_ERR_TIMEOUT) return "TIMEOUT";
    if (st == OL_ERR_COMM) return "NET_ERROR";
    if (st == OL_ERR_FORMAT) return "FORMAT_ERROR";
    if (st == OL_ERR_STATE) return "STATE_ERROR";
    if (st == OL_ERR_FULL) return "FULL_ERROR";
    if (st == OL_ERR_BUSY) return "BUSY";
    if (st == OL_ERR_IO) return "IO_ERROR";
    return "ERROR";
}

static void ol_print_status(const ol_abs_t *c)
{
    ol_status_t st = ol_abs_status(c);
    printf("STATUS=%s\n", ol_status_name(st, c->http_status));
    printf("CODE=%d\n", (int)st);
    printf("HTTP_STATUS=%u\n", c->http_status);
}

static void ol_wait_client(ol_abs_t *c)
{
    while (c->busy) {
        c->net.poll(c->net.ctx);
    }
}

static ol_status_t ol_download_write(void *ctx, uint64_t offset, const uint8_t *buf, size_t len)
{
    ol_file_writer_ctx_t *w = (ol_file_writer_ctx_t *)ctx;
    if (!w || !w->fp) return OL_ERR_IO;

    if (w->max_bytes > 0 && w->total_written >= w->max_bytes) {
        w->limit_hit = true;
        return OL_ERR_IO;
    }

    size_t to_write = len;
    if (w->max_bytes > 0 && w->total_written + to_write > w->max_bytes) {
        to_write = (size_t)(w->max_bytes - w->total_written);
        w->limit_hit = true;
    }

    if (fseek(w->fp, (long)offset, SEEK_SET) != 0) return OL_ERR_IO;
    size_t written = fwrite(buf, 1, to_write, w->fp);
    fflush(w->fp);
    if (written != to_write) return OL_ERR_IO;

    w->total_written += written;
    if (w->limit_hit) return OL_ERR_IO;
    return OL_OK;
}

static int ol_cmd_libraries(ol_abs_t *client)
{
    ol_status_t rc = ol_abs_libraries(client);
    if (rc != OL_OK) {
        ol_print_status(client);
        return 1;
    }
    ol_wait_client(client);
    ol_print_status(client);

    ol_status_t eff_st = ol_abs_status(client);
    if (eff_st != OL_OK) return 1;

    const ol_abs_result_t *res = &client->result;
    printf("COUNT=%zu\n", res->count);
    for (size_t i = 0; i < res->count; ++i) {
        const ol_abs_row_t *row = &res->rows[i];
        const char *kind_str = (row->kind == OL_ABS_BOOK) ? "book"
                             : (row->kind == OL_ABS_PODCAST) ? "podcast"
                             : "unknown";
        printf("LIB_%zu_ID=%s\n", i, row->id);
        printf("LIB_%zu_NAME=%s\n", i, row->title);
        printf("LIB_%zu_TYPE=%s\n", i, kind_str);
        printf("LIB_ID_%zu=%s\n", i, row->id);
        printf("LIB_NAME_%zu=%s\n", i, row->title);
        printf("LIB_KIND_%zu=%s\n", i, kind_str);
    }
    return 0;
}

static int ol_cmd_items(ol_abs_t *client, const char *lib_id, unsigned limit, unsigned page)
{
    if (!lib_id) {
        fprintf(stderr, "Missing library id\n");
        return 2;
    }
    ol_status_t rc = ol_abs_items(client, lib_id, limit, page);
    if (rc != OL_OK) {
        ol_print_status(client);
        return 1;
    }
    ol_wait_client(client);
    ol_print_status(client);

    ol_status_t eff_st = ol_abs_status(client);
    if (eff_st != OL_OK) return 1;

    const ol_abs_result_t *res = &client->result;
    printf("COUNT=%zu\n", res->count);
    for (size_t i = 0; i < res->count; ++i) {
        const ol_abs_row_t *row = &res->rows[i];
        const char *kind_str = (row->kind == OL_ABS_BOOK) ? "book"
                             : (row->kind == OL_ABS_PODCAST) ? "podcast"
                             : "unknown";
        printf("ITEM_%zu_ID=%s\n", i, row->id);
        printf("ITEM_%zu_TITLE=%s\n", i, row->title);
        printf("ITEM_%zu_AUTHOR=%s\n", i, row->author);
        printf("ITEM_%zu_KIND=%s\n", i, kind_str);
    }
    return 0;
}

static int ol_cmd_item(ol_abs_t *client, const char *item_id)
{
    if (!item_id) {
        fprintf(stderr, "Missing item id\n");
        return 2;
    }
    ol_status_t rc = ol_abs_detail(client, item_id);
    if (rc != OL_OK) {
        ol_print_status(client);
        return 1;
    }
    ol_wait_client(client);
    ol_print_status(client);

    ol_status_t eff_st = ol_abs_status(client);
    if (eff_st != OL_OK) return 1;

    const ol_abs_result_t *res = &client->result;
    const ol_abs_row_t *row = (res->count > 0) ? &res->rows[0] : NULL;
    if (row) {
        const char *kind_str = (row->kind == OL_ABS_BOOK) ? "book"
                             : (row->kind == OL_ABS_PODCAST) ? "podcast"
                             : "unknown";
        printf("ID=%s\n", row->id);
        printf("TITLE=%s\n", row->title);
        printf("AUTHOR=%s\n", row->author);
        printf("KIND=%s\n", kind_str);
    }
    printf("COVER=%s\n", res->cover);

    printf("FILES_COUNT=%zu\n", res->file_count);
    for (size_t i = 0; i < res->file_count; ++i) {
        const ol_abs_file_t *f = &res->files[i];
        printf("FILE_%zu_INO=%s\n", i, f->ino);
        printf("FILE_%zu_FILENAME=%s\n", i, f->filename);
        printf("FILE_%zu_DURATION_MS=%" PRIu64 "\n", i, f->duration_ms);
    }

    printf("CHAPTERS_COUNT=%zu\n", res->chapter_count);
    for (size_t i = 0; i < res->chapter_count; ++i) {
        const ol_abs_chapter_t *ch = &res->chapters[i];
        printf("CHAPTER_%zu_TITLE=%s\n", i, ch->title);
        printf("CHAPTER_%zu_START_MS=%" PRIu64 "\n", i, ch->start_ms);
        printf("CHAPTER_%zu_END_MS=%" PRIu64 "\n", i, ch->end_ms);
    }

    printf("EPISODES_COUNT=%zu\n", res->playable_count);
    printf("PLAYABLES_COUNT=%zu\n", res->playable_count);
    for (size_t i = 0; i < res->playable_count; ++i) {
        const ol_abs_playable_t *p = &res->playables[i];
        printf("EPISODE_%zu_ID=%s\n", i, p->id);
        printf("EPISODE_%zu_TITLE=%s\n", i, p->title);
        printf("EPISODE_%zu_DURATION_MS=%" PRIu64 "\n", i, p->duration_ms);
        printf("EPISODE_%zu_PUBLISHED_AT=%" PRIu64 "\n", i, p->published_at);
        printf("EPISODE_%zu_SEGMENTS=%zu\n", i, p->segment_count);
    }
    return 0;
}

static int ol_cmd_progress_get(ol_abs_t *client, const char *key)
{
    if (!key) {
        fprintf(stderr, "Missing key\n");
        return 2;
    }
    ol_status_t rc = ol_abs_get_progress(client, key);
    if (rc != OL_OK) {
        ol_print_status(client);
        return 1;
    }
    ol_wait_client(client);
    ol_print_status(client);

    ol_status_t eff_st = ol_abs_status(client);
    if (eff_st != OL_OK) return 1;

    const ol_abs_progress_t *p = &client->result.progress;
    printf("CURRENT_MS=%" PRIu64 "\n", p->current_ms);
    printf("DURATION_MS=%" PRIu64 "\n", p->duration_ms);
    printf("PROGRESS_PPM=%" PRIu32 "\n", p->progress_ppm);
    printf("LAST_UPDATE_MS=%" PRIu64 "\n", p->last_update_ms);
    printf("FINISHED=%d\n", p->finished ? 1 : 0);
    return 0;
}

static int ol_cmd_progress_put(ol_abs_t *client, const char *key, const ol_abs_progress_t *p)
{
    if (!key || !p) {
        fprintf(stderr, "Missing arguments\n");
        return 2;
    }
    ol_status_t rc = ol_abs_patch(client, key, p);
    if (rc != OL_OK) {
        ol_print_status(client);
        return 1;
    }
    ol_wait_client(client);
    ol_print_status(client);

    return (ol_abs_status(client) == OL_OK) ? 0 : 1;
}

static int ol_cmd_download(ol_abs_t *client, const char *item_id, const char *ino,
                           const char *out_path, uint64_t max_bytes)
{
    if (!item_id || !ino || !out_path) {
        fprintf(stderr, "Usage: download <item> <ino> <out> [--max-bytes N]\n");
        return 2;
    }

    uint64_t offset = 0;
    struct stat st;
    if (stat(out_path, &st) == 0 && st.st_size > 0) {
        offset = (uint64_t)st.st_size;
    }

    FILE *f = NULL;
    if (offset > 0) {
        f = fopen(out_path, "r+b");
        if (!f) f = fopen(out_path, "wb");
    } else {
        f = fopen(out_path, "wb");
    }
    if (!f) {
        fprintf(stderr, "Failed to open output file: %s\n", out_path);
        return 1;
    }

    ol_file_writer_ctx_t wctx;
    memset(&wctx, 0, sizeof wctx);
    wctx.fp = f;
    wctx.max_bytes = max_bytes;

    ol_abs_writer_t writer;
    writer.ctx = &wctx;
    writer.write = ol_download_write;

    ol_status_t rc = ol_abs_download(client, item_id, ino, offset, writer);
    if (rc != OL_OK) {
        fclose(f);
        ol_print_status(client);
        return 1;
    }

    ol_wait_client(client);
    fclose(f);

    ol_print_status(client);
    printf("BYTES_WRITTEN=%" PRIu64 "\n", wctx.total_written);
    printf("OFFSET=%" PRIu64 "\n", offset);
    printf("TOTAL_BYTES=%" PRIu64 "\n", offset + wctx.total_written);
    printf("INTERRUPTED=%d\n", wctx.limit_hit ? 1 : 0);

    if (wctx.limit_hit) return 0;
    return (ol_abs_status(client) == OL_OK) ? 0 : 1;
}

static int ol_cmd_queue_enqueue(const char *dir, const char *key, const ol_abs_progress_t *p)
{
    if (!dir || !key || !p) {
        fprintf(stderr, "Missing arguments for queue-enqueue\n");
        return 2;
    }

    file_slot_store_t fstore;
    ol_slot_store_t store = file_slot_store_port(&fstore, dir);

    ol_abs_queue_t q;
    ol_status_t rc = ol_abs_queue_load(&q, store);
    if (rc != OL_OK) {
        printf("STATUS=ERROR\nCODE=%d\n", (int)rc);
        return 1;
    }

    rc = ol_abs_enqueue(&q, key, *p);
    if (rc != OL_OK) {
        printf("STATUS=ERROR\nCODE=%d\n", (int)rc);
        return 1;
    }

    printf("STATUS=OK\nCODE=0\n");
    printf("QUEUE_COUNT=%u\n", q.count);
    printf("CLOCK_MS=%" PRIu64 "\n", q.clock_ms);
    return 0;
}

static int ol_cmd_queue_replay(ol_abs_t *client, const char *dir)
{
    if (!dir) {
        fprintf(stderr, "Missing queue dir\n");
        return 2;
    }

    file_slot_store_t fstore;
    ol_slot_store_t store = file_slot_store_port(&fstore, dir);

    ol_abs_queue_t q;
    ol_status_t rc = ol_abs_queue_load(&q, store);
    if (rc != OL_OK) {
        printf("STATUS=ERROR\nCODE=%d\n", (int)rc);
        return 1;
    }

    printf("INITIAL_COUNT=%u\n", q.count);
    ol_status_t last_status = OL_OK;

    while (q.count > 0) {
        ol_status_t replay_rc = ol_abs_replay(client, &q);
        if (replay_rc != OL_OK) {
            last_status = replay_rc;
            break;
        }
        ol_wait_client(client);
        last_status = ol_abs_status(client);
        if (last_status != OL_OK) {
            break;
        }
    }

    ol_print_status(client);
    printf("REMAINING_COUNT=%u\n", q.count);
    return (last_status == OL_OK) ? 0 : 1;
}

static bool ol_is_decimal(const char *s)
{
    if (!s || !*s) return false;
    for (; *s; s++)
        if (*s < '0' || *s > '9') return false;
    return true;
}

int main(int argc, char **argv)
{
    ol_cli_options_t opt;
    memset(&opt, 0, sizeof opt);
    opt.server = getenv("ABS_SERVER");
    opt.token = getenv("ABS_TOKEN");
    opt.timeout_ms = 5000;

    int arg_idx = 1;
    while (arg_idx < argc && argv[arg_idx][0] == '-') {
        if (!strcmp(argv[arg_idx], "--server") && arg_idx + 1 < argc) {
            opt.server = argv[++arg_idx];
        } else if (!strcmp(argv[arg_idx], "--token") && arg_idx + 1 < argc) {
            opt.token = argv[++arg_idx];
        } else if (!strcmp(argv[arg_idx], "--timeout") && arg_idx + 1 < argc) {
            opt.timeout_ms = (uint32_t)strtoul(argv[++arg_idx], NULL, 10);
        } else if (!strcmp(argv[arg_idx], "--max-bytes") && arg_idx + 1 < argc) {
            opt.max_bytes = (uint64_t)strtoull(argv[++arg_idx], NULL, 10);
            opt.has_max_bytes = true;
        } else {
            fprintf(stderr, "Unknown flag: %s\n", argv[arg_idx]);
            return 2;
        }
        ++arg_idx;
    }

    if (!opt.server) opt.server = "http://127.0.0.1:80";
    if (!opt.token) opt.token = "";

    if (arg_idx >= argc) {
        fprintf(stderr, "Usage: openlunii_abs_it [--server URL] [--token TOKEN] <subcommand> [args...]\n");
        return 2;
    }

    opt.cmd = argv[arg_idx++];

    /* Parse remaining positional args and flags */
    const char *pos_args[8];
    size_t pos_count = 0;
    while (arg_idx < argc) {
        if (!strcmp(argv[arg_idx], "--max-bytes") && arg_idx + 1 < argc) {
            opt.max_bytes = (uint64_t)strtoull(argv[++arg_idx], NULL, 10);
            opt.has_max_bytes = true;
        } else if (argv[arg_idx][0] != '-' && pos_count < sizeof pos_args / sizeof pos_args[0]) {
            pos_args[pos_count++] = argv[arg_idx];
        }
        ++arg_idx;
    }

    /* Handle queue-enqueue standalone if network is not needed */
    if (!strcmp(opt.cmd, "queue-enqueue")) {
        if (pos_count < 6) {
            fprintf(stderr, "Usage: queue-enqueue <dir> <key> <current_ms> <duration_ms> <progress_ppm> <finished> [anchor]\n");
            return 2;
        }
        ol_abs_progress_t p;
        memset(&p, 0, sizeof p);
        p.current_ms = (uint64_t)strtoull(pos_args[2], NULL, 10);
        p.duration_ms = (uint64_t)strtoull(pos_args[3], NULL, 10);
        p.progress_ppm = (uint32_t)strtoul(pos_args[4], NULL, 10);
        p.finished = (atoi(pos_args[5]) != 0);
        if (pos_count > 6) {
            p.last_update_ms = (uint64_t)strtoull(pos_args[6], NULL, 10);
        }
        return ol_cmd_queue_enqueue(pos_args[0], pos_args[1], &p);
    }

    /* Initialize network and client */
    ol_posix_net_t posix_net;
    ol_net_port_t net = ol_posix_net_init_timeout(&posix_net, opt.timeout_ms, opt.timeout_ms);

    ol_abs_t client;
    ol_status_t init_rc = ol_abs_init(&client, net, opt.server, opt.token);
    if (init_rc != OL_OK) {
        printf("STATUS=ERROR\nCODE=%d\nHTTP_STATUS=0\n", (int)init_rc);
        return 1;
    }

    if (!strcmp(opt.cmd, "libraries")) {
        return ol_cmd_libraries(&client);
    }

    if (!strcmp(opt.cmd, "items")) {
        const char *lib_id = (pos_count > 0) ? pos_args[0] : NULL;
        unsigned limit = (pos_count > 1) ? (unsigned)atoi(pos_args[1]) : 12;
        unsigned page = (pos_count > 2) ? (unsigned)atoi(pos_args[2]) : 0;
        return ol_cmd_items(&client, lib_id, limit, page);
    }

    if (!strcmp(opt.cmd, "item") || !strcmp(opt.cmd, "detail")) {
        const char *id = (pos_count > 0) ? pos_args[0] : NULL;
        return ol_cmd_item(&client, id);
    }

    if (!strcmp(opt.cmd, "progress-get")) {
        char key[OL_ABS_MAX_KEY + 1];
        if (pos_count == 0) {
            fprintf(stderr, "Usage: progress-get <id> [<ep>]\n");
            return 2;
        }
        if (pos_count == 1) {
            snprintf(key, sizeof key, "%s", pos_args[0]);
        } else {
            snprintf(key, sizeof key, "%s/%s", pos_args[0], pos_args[1]);
        }
        return ol_cmd_progress_get(&client, key);
    }

    if (!strcmp(opt.cmd, "progress-put")) {
        if (pos_count < 5) {
            fprintf(stderr, "Usage: progress-put <id> [<ep>] <current_ms> <duration_ms> <progress_ppm> <finished> [anchor]\n");
            return 2;
        }
        char key[OL_ABS_MAX_KEY + 1];
        size_t p_idx;
        /* An episode id is never a plain decimal number (UUIDs contain '-'); the
         * first character alone is not enough: UUIDs may start with a digit. */
        if (!ol_is_decimal(pos_args[1])) {
            if (pos_count < 6) {
                fprintf(stderr, "progress-put: missing values after the episode id\n");
                return 2;
            }
            snprintf(key, sizeof key, "%s/%s", pos_args[0], pos_args[1]);
            p_idx = 2;
        } else {
            snprintf(key, sizeof key, "%s", pos_args[0]);
            p_idx = 1;
        }

        ol_abs_progress_t p;
        memset(&p, 0, sizeof p);
        p.current_ms = (uint64_t)strtoull(pos_args[p_idx], NULL, 10);
        p.duration_ms = (uint64_t)strtoull(pos_args[p_idx + 1], NULL, 10);
        p.progress_ppm = (uint32_t)strtoul(pos_args[p_idx + 2], NULL, 10);
        p.finished = (atoi(pos_args[p_idx + 3]) != 0);
        if (pos_count > p_idx + 4) {
            p.last_update_ms = (uint64_t)strtoull(pos_args[p_idx + 4], NULL, 10);
        }
        return ol_cmd_progress_put(&client, key, &p);
    }

    if (!strcmp(opt.cmd, "download")) {
        if (pos_count < 3) {
            fprintf(stderr, "Usage: download <id> <ino> <out> [--max-bytes N]\n");
            return 2;
        }
        return ol_cmd_download(&client, pos_args[0], pos_args[1], pos_args[2], opt.max_bytes);
    }

    if (!strcmp(opt.cmd, "queue-replay")) {
        if (pos_count < 1) {
            fprintf(stderr, "Usage: queue-replay <dir>\n");
            return 2;
        }
        return ol_cmd_queue_replay(&client, pos_args[0]);
    }

    fprintf(stderr, "Unknown subcommand: %s\n", opt.cmd);
    return 2;
}
