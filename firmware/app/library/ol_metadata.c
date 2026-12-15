/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_metadata.h"

#include <string.h>

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

/* Jetons : ~7 par chapitre + marge pour les champs de premier niveau.
 * Tableau statique (non réentrant) : ~15 Ko pour 128 chapitres. */
#define OL_METADATA_MAX_TOKENS (64 + OL_MAX_CHAPTERS * 8)
static jsmntok_t s_tokens[OL_METADATA_MAX_TOKENS];

static bool tok_eq(const char *js, const jsmntok_t *t, const char *s)
{
    size_t n = strlen(s);
    return t->type == JSMN_STRING && (size_t)(t->end - t->start) == n &&
           memcmp(js + t->start, s, n) == 0;
}

/* Index du jeton suivant la valeur `i` (saute les sous-arbres). */
static int tok_skip(const jsmntok_t *t, int count, int i)
{
    int pending = 1;
    while (pending > 0 && i < count) {
        if (t[i].type == JSMN_OBJECT) {
            pending += t[i].size * 2;
        } else if (t[i].type == JSMN_ARRAY) {
            pending += t[i].size;
        }
        pending--;
        i++;
    }
    return i;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool put_utf8(char *dst, size_t cap, size_t *n, uint32_t cp)
{
    uint8_t tmp[4];
    size_t len;
    if (cp < 0x80) {
        tmp[0] = (uint8_t)cp;
        len = 1;
    } else if (cp < 0x800) {
        tmp[0] = (uint8_t)(0xC0 | (cp >> 6));
        tmp[1] = (uint8_t)(0x80 | (cp & 0x3F));
        len = 2;
    } else if (cp < 0x10000) {
        tmp[0] = (uint8_t)(0xE0 | (cp >> 12));
        tmp[1] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (uint8_t)(0x80 | (cp & 0x3F));
        len = 3;
    } else {
        tmp[0] = (uint8_t)(0xF0 | (cp >> 18));
        tmp[1] = (uint8_t)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (uint8_t)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (uint8_t)(0x80 | (cp & 0x3F));
        len = 4;
    }
    if (*n + len >= cap) {
        return false; /* tronqué proprement à une frontière de caractère */
    }
    memcpy(dst + *n, tmp, len);
    *n += len;
    return true;
}

/* Copie une chaîne JSON en décodant les échappements. Tronque si nécessaire
 * (sans couper un caractère UTF-8 issu d'un échappement \u). */
static int tok_str(const char *js, const jsmntok_t *t, char *dst, size_t cap)
{
    if (t->type != JSMN_STRING || cap == 0) {
        return OL_ERR_FORMAT;
    }
    size_t n = 0;
    for (int i = t->start; i < t->end;) {
        char c = js[i++];
        if (c != '\\') {
            if (n + 1 >= cap) break;
            dst[n++] = c;
            continue;
        }
        if (i >= t->end) return OL_ERR_FORMAT;
        char e = js[i++];
        uint32_t cp;
        switch (e) {
        case '"': cp = '"'; break;
        case '\\': cp = '\\'; break;
        case '/': cp = '/'; break;
        case 'b': cp = '\b'; break;
        case 'f': cp = '\f'; break;
        case 'n': cp = '\n'; break;
        case 'r': cp = '\r'; break;
        case 't': cp = '\t'; break;
        case 'u': {
            if (i + 4 > t->end) return OL_ERR_FORMAT;
            cp = 0;
            for (int k = 0; k < 4; k++) {
                int h = hexval(js[i++]);
                if (h < 0) return OL_ERR_FORMAT;
                cp = (cp << 4) | (uint32_t)h;
            }
            /* Paire de substitution UTF-16. */
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= t->end && js[i] == '\\' &&
                js[i + 1] == 'u') {
                uint32_t lo = 0;
                for (int k = 0; k < 4; k++) {
                    int h = hexval(js[i + 2 + k]);
                    if (h < 0) return OL_ERR_FORMAT;
                    lo = (lo << 4) | (uint32_t)h;
                }
                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    i += 6;
                }
            }
            break;
        }
        default:
            return OL_ERR_FORMAT;
        }
        if (!put_utf8(dst, cap, &n, cp)) break;
    }
    dst[n] = '\0';
    return OL_OK;
}

static int tok_u32(const char *js, const jsmntok_t *t, uint32_t *out)
{
    if (t->type != JSMN_PRIMITIVE) return OL_ERR_FORMAT;
    uint64_t v = 0;
    int i = t->start;
    if (i >= t->end) return OL_ERR_FORMAT;
    for (; i < t->end; i++) {
        char c = js[i];
        if (c < '0' || c > '9') return OL_ERR_FORMAT; /* ni négatif, ni flottant */
        v = v * 10u + (uint64_t)(c - '0');
        if (v > UINT32_MAX) return OL_ERR_FORMAT;
    }
    *out = (uint32_t)v;
    return OL_OK;
}

static bool tok_is_null(const char *js, const jsmntok_t *t)
{
    return t->type == JSMN_PRIMITIVE && t->end - t->start == 4 &&
           memcmp(js + t->start, "null", 4) == 0;
}

static int parse_chapter(const char *js, const jsmntok_t *t, int count, int i, ol_chapter_t *ch)
{
    if (t[i].type != JSMN_OBJECT) return OL_ERR_FORMAT;
    int fields = t[i].size;
    bool has_file = false, has_dur = false;
    i++;
    for (int f = 0; f < fields; f++) {
        const jsmntok_t *key = &t[i];
        const jsmntok_t *val = &t[i + 1];
        int r = OL_OK;
        if (tok_eq(js, key, "title")) {
            r = tok_str(js, val, ch->title, sizeof ch->title);
        } else if (tok_eq(js, key, "file")) {
            r = tok_str(js, val, ch->file, sizeof ch->file);
            has_file = (r == OL_OK && ch->file[0] != '\0' && strchr(ch->file, '/') == NULL);
        } else if (tok_eq(js, key, "duration_ms")) {
            r = tok_u32(js, val, &ch->duration_ms);
            has_dur = (r == OL_OK);
        }
        if (r != OL_OK) return r;
        i = tok_skip(t, count, i + 1);
    }
    return (has_file && has_dur) ? OL_OK : OL_ERR_FORMAT;
}

int ol_metadata_parse(const char *json, size_t len, ol_book_t *book)
{
    if (json == NULL || book == NULL) return OL_ERR_ARG;
    memset(book, 0, sizeof *book);

    jsmn_parser p;
    jsmn_init(&p);
    int count = jsmn_parse(&p, json, len, s_tokens, OL_METADATA_MAX_TOKENS);
    if (count == JSMN_ERROR_NOMEM) return OL_ERR_FULL;
    if (count < 1 || s_tokens[0].type != JSMN_OBJECT) return OL_ERR_FORMAT;

    const jsmntok_t *t = s_tokens;
    bool fmt_ok = false, ver_ok = false;
    int fields = t[0].size;
    int i = 1;
    for (int f = 0; f < fields; f++) {
        if (i + 1 >= count) return OL_ERR_FORMAT;
        const jsmntok_t *key = &t[i];
        const jsmntok_t *val = &t[i + 1];
        int r = OL_OK;
        if (tok_eq(json, key, "format")) {
            fmt_ok = tok_eq(json, val, OL_METADATA_FORMAT);
        } else if (tok_eq(json, key, "version")) {
            uint32_t v = 0;
            ver_ok = (tok_u32(json, val, &v) == OL_OK && v == OL_METADATA_VERSION);
        } else if (tok_eq(json, key, "id")) {
            if (val->end - val->start > OL_BOOK_ID_MAX) return OL_ERR_FORMAT;
            r = tok_str(json, val, book->id, sizeof book->id);
        } else if (tok_eq(json, key, "title")) {
            r = tok_str(json, val, book->title, sizeof book->title);
        } else if (tok_eq(json, key, "author")) {
            if (!tok_is_null(json, val)) r = tok_str(json, val, book->author, sizeof book->author);
        } else if (tok_eq(json, key, "narrator")) {
            if (!tok_is_null(json, val)) r = tok_str(json, val, book->narrator, sizeof book->narrator);
        } else if (tok_eq(json, key, "cover")) {
            if (!tok_is_null(json, val)) r = tok_str(json, val, book->cover, sizeof book->cover);
        } else if (tok_eq(json, key, "audiobookshelf_id")) {
            if (!tok_is_null(json, val))
                r = tok_str(json, val, book->abs_item_id, sizeof book->abs_item_id);
        } else if (tok_eq(json, key, "chapters")) {
            if (val->type != JSMN_ARRAY) return OL_ERR_FORMAT;
            if (val->size > OL_MAX_CHAPTERS) return OL_ERR_FULL;
            int j = i + 2;
            for (int c = 0; c < val->size; c++) {
                r = parse_chapter(json, t, count, j, &book->chapters[c]);
                if (r != OL_OK) return r;
                j = tok_skip(t, count, j);
            }
            book->chapter_count = (uint16_t)val->size;
        }
        /* Les clés inconnues sont ignorées (compatibilité ascendante). */
        if (r != OL_OK) return r;
        i = tok_skip(t, count, i + 1);
    }

    if (!fmt_ok || !ver_ok || !ol_book_id_valid(book->id) || book->title[0] == '\0' ||
        book->chapter_count == 0) {
        return OL_ERR_FORMAT;
    }
    /* Durée totale et débuts de chapitres recalculés : le firmware ne fait pas
     * confiance à un champ "duration_ms" global éventuellement incohérent. */
    uint32_t acc = 0;
    for (uint16_t c = 0; c < book->chapter_count; c++) {
        book->chapters[c].start_ms = acc;
        acc += book->chapters[c].duration_ms;
    }
    book->duration_ms = acc;
    return OL_OK;
}
