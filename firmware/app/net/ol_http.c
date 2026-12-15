/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_http.h"
#include <stdio.h>
#include <string.h>

static bool ol_token(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || (c && strchr("!#$%&'*+-.^_`|~", c));
}
static bool ol_name(const char *s)
{
    if (!s || !*s) return false;
    while (*s) if (!ol_token(*s++)) return false;
    return true;
}
static bool ol_equal(const char *a, const char *b)
{
    while (*a && *b) {
        char c = *a++, d = *b++;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (d >= 'A' && d <= 'Z') d += 'a' - 'A';
        if (c != d) return false;
    }
    return *a == *b;
}
static bool ol_value(const char *s)
{
    if (!s) return false;
    for (; *s; ++s) if (((unsigned char)*s < 32 && *s != '\t') || *s == 127) return false;
    return true;
}
ol_status_t ol_http_build(const ol_net_request_t *r, uint8_t *out, size_t cap, size_t *used)
{
    if (!r || !used || !out || !ol_name(r->method) || !r->url ||
        (r->body_len && !r->body) || (r->header_count && !r->headers)) return OL_ERR_ARG;
    *used = 0;
    const char *host = r->url;
    if (!strncmp(host, "https://", 8)) host += 8;
    else if (!strncmp(host, "http://", 7)) host += 7;
    else return OL_ERR_ARG;
    for (const char *p = host; *p; ++p)
        if ((unsigned char)*p <= 32 || (unsigned char)*p >= 127 || *p == '#' || *p == '\\')
            return OL_ERR_ARG;
    size_t hn = strcspn(host, "/?");
    if (!hn || hn > 255 || memchr(host, '@', hn)) return OL_ERR_ARG;
    const char *path = host + hn;
    int n = snprintf((char *)out, cap, "%s %s%s HTTP/1.1\r\nHost: %.*s\r\nConnection: close\r\n",
                     r->method, *path == '/' ? "" : "/", path, (int)hn, host);
    if (n < 0 || (size_t)n >= cap) return OL_ERR_FULL;
    size_t pos = (size_t)n;
    if (r->header_count > OL_HTTP_MAX_HEADERS) return OL_ERR_FULL;
    for (size_t i = 0; i < r->header_count; ++i) {
        const ol_net_header_t *h = &r->headers[i];
        if (!ol_name(h->name) || !ol_value(h->value) || ol_equal(h->name,"host") ||
            ol_equal(h->name,"connection") || ol_equal(h->name,"content-length") ||
            ol_equal(h->name,"transfer-encoding")) return OL_ERR_ARG;
        n = snprintf((char *)out + pos, cap-pos, "%s: %s\r\n", h->name, h->value);
        if (n < 0 || (size_t)n >= cap-pos) return OL_ERR_FULL;
        pos += (size_t)n;
    }
    char framing[32 + 3*sizeof(size_t)];
    n = snprintf(framing,sizeof framing,"Content-Length: %zu\r\n\r\n",r->body_len);
    if (n < 0 || (size_t)n >= sizeof framing || (size_t)n > cap-pos) return OL_ERR_FULL;
    memcpy(out+pos,framing,(size_t)n);
    pos += (size_t)n;
    if (r->body_len > cap-pos) return OL_ERR_FULL;
    if (r->body_len) memcpy(out + pos, r->body, r->body_len);
    *used = pos + r->body_len;
    return OL_OK;
}

enum { OL_STATUS, OL_HEADER, OL_FIXED, OL_CLOSE, OL_SIZE, OL_CHUNK, OL_CR,
       OL_LF, OL_TRAILER, OL_DONE };

static ol_status_t ol_end(ol_http_parser_t *p, ol_status_t rc)
{
    p->state = OL_DONE;
    p->error = rc;
    p->receiver.end(p->receiver.ctx, rc);
    return rc;
}
ol_status_t ol_http_init(ol_http_parser_t *p, ol_net_receiver_t r, bool head)
{
    if (!p || !r.capacity || !r.buffer || !r.headers || !r.data || !r.end) return OL_ERR_ARG;
    *p = (ol_http_parser_t){.receiver=r, .head=head};
    return OL_OK;
}
static bool ol_uint(const char **s, unsigned base, uint64_t *v)
{
    const char *p = *s;
    *v = 0;
    for (;; ++p) {
        unsigned d;
        if (*p >= '0' && *p <= '9') d = (unsigned)(*p-'0');
        else if (*p >= 'a' && *p <= 'f') d = (unsigned)(*p-'a'+10);
        else if (*p >= 'A' && *p <= 'F') d = (unsigned)(*p-'A'+10);
        else break;
        if (d >= base) break;
        if (*v > (UINT64_MAX-d)/base) return false;
        *v = *v*base+d;
    }
    if (p == *s) return false;
    *s = p;
    return true;
}
static ol_status_t ol_line(ol_http_parser_t *p)
{
    char *s = p->line;
    ol_net_response_t *r = &p->response;
    if (p->state == OL_STATUS) {
        if ((strncmp(s,"HTTP/1.1 ",9) && strncmp(s,"HTTP/1.0 ",9)) ||
            strspn(s+9,"0123456789") != 3 || (s[12] && s[12]!=' ')) return OL_ERR_FORMAT;
        r->status = (unsigned)((s[9]-'0')*100+(s[10]-'0')*10+s[11]-'0');
        if (r->status < 100 || r->status > 599 || r->status == 101) return OL_ERR_FORMAT;
        p->state = OL_HEADER;
    } else if (p->state == OL_SIZE) {
        const char *v = s;
        if (!ol_uint(&v,16,&p->remaining) || (*v && *v!=';')) return OL_ERR_FORMAT;
        p->state = p->remaining ? OL_CHUNK : OL_TRAILER;
    } else if (!*s) {
        if (p->state == OL_TRAILER) return ol_end(p,OL_OK);
        if (p->chunked && r->has_length) return OL_ERR_FORMAT;
        if (r->status < 200) {
            *r = (ol_net_response_t){0};
            p->chunked = false;
            p->state = OL_STATUS;
            return OL_OK;
        }
        ol_status_t rc = p->receiver.headers(p->receiver.ctx,r);
        if (rc != OL_OK) return rc;
        p->remaining = r->length;
        if (p->head || r->status == 204 || r->status == 304 || (r->has_length && !r->length))
            return ol_end(p,OL_OK);
        p->state = p->chunked ? OL_SIZE : r->has_length ? OL_FIXED : OL_CLOSE;
    } else {
        if (++p->headers > OL_HTTP_MAX_HEADERS) return OL_ERR_FULL;
        char *v = strchr(s,':');
        if (!v) return OL_ERR_FORMAT;
        *v++ = 0;
        if (!ol_name(s)) return OL_ERR_FORMAT;
        v += strspn(v," \t");
        size_t len = strlen(v);
        while (len && (v[len-1]==' ' || v[len-1]=='\t')) v[--len]=0;
        const char *num = v;
        if (ol_equal(s,"content-length")) {
            if (p->state == OL_TRAILER || r->has_length || !ol_uint(&num,10,&r->length) || *num)
                return OL_ERR_FORMAT;
            r->has_length = true;
        } else if (ol_equal(s,"transfer-encoding")) {
            if (p->state == OL_TRAILER || p->chunked || !ol_equal(v,"chunked")) return OL_ERR_FORMAT;
            p->chunked = true;
        } else if (ol_equal(s,"content-range")) {
            if (p->state == OL_TRAILER || r->has_range || strncmp(num,"bytes ",6)) return OL_ERR_FORMAT;
            num += 6;
            if (!ol_uint(&num,10,&r->first) || *num++!='-' || !ol_uint(&num,10,&r->last) ||
                *num++!='/' || !ol_uint(&num,10,&r->total) || *num ||
                r->first > r->last || r->last >= r->total) return OL_ERR_FORMAT;
            r->has_range = true;
        }
    }
    return OL_OK;
}
ol_status_t ol_http_feed(ol_http_parser_t *p, const uint8_t *src, size_t len)
{
    if (!p || (!src && len)) return OL_ERR_ARG;
    while (len) {
        if (p->state == OL_DONE) return OL_ERR_STATE;
        ol_status_t rc = OL_OK;
        if (p->state == OL_FIXED || p->state == OL_CLOSE || p->state == OL_CHUNK) {
            size_t n = len < p->receiver.capacity ? len : p->receiver.capacity;
            if (p->state != OL_CLOSE && n > p->remaining) n = (size_t)p->remaining;
            memmove(p->receiver.buffer,src,n);
            rc = p->receiver.data(p->receiver.ctx,p->receiver.buffer,n);
            if (rc != OL_OK) return ol_end(p,rc);
            src += n;
            len -= n;
            if (p->state != OL_CLOSE && !(p->remaining -= n)) {
                if (p->state == OL_FIXED) ol_end(p,OL_OK);
                else p->state = OL_CR;
            }
        } else {
            unsigned c = *src++;
            --len;
            if (p->state == OL_CR || p->state == OL_LF) {
                if (c != (p->state == OL_CR ? '\r' : '\n')) rc = OL_ERR_FORMAT;
                else p->state = p->state == OL_CR ? OL_LF : OL_SIZE;
            } else if (p->cr) {
                p->cr = false;
                p->line[p->used] = 0;
                p->used = 0;
                rc = c == '\n' ? ol_line(p) : OL_ERR_FORMAT;
            } else if (c == '\r') p->cr = true;
            else if ((c < 32 && c != '\t') || c == 127) rc = OL_ERR_FORMAT;
            else if (p->used == OL_HTTP_MAX_LINE) rc = OL_ERR_FULL;
            else p->line[p->used++] = (char)c;
        }
        if (rc != OL_OK) return ol_end(p,rc);
    }
    return p->error;
}
ol_status_t ol_http_finish(ol_http_parser_t *p)
{
    if (!p) return OL_ERR_ARG;
    if (p->state == OL_DONE) return p->error;
    return ol_end(p,p->state == OL_CLOSE ? OL_OK : OL_ERR_FORMAT);
}
