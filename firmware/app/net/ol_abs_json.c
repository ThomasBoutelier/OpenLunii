/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_abs_internal.h"
#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"
#include <stdio.h>
#include <string.h>

/* Each frame carries the schema context independently of member order. jsmn
 * validates string windows. The frame machine owns delimiters across polls. */
enum { OL_IGNORE, OL_ROOT, OL_ROWS, OL_ITEM, OL_MEDIA, OL_METADATA, OL_EPISODES,
       OL_EPISODE, OL_FILES, OL_FILE, OL_FILE_META, OL_MARKS, OL_MARK,
       OL_AUTHORS, OL_AUTHOR, OL_PROGRESS };
enum { OL_FIRST, OL_NEXT, OL_COLON, OL_VALUE, OL_AFTER };
enum { OL_IDLE, OL_STRING, OL_SKIPPED_STRING, OL_ATOM };
enum { OL_NONE, OL_LIBS, OL_RESULTS, OL_ID, OL_NAME, OL_TYPE, OL_MEDIA_KEY,
       OL_META, OL_TITLE, OL_AUTHOR_NAME, OL_AUTHOR_KEY, OL_AUTHORS_KEY,
       OL_DURATION, OL_AUDIO_FILES, OL_AUDIO_FILE, OL_INO, OL_FILENAME,
       OL_CHAPTERS, OL_START, OL_END_KEY, OL_EPISODES_KEY, OL_PUBLISHED,
       OL_CURRENT, OL_FRACTION, OL_FINISHED, OL_UPDATED };
static const char *const ol_keys[] = {
    "", "libraries","results","id","name","mediaType","media","metadata","title",
    "authorName","author","authors","duration","audioFiles","audioFile",
    "ino","filename","chapters","start","end","episodes","publishedAt","currentTime",
    "progress","isFinished","lastUpdate"
};

static bool ol_digit(char ch) { return ch >= '0' && ch <= '9'; }

/* Convert JSON decimal seconds/fractions without floating point or libc heap.
 * Truncate sub-unit precision, including exponent notation. */
static bool ol_decimal(const char *s, int scale, uint64_t *out)
{
    const char *start = s;
    if (!ol_digit(*s) || (*s == '0' && ol_digit(s[1]))) return false;
    while (ol_digit(*s)) ++s;
    int whole = (int)(s - start);
    if (*s == '.') {
        if (!ol_digit(*++s)) return false;
        while (ol_digit(*s)) ++s;
    }
    const char *end = s;
    if (*s == 'e' || *s == 'E') {
        ++s;
        bool negative = *s == '-';
        if (*s == '-' || *s == '+') ++s;
        if (!ol_digit(*s)) return false;
        int exp = 0;
        while (ol_digit(*s)) {
            if (exp < 1000) exp = exp * 10 + (*s - '0');
            ++s;
        }
        scale += negative ? -exp : exp;
    }
    if (*s) return false;
    uint64_t v = 0;
    int count = whole + scale;
    for (const char *p = start; p < end && count > 0; ++p) {
        if (*p == '.') continue;
        unsigned d = (unsigned)(*p - '0');
        if (v > (UINT64_MAX - d) / 10) return false;
        v = v * 10 + d;
        --count;
    }
    while (v && count-- > 0) {
        if (v > UINT64_MAX / 10) return false;
        v *= 10;
    }
    *out = v;
    return true;
}

static unsigned ol_hex4(const char *s)
{
    unsigned v = 0;
    for (int i = 0; i < 4; ++i) {
        unsigned c = (unsigned char)s[i];
        v = v * 16 + (c <= '9' ? c-'0' : (c | 32u)-'a'+10);
    }
    return v;
}

/* Decode a jsmn-validated quoted string in place. */
static bool ol_unquote(char *s, size_t n)
{
    jsmn_parser parser;
    jsmntok_t token;
    jsmn_init(&parser);
    if (jsmn_parse(&parser,s,n,&token,1) != 1 || token.type != JSMN_STRING) return false;
    char *dst = s;
    const char *p = s+1, *end = s+n-1;
    while (p < end) {
        if (*p != '\\') { *dst++ = *p++; continue; }
        ++p;
        if (*p != 'u') {
            const char *codes = "\"\\/bfnrt";
            const char *match = strchr(codes,*p++);
            if (!match) return false;
            *dst++ = "\"\\/\b\f\n\r\t"[match-codes];
            continue;
        }
        unsigned cp = ol_hex4(p+1);
        p += 5;
        if (cp >= 0xd800 && cp <= 0xdbff) {
            if (end-p < 6 || p[0]!='\\' || p[1]!='u') return false;
            unsigned low = ol_hex4(p+2);
            if (low < 0xdc00 || low > 0xdfff) return false;
            cp = 0x10000 + ((cp-0xd800)<<10) + low-0xdc00;
            p += 6;
        }
        if (!cp || (cp >= 0xdc00 && cp <= 0xdfff)) return false;
        if (cp < 128) { *dst++ = (char)cp; continue; }
        unsigned tail = cp < 0x800 ? 1 : cp < 0x10000 ? 2 : 3;
        *dst++ = (char)((tail==1 ? 0xc0 : tail==2 ? 0xe0 : 0xf0) | (cp>>(6*tail)));
        while (tail) *dst++ = (char)(0x80 | ((cp>>(6*--tail)) & 63));
    }
    *dst = 0;
    return true;
}

static ol_status_t ol_text(char *dst, size_t cap, const char *s, bool string)
{
    if (!string) return OL_ERR_FORMAT;
    size_t n = strlen(s);
    if (n >= cap) return OL_ERR_FULL;
    memcpy(dst,s,n+1);
    return OL_OK;
}

static bool ol_record_array(unsigned context)
{
    return context==OL_ROWS || context==OL_EPISODES || context==OL_FILES ||
           context==OL_MARKS || context==OL_AUTHORS;
}

static ol_status_t ol_scalar(ol_abs_t *c, ol_abs_frame_t *f, char *s, bool string)
{
    if (!f->array && (f->phase == OL_FIRST || f->phase == OL_NEXT)) {
        if (!string) return OL_ERR_FORMAT;
        f->key = OL_NONE;
        for (unsigned i = 1; i < OL_ARRAY_SIZE(ol_keys); ++i)
            if (!strcmp(s,ol_keys[i])) { f->key = i; break; }
        f->phase = OL_COLON;
        return OL_OK;
    }
    if (f->phase != OL_VALUE && !(f->array && (f->phase==OL_FIRST || f->phase==OL_NEXT)))
        return OL_ERR_FORMAT;
    if (ol_record_array(f->context)) return OL_ERR_FORMAT;
    f->phase = OL_AFTER;
    if (!string && !strcmp(s,"null")) return OL_OK;
    ol_abs_result_t *r = &c->result;
    ol_abs_row_t *row = &r->rows[r->count ? r->count-1 : 0];
    ol_abs_playable_t *ep = &r->playables[r->playable_count ? r->playable_count-1 : 0];
    ol_abs_file_t *file = &r->files[r->file_count ? r->file_count-1 : 0];
    ol_abs_chapter_t *mark = &r->chapters[r->chapter_count ? r->chapter_count-1 : 0];
    unsigned key = f->key;
    uint64_t *number = NULL;
    int scale = 3;
#define OL_COPY(field) return ol_text(field,sizeof(field),s,string)
    switch (f->context) {
    case OL_ITEM:
        if (key == OL_ID) { OL_COPY(row->id); }
        if (key == OL_NAME) { OL_COPY(row->title); }
        if (key == OL_TYPE && string)
            row->kind = !strcmp(s,"book") ? OL_ABS_BOOK : !strcmp(s,"podcast") ? OL_ABS_PODCAST : OL_ABS_UNKNOWN;
        break;
    case OL_MEDIA:
        if (key == OL_DURATION) number = &row->duration_ms;
        break;
    case OL_METADATA:
        if (key == OL_TITLE) { OL_COPY(row->title); }
        if (key == OL_AUTHOR_KEY || key == OL_AUTHOR_NAME) { OL_COPY(row->author); }
        break;
    case OL_AUTHOR:
        if (key == OL_NAME && !row->author[0]) { OL_COPY(row->author); }
        break;
    case OL_EPISODE:
        if (key == OL_ID) { OL_COPY(ep->id); }
        if (key == OL_TITLE) { OL_COPY(ep->title); }
        if (key == OL_DURATION) number = &ep->duration_ms;
        if (key == OL_PUBLISHED) { scale = -3; number = &ep->published_at; }
        break;
    case OL_FILE:
        if (key == OL_INO) { OL_COPY(file->ino); }
        if (key == OL_DURATION) number = &file->duration_ms;
        break;
    case OL_FILE_META:
        if (key == OL_FILENAME) { OL_COPY(file->filename); }
        break;
    case OL_MARK:
        if (key == OL_TITLE) { OL_COPY(mark->title); }
        if (key == OL_START) number = &mark->start_ms;
        if (key == OL_END_KEY) number = &mark->end_ms;
        break;
    case OL_PROGRESS:
        if (key == OL_CURRENT) { c->json.time_seen = true; number = &r->progress.current_ms; }
        if (key == OL_DURATION) number = &r->progress.duration_ms;
        if (key == OL_UPDATED) { number = &r->progress.last_update_ms; scale = 0; }
        if (key == OL_FRACTION) {
            uint64_t ppm;
            if (string || !ol_decimal(s,6,&ppm) || ppm>1000000) return OL_ERR_FORMAT;
            r->progress.progress_ppm = (uint32_t)ppm;
        }
        if (key == OL_FINISHED) {
            if (string || (strcmp(s,"true") && strcmp(s,"false"))) return OL_ERR_FORMAT;
            r->progress.finished = !strcmp(s,"true");
        }
        break;
    default: break;
    }
#undef OL_COPY
    if (number && (string || !ol_decimal(s,scale,number))) return OL_ERR_FORMAT;
    return OL_OK;
}

static unsigned ol_child(const ol_abs_t *c, const ol_abs_frame_t *f, bool array)
{
    unsigned key = f->key;
    switch (f->context) {
    case OL_ROOT:
        if (array && key == (c->op==OL_ABS_LIBRARIES ? OL_LIBS : OL_RESULTS)) return OL_ROWS;
        break;
    case OL_ROWS: if (!array) return OL_ITEM; break;
    case OL_ITEM: if (!array && key==OL_MEDIA_KEY) return OL_MEDIA; break;
    case OL_MEDIA:
        if (!array && key==OL_META) return OL_METADATA;
        if (c->op != OL_ABS_DETAIL || !array) break;
        if (key==OL_AUDIO_FILES) return OL_FILES;
        if (key==OL_CHAPTERS) return OL_MARKS;
        if (key==OL_EPISODES_KEY) return OL_EPISODES;
        break;
    case OL_METADATA: if (array && key==OL_AUTHORS_KEY) return OL_AUTHORS; break;
    case OL_AUTHORS: if (!array) return OL_AUTHOR; break;
    case OL_EPISODES: if (!array) return OL_EPISODE; break;
    case OL_EPISODE: if (!array && key==OL_AUDIO_FILE) return OL_FILE; break;
    case OL_FILES: if (!array) return OL_FILE; break;
    case OL_FILE: if (!array && key==OL_META) return OL_FILE_META; break;
    case OL_MARKS: if (!array) return OL_MARK; break;
    default: break;
    }
    return OL_IGNORE;
}

static ol_status_t ol_open(ol_abs_t *c, bool array)
{
    ol_abs_json_t *j = &c->json;
    ol_abs_result_t *r = &c->result;
    if (j->depth == OL_ABS_MAX_DEPTH) return OL_ERR_FULL;
    unsigned context;
    if (!j->depth) {
        if (array || j->root_done) return OL_ERR_FORMAT;
        context = c->op==OL_ABS_DETAIL ? OL_ITEM : c->op==OL_ABS_GET_PROGRESS ? OL_PROGRESS : OL_ROOT;
    } else {
        ol_abs_frame_t *f = &j->frames[j->depth-1];
        if (f->phase != OL_VALUE && !(f->array && (f->phase==OL_FIRST || f->phase==OL_NEXT)))
            return OL_ERR_FORMAT;
        f->phase = OL_AFTER;
        context = ol_child(c,f,array);
        if (context==OL_IGNORE && (ol_record_array(f->context) ||
            ol_child(c,f,!array)!=OL_IGNORE)) return OL_ERR_FORMAT;
        if (context==OL_FILE && f->context==OL_EPISODE) ++r->playables[r->playable_count-1].segment_count;
    }
    if (context==OL_ROWS) j->list_seen = true;
    if (context==OL_ITEM && ++r->count > OL_ABS_MAX_ROWS) return OL_ERR_FULL;
    if (context==OL_MARK && ++r->chapter_count > OL_ABS_MAX_CHAPTERS) return OL_ERR_FULL;
    if (context==OL_FILE && ++r->file_count > OL_ABS_MAX_FILES) return OL_ERR_FULL;
    if (context==OL_EPISODE) {
        if (r->playable_count == OL_ABS_MAX_PLAYABLES) return OL_ERR_FULL;
        r->playables[r->playable_count++].first_segment = r->file_count;
    }
    j->frames[j->depth++] = (ol_abs_frame_t){.context=context,.array=array};
    return OL_OK;
}

static bool ol_atom_valid(const char *s)
{
    if (!strcmp(s,"true") || !strcmp(s,"false") || !strcmp(s,"null")) return true;
    if (*s=='-') ++s;
    if (*s=='0') ++s;
    else {
        if (!ol_digit(*s)) return false;
        while (ol_digit(*s)) ++s;
    }
    if (*s=='.') {
        if (!ol_digit(*++s)) return false;
        while (ol_digit(*s)) ++s;
    }
    if (*s=='e' || *s=='E') {
        ++s;
        if (*s=='+' || *s=='-') ++s;
        if (!ol_digit(*s)) return false;
        while (ol_digit(*s)) ++s;
    }
    return !*s;
}
static ol_status_t ol_char(ol_abs_t *c, char ch)
{
    ol_abs_json_t *j = &c->json;
    ol_abs_frame_t *f = j->depth ? &j->frames[j->depth-1] : NULL;
    if (j->lex == OL_SKIPPED_STRING) {
        if ((unsigned char)ch < 32) return OL_ERR_FORMAT;
        if (j->hex_left) {
            if (!strchr("0123456789abcdefABCDEF",ch)) return OL_ERR_FORMAT;
            --j->hex_left;
        } else if (j->escape) {
            if (ch=='u') j->hex_left = 4;
            else if (!strchr("\"\\/bfnrt",ch)) return OL_ERR_FORMAT;
            j->escape = false;
        } else if (ch=='\\') j->escape = true;
        else if (ch=='"') { j->lex = OL_IDLE; f->phase = OL_AFTER; }
        return OL_OK;
    }
    if (j->lex == OL_STRING) {
        if ((unsigned char)ch < 32) return OL_ERR_FORMAT;
        if (j->used == OL_ABS_MAX_SCALAR) return OL_ERR_FULL;
        j->scalar[j->used++] = ch;
        if (!j->escape && ch=='"') {
            j->lex = OL_IDLE;
            if (!ol_unquote(j->scalar,j->used)) return OL_ERR_FORMAT;
            return ol_scalar(c,f,j->scalar,true);
        }
        j->escape = !j->escape && ch=='\\';
        return OL_OK;
    }
    if (j->lex == OL_ATOM) {
        if (ch && !strchr(",}] \t\r\n",ch)) {
            if (j->used == OL_ABS_MAX_SCALAR) return OL_ERR_FULL;
            j->scalar[j->used++] = ch;
            return OL_OK;
        }
        j->scalar[j->used] = 0;
        if (!ol_atom_valid(j->scalar)) return OL_ERR_FORMAT;
        j->lex = OL_IDLE;
        ol_status_t rc = ol_scalar(c,f,j->scalar,false);
        if (rc != OL_OK) return rc;
    }
    if (!ch) return OL_ERR_FORMAT;
    if (strchr(" \t\r\n",ch)) return OL_OK;
    if (ch=='{' || ch=='[') return ol_open(c,ch=='[');
    if (!f) return OL_ERR_FORMAT;
    if (ch=='}' || ch==']') {
        if (f->array!=(ch==']') || (f->phase!=OL_AFTER && f->phase!=OL_FIRST)) return OL_ERR_FORMAT;
        if (f->context==OL_ITEM && !ol_abs_id_valid(c->result.rows[c->result.count-1].id)) return OL_ERR_FORMAT;
        if (f->context==OL_EPISODE && !ol_abs_id_valid(c->result.playables[c->result.playable_count-1].id)) return OL_ERR_FORMAT;
        if (--j->depth == 0) j->root_done = true;
    } else if (ch==':') {
        if (f->phase!=OL_COLON) return OL_ERR_FORMAT;
        f->phase = OL_VALUE;
    } else if (ch==',') {
        if (f->phase!=OL_AFTER) return OL_ERR_FORMAT;
        f->phase = OL_NEXT;
    } else {
        j->scalar[0] = ch;
        j->used = 1;
        j->escape = false;
        j->lex = ch=='"' ? OL_STRING : OL_ATOM;
        if (ch=='"' && ((f->phase==OL_VALUE && (!f->key || f->context==OL_IGNORE)) ||
            (f->array && f->context==OL_IGNORE && (f->phase==OL_FIRST || f->phase==OL_NEXT))))
            j->lex = OL_SKIPPED_STRING;
    }
    return OL_OK;
}

ol_status_t ol_abs_json_feed(ol_abs_t *c, const uint8_t *buf, size_t n)
{
    for (size_t i=0; i<n; ++i) {
        ol_status_t rc = ol_char(c,(char)buf[i]);
        if (rc!=OL_OK) return rc;
    }
    return OL_OK;
}

ol_status_t ol_abs_json_finish(ol_abs_t *c)
{
    ol_abs_result_t *r = &c->result;
    if (!c->json.root_done || c->json.lex != OL_IDLE) return OL_ERR_FORMAT;
    if (c->op==OL_ABS_GET_PROGRESS) return c->json.time_seen ? OL_OK : OL_ERR_FORMAT;
    if (c->op!=OL_ABS_DETAIL) return c->json.list_seen ? OL_OK : OL_ERR_FORMAT;
    ol_abs_row_t *item = &r->rows[0];
    snprintf(r->cover,sizeof r->cover,"/api/items/%s/cover",item->id);
    if (item->kind==OL_ABS_BOOK) {
        if (r->playable_count) return OL_ERR_FORMAT;
        ol_abs_playable_t *p = &r->playables[r->playable_count++];
        strcpy(p->id,item->id);
        strcpy(p->title,item->title);
        p->duration_ms = item->duration_ms;
        p->segment_count = r->file_count;
    } else if (item->kind!=OL_ABS_PODCAST) return OL_ERR_FORMAT;
    for (size_t i=0; i<r->playable_count; ++i) {
        ol_abs_playable_t *p = &r->playables[i];
        if (!p->duration_ms) {
            for (size_t k=0; k<p->segment_count; ++k) {
                uint64_t ms = r->files[p->first_segment+k].duration_ms;
                if (UINT64_MAX-p->duration_ms < ms) return OL_ERR_FORMAT;
                p->duration_ms += ms;
            }
        }
    }
    if (item->kind==OL_ABS_BOOK) item->duration_ms = r->playables[0].duration_ms;
    return OL_OK;
}
