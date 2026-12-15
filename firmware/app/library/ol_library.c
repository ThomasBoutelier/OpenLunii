/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_library.h"

#include <string.h>

#include "ol_metadata.h"

int ol_library_path(char *dst, size_t cap, const char *id, const char *file)
{
    size_t n = 0;
    const char *parts[4] = {OL_AUDIOBOOKS_DIR "/", id, file ? "/" : "", file ? file : ""};
    for (unsigned p = 0; p < 4; p++) {
        size_t l = strlen(parts[p]);
        if (n + l >= cap) return OL_ERR_FULL;
        memcpy(dst + n, parts[p], l);
        n += l;
    }
    dst[n] = '\0';
    return OL_OK;
}

int ol_library_load_book(const ol_fs_port_t *fs, const char *id, ol_library_scratch_t *scratch,
                         ol_book_t *out)
{
    char path[OL_PATH_MAX];
    size_t len = 0;
    if (!ol_book_id_valid(id)) return OL_ERR_ARG;
    int r = ol_library_path(path, sizeof path, id, "metadata.json");
    if (r != OL_OK) return r;
    r = fs->read_file(fs->ctx, path, scratch->json, sizeof scratch->json, &len);
    if (r != OL_OK) return r;
    r = ol_metadata_parse(scratch->json, len, out);
    if (r != OL_OK) return r;
    /* L'identifiant déclaré doit correspondre au répertoire. */
    return strcmp(out->id, id) == 0 ? OL_OK : OL_ERR_FORMAT;
}

typedef struct {
    ol_library_t *lib;
    const ol_fs_port_t *fs;
    ol_library_scratch_t *scratch;
} scan_ctx_t;

static bool scan_cb(void *user, const char *name, bool is_dir)
{
    scan_ctx_t *s = (scan_ctx_t *)user;
    if (!is_dir || name[0] == '.') return true;
    if (s->lib->count >= OL_LIBRARY_MAX_BOOKS) {
        s->lib->truncated = true;
        return false;
    }
    if (ol_library_load_book(s->fs, name, s->scratch, &s->scratch->book) != OL_OK) {
        s->lib->rejected++;
        return true;
    }
    const ol_book_t *b = &s->scratch->book;
    ol_book_summary_t *sum = &s->lib->books[s->lib->count++];
    ol_strlcpy(sum->id, b->id, sizeof sum->id);
    ol_strlcpy(sum->title, b->title, sizeof sum->title);
    ol_strlcpy(sum->author, b->author, sizeof sum->author);
    ol_strlcpy(sum->cover, b->cover, sizeof sum->cover);
    sum->duration_ms = b->duration_ms;
    sum->chapter_count = b->chapter_count;
    return true;
}

static int summary_cmp(const ol_book_summary_t *a, const ol_book_summary_t *b)
{
    int c = strcmp(a->title, b->title);
    return c != 0 ? c : strcmp(a->id, b->id);
}

int ol_library_scan(ol_library_t *lib, const ol_fs_port_t *fs, ol_library_scratch_t *scratch)
{
    memset(lib, 0, sizeof *lib);
    scan_ctx_t s = {lib, fs, scratch};
    int r = fs->list_dir(fs->ctx, OL_AUDIOBOOKS_DIR, scan_cb, &s);
    if (r != OL_OK && r != OL_ERR_NOT_FOUND) return r;

    /* Tri par insertion : n <= 64, ordre déterministe indépendant du FS. */
    for (uint16_t i = 1; i < lib->count; i++) {
        ol_book_summary_t tmp = lib->books[i];
        int j = (int)i - 1;
        while (j >= 0 && summary_cmp(&lib->books[j], &tmp) > 0) {
            lib->books[j + 1] = lib->books[j];
            j--;
        }
        lib->books[j + 1] = tmp;
    }
    return OL_OK;
}

int ol_library_find(const ol_library_t *lib, const char *id)
{
    for (uint16_t i = 0; i < lib->count; i++) {
        if (strcmp(lib->books[i].id, id) == 0) return i;
    }
    return -1;
}
