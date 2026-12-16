/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_abs_internal.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

bool ol_abs_id_valid(const char *s)
{
    if (!s || !*s || strlen(s)>OL_ABS_MAX_ID) return false;
    for (; *s; ++s) {
        char c = *s;
        if (!(c >= '0' && c <= '9') && !(c >= 'A' && c <= 'Z') &&
            !(c >= 'a' && c <= 'z') && c!='_' && c!='-') return false;
    }
    return true;
}
bool ol_abs_key_valid(const char *key)
{
    if (!key) return false;
    const char *slash = strchr(key, '/');
    if (!slash) return ol_abs_id_valid(key);
    size_t n = (size_t)(slash - key);
    if (!n || n > OL_ABS_MAX_ID) return false;
    char item[OL_ABS_MAX_ID+1] = {0};
    memcpy(item, key, n);
    return ol_abs_id_valid(item) && ol_abs_id_valid(slash + 1);
}
ol_status_t ol_abs_init(ol_abs_t *c, ol_net_port_t net, const char *base, const char *token)
{
    if (!c || !net.http_begin || !net.poll || !net.http_abort || !net.max_chunk ||
        !base || !token || !*token || strlen(base)>=sizeof c->base ||
        strlen(token)+8>sizeof c->bearer) return OL_ERR_ARG;
    size_t scheme;
    if (!strncmp(base,"https://",8) && net.tls) scheme = 8;
    else if (!strncmp(base,"http://",7)) scheme = 7;
    else return OL_ERR_ARG;
    if (!base[scheme] || base[scheme]=='/' || strpbrk(base,"?#@\\")) return OL_ERR_ARG;
    for (const char *p=base; *p; ++p) if ((unsigned char)*p<=32 || (unsigned char)*p>=127) return OL_ERR_ARG;
    for (const char *p=token; *p; ++p) if ((unsigned char)*p<=32 || (unsigned char)*p>=127) return OL_ERR_ARG;
    memset(c,0,sizeof *c);
    c->net = net;
    strcpy(c->base,base);
    size_t n = strlen(base);
    while (c->base[n-1]=='/') c->base[--n]=0;
    snprintf(c->bearer,sizeof c->bearer,"Bearer %s",token);
    return OL_OK;
}
ol_status_t ol_abs_status(const ol_abs_t *c)
{
    if (!c) return OL_ERR_ARG;
    if (c->busy) return OL_ERR_BUSY;
    if (c->http_status == 401 || c->http_status == 403) return OL_ERR_AUTH;
    if (c->http_status == 404) return OL_ERR_NOT_FOUND;
    return c->status;
}
ol_status_t ol_abs_set_token(ol_abs_t *c, const char *token)
{
    if (!c || !token || !*token || strlen(token) + 8 > sizeof c->bearer) return OL_ERR_ARG;
    if (c->busy) return OL_ERR_STATE;
    for (const char *p = token; *p; ++p) {
        if ((unsigned char)*p <= 32 || (unsigned char)*p >= 127) return OL_ERR_ARG;
    }
    snprintf(c->bearer, sizeof c->bearer, "Bearer %s", token);
    return OL_OK;
}
static ol_status_t ol_headers(void *ctx, const ol_net_response_t *r)
{
    ol_abs_t *c = ctx;
    c->http_status = r->status;
    if (r->status == 404) return OL_ERR_NOT_FOUND;
    if (c->op == OL_ABS_PATCH) return r->status >= 200 && r->status < 300 ? OL_OK : OL_ERR_IO;
    if (c->op != OL_ABS_DOWNLOAD) return r->status == 200 ? OL_OK : OL_ERR_IO;
    if (c->offset) {
        if (r->status!=206 || !r->has_range || r->first!=c->offset ||
            r->last < r->first || !r->total || r->last!=r->total-1 ||
            (r->has_length && r->length!=r->total-r->first)) return OL_ERR_FORMAT;
        c->expected = r->total;
        c->expected_known = true;
    } else {
        if (r->status!=200 || r->has_range) return OL_ERR_IO;
        c->expected = r->length;
        c->expected_known = r->has_length;
    }
    return OL_OK;
}
static ol_status_t ol_data(void *ctx, const uint8_t *buf, size_t n)
{
    ol_abs_t *c = ctx;
    if (c->op == OL_ABS_PATCH) return OL_OK;
    if (c->op != OL_ABS_DOWNLOAD) return ol_abs_json_feed(c,buf,n);
    if (n > UINT64_MAX-c->offset || (c->expected_known && n > c->expected-c->offset))
        return OL_ERR_FORMAT;
    ol_status_t rc = c->writer.write(c->writer.ctx,c->offset,buf,n);
    if (rc==OL_OK) c->offset += n;
    return rc;
}
static void ol_end(void *ctx, ol_status_t status)
{
    ol_abs_t *c = ctx;
    if (status==OL_OK && c->op==OL_ABS_DOWNLOAD && c->expected_known && c->offset!=c->expected)
        status = OL_ERR_FORMAT;
    if (status==OL_OK && c->op!=OL_ABS_PATCH && c->op!=OL_ABS_DOWNLOAD)
        status = ol_abs_json_finish(c);
    if (c->replay_queue) {
        if (status==OL_OK) {
            ol_status_t ack = ol_abs_ack(c->replay_queue,&c->sent);
            if (ack!=OL_ERR_STATE) status = ack; /* A newer local edit stays queued. */
        }
        c->replay_queue = NULL;
    }
    if (status!=OL_OK) memset(&c->result,0,sizeof c->result);
    c->status = status;
    c->busy = false;
}
static ol_status_t ol_start(ol_abs_t *c, ol_abs_op_t op, const char *path)
{
    if (c->busy) return OL_ERR_STATE;
    int n = snprintf(c->url,sizeof c->url,"%s%s",c->base,path);
    if (n<0 || (size_t)n>=sizeof c->url) return OL_ERR_FULL;
    c->op = op;
    memset(&c->result,0,sizeof c->result);
    memset(&c->json,0,sizeof c->json);
    c->http_status = 0;
    c->expected_known = false;
    c->headers[0] = (ol_net_header_t){"Authorization",c->bearer};
    c->request = (ol_net_request_t){.method="GET",.url=c->url,.headers=c->headers,.header_count=1};
    if (op==OL_ABS_PATCH) {
        c->headers[c->request.header_count++] = (ol_net_header_t){"Content-Type","application/json"};
        c->request.method = "PATCH";
        c->request.body = (const uint8_t *)c->body;
        c->request.body_len = strlen(c->body);
    }
    if (op==OL_ABS_DOWNLOAD && c->offset) {
        snprintf(c->range,sizeof c->range,"bytes=%" PRIu64 "-",c->offset);
        c->headers[c->request.header_count++] = (ol_net_header_t){"Range",c->range};
    }
    size_t cap = c->net.max_chunk < sizeof c->buffer ? c->net.max_chunk : sizeof c->buffer;
    c->receiver = (ol_net_receiver_t){c,c->buffer,cap,ol_headers,ol_data,ol_end};
    c->status = c->net.http_begin(c->net.ctx,&c->request,&c->receiver,&c->handle);
    c->busy = c->status==OL_OK;
    return c->status;
}
ol_status_t ol_abs_libraries(ol_abs_t *c)
{
    return c ? ol_start(c,OL_ABS_LIBRARIES,"/api/libraries") : OL_ERR_ARG;
}
ol_status_t ol_abs_items(ol_abs_t *c, const char *id, unsigned limit, unsigned page)
{
    if (!c || !ol_abs_id_valid(id) || !limit || limit>OL_ABS_MAX_ROWS) return OL_ERR_ARG;
    char path[144];
    snprintf(path,sizeof path,"/api/libraries/%s/items?limit=%u&page=%u",id,limit,page);
    return ol_start(c,OL_ABS_ITEMS,path);
}
ol_status_t ol_abs_detail(ol_abs_t *c, const char *id)
{
    if (!c || !ol_abs_id_valid(id)) return OL_ERR_ARG;
    char path[112];
    snprintf(path,sizeof path,"/api/items/%s?expanded=1",id);
    return ol_start(c,OL_ABS_DETAIL,path);
}
static ol_status_t ol_progress_request(ol_abs_t *c, const char *id, ol_abs_op_t op)
{
    char path[OL_ABS_MAX_KEY+20];
    snprintf(path,sizeof path,"/api/me/progress/%s",id);
    return ol_start(c,op,path);
}
ol_status_t ol_abs_get_progress(ol_abs_t *c, const char *id)
{
    if (!c || !ol_abs_key_valid(id)) return OL_ERR_ARG;
    return ol_progress_request(c,id,OL_ABS_GET_PROGRESS);
}
ol_status_t ol_abs_patch(ol_abs_t *c, const char *id, const ol_abs_progress_t *p)
{
    if (!c || !ol_abs_key_valid(id) || !p || p->progress_ppm>1000000) return OL_ERR_ARG;
    if (c->busy) return OL_ERR_STATE;
    int n = snprintf(c->body,sizeof c->body,
        "{\"currentTime\":%" PRIu64 ".%03u,\"duration\":%" PRIu64 ".%03u,"
        "\"progress\":%u.%06u,\"isFinished\":%s,\"lastUpdate\":%" PRIu64 "}",
        p->current_ms/1000,(unsigned)(p->current_ms%1000),p->duration_ms/1000,
        (unsigned)(p->duration_ms%1000),(unsigned)(p->progress_ppm/1000000),
        (unsigned)(p->progress_ppm%1000000),p->finished?"true":"false",p->last_update_ms);
    if (n<0 || (size_t)n>=sizeof c->body) return OL_ERR_FULL;
    return ol_progress_request(c,id,OL_ABS_PATCH);
}
ol_status_t ol_abs_download(ol_abs_t *c, const char *id, const char *ino, uint64_t offset,
                            ol_abs_writer_t writer)
{
    if (!c || !ol_abs_id_valid(id) || !ol_abs_id_valid(ino) || !writer.write) return OL_ERR_ARG;
    if (c->busy) return OL_ERR_STATE;
    char path[160];
    snprintf(path,sizeof path,"/api/items/%s/file/%s",id,ino);
    c->offset = offset;
    c->writer = writer;
    return ol_start(c,OL_ABS_DOWNLOAD,path);
}

ol_status_t ol_abs_replay(ol_abs_t *c, ol_abs_queue_t *q)
{
    if (!c || !q) return OL_ERR_ARG;
    if (c->busy) return OL_ERR_STATE;
    if (!q->count) return OL_ERR_NOT_FOUND;
    c->sent = q->entries[0];
    ol_status_t rc = ol_abs_patch(c,c->sent.id,&c->sent.value);
    if (rc==OL_OK) c->replay_queue = q;
    return rc;
}
