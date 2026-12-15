/* SPDX-License-Identifier: GPL-3.0-only */
#include "host_ports.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

/* ---- FS POSIX ---------------------------------------------------------- */

static void join(char *dst, size_t cap, const char *root, const char *path)
{
    snprintf(dst, cap, "%s%s", root, path);
}

static int fs_read_file(void *ctx, const char *path, void *buf, size_t cap, size_t *out_len)
{
    host_fs_t *fs = (host_fs_t *)ctx;
    char full[1024];
    join(full, sizeof full, fs->root, path);
    FILE *f = fopen(full, "rb");
    if (f == NULL) return errno == ENOENT ? OL_ERR_NOT_FOUND : OL_ERR_IO;
    size_t n = fread(buf, 1, cap, f);
    int extra = fgetc(f);
    fclose(f);
    *out_len = n;
    return extra == EOF ? OL_OK : OL_ERR_FULL;
}

static int ol_host_read_at(void *ctx, const char *path, uint32_t offset, void *buf, size_t len,
                           size_t *out_len)
{
    host_fs_t *fs = ctx;
    char full[1024];
    *out_len = 0;
    join(full, sizeof full, fs->root, path);
    FILE *f = fopen(full, "rb");
    if (f == NULL) return errno == ENOENT ? OL_ERR_NOT_FOUND : OL_ERR_IO;
    int r = OL_ERR_IO;
    if (fseeko(f, (off_t)offset, SEEK_SET) == 0) {
        *out_len = fread(buf, 1, len, f);
        if (!ferror(f)) r = OL_OK;
    }
    fclose(f);
    return r;
}

static int fs_list_dir(void *ctx, const char *path, ol_fs_dir_cb cb, void *user)
{
    host_fs_t *fs = (host_fs_t *)ctx;
    char full[1024];
    join(full, sizeof full, fs->root, path);
    DIR *d = opendir(full);
    if (d == NULL) return errno == ENOENT ? OL_ERR_NOT_FOUND : OL_ERR_IO;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char child[sizeof full + 1 + sizeof e->d_name];
        struct stat st;
        int n = snprintf(child, sizeof child, "%s/%s", full, e->d_name);
        bool is_dir = n > 0 && (size_t)n < sizeof child && stat(child, &st) == 0 &&
                      S_ISDIR(st.st_mode);
        if (!cb(user, e->d_name, is_dir)) break;
    }
    closedir(d);
    return OL_OK;
}

ol_fs_port_t host_fs_port(host_fs_t *fs, const char *root)
{
    snprintf(fs->root, sizeof fs->root, "%s", root);
    ol_fs_port_t p = {fs, fs_read_file, fs_list_dir, ol_host_read_at};
    return p;
}

/* ---- Stockage mémoire avec coupure simulée ---------------------------- */

static int mem_read(void *ctx, unsigned slot, void *buf, size_t len, size_t *out_len)
{
    mem_slot_store_t *s = (mem_slot_store_t *)ctx;
    if (s->fail_reads) return OL_ERR_IO;
    if (slot > 1 || s->len[slot] == 0) return OL_ERR_NOT_FOUND;
    size_t n = s->len[slot] < len ? s->len[slot] : len;
    memcpy(buf, s->data[slot], n);
    *out_len = n;
    return OL_OK;
}

static int mem_write(void *ctx, unsigned slot, const void *buf, size_t len)
{
    mem_slot_store_t *s = (mem_slot_store_t *)ctx;
    if (slot > 1 || len > sizeof s->data[0]) return OL_ERR_ARG;
    s->writes++;
    if (s->cut_after_bytes >= 0) {
        /* Écriture sur place interrompue : début neuf, fin ancienne. */
        size_t n = (size_t)s->cut_after_bytes < len ? (size_t)s->cut_after_bytes : len;
        memcpy(s->data[slot], buf, n);
        if (s->len[slot] < n) s->len[slot] = n;
        s->cut_after_bytes = -1;
        return OL_ERR_IO;
    }
    memcpy(s->data[slot], buf, len);
    s->len[slot] = len;
    return OL_OK;
}

void mem_slot_store_init(mem_slot_store_t *s)
{
    memset(s, 0, sizeof *s);
    s->cut_after_bytes = -1;
}

ol_slot_store_t mem_slot_store_port(mem_slot_store_t *s)
{
    ol_slot_store_t p = {s, mem_read, mem_write};
    return p;
}

/* ---- Stockage fichiers ------------------------------------------------ */

static int file_read(void *ctx, unsigned slot, void *buf, size_t len, size_t *out_len)
{
    file_slot_store_t *s = (file_slot_store_t *)ctx;
    FILE *f = fopen(s->path[slot], "rb");
    if (f == NULL) return errno == ENOENT ? OL_ERR_NOT_FOUND : OL_ERR_IO;
    *out_len = fread(buf, 1, len, f);
    fclose(f);
    return OL_OK;
}

static int file_write(void *ctx, unsigned slot, const void *buf, size_t len)
{
    file_slot_store_t *s = (file_slot_store_t *)ctx;
    /* "r+b" : réécriture sur place, comme prévu sur FatFs ; création au besoin. */
    FILE *f = fopen(s->path[slot], "r+b");
    if (f == NULL) f = fopen(s->path[slot], "wb");
    if (f == NULL) return OL_ERR_IO;
    size_t n = fwrite(buf, 1, len, f);
    int r = fflush(f);
    fclose(f);
    return (n == len && r == 0) ? OL_OK : OL_ERR_IO;
}

ol_slot_store_t file_slot_store_port(file_slot_store_t *s, const char *dir)
{
    snprintf(s->path[0], sizeof s->path[0], "%s/progress.a", dir);
    snprintf(s->path[1], sizeof s->path[1], "%s/progress.b", dir);
    ol_slot_store_t p = {s, file_read, file_write};
    return p;
}

/* ---- Audio simulé ------------------------------------------------------ */

static int fa_open(void *ctx, const char *path, uint32_t start_ms)
{
    fake_audio_t *a = (fake_audio_t *)ctx;
    a->open_calls++;
    if (a->fail_open != 0) return a->fail_open;
    snprintf(a->path, sizeof a->path, "%s", path);
    a->open = true;
    a->playing = false;
    a->pos_ms = start_ms;
    return OL_OK;
}
static void fa_start(void *ctx) { ((fake_audio_t *)ctx)->playing = true; }
static void fa_pause(void *ctx) { ((fake_audio_t *)ctx)->playing = false; }
static void fa_stop(void *ctx)
{
    fake_audio_t *a = (fake_audio_t *)ctx;
    a->open = false;
    a->playing = false;
}
static uint32_t fa_pos(void *ctx) { return ((fake_audio_t *)ctx)->pos_ms; }

ol_audio_port_t fake_audio_port(fake_audio_t *a)
{
    memset(a, 0, sizeof *a);
    ol_audio_port_t p = {a, fa_open, fa_start, fa_pause, fa_stop, fa_pos};
    return p;
}

bool fake_audio_advance(fake_audio_t *a, uint32_t ms, uint32_t duration_ms)
{
    if (!a->playing) return false;
    a->pos_ms += ms;
    if (a->pos_ms >= duration_ms) {
        a->pos_ms = duration_ms;
        return true;
    }
    return false;
}
