/* SPDX-License-Identifier: GPL-3.0-only */
#include "fake_net.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define OL_FAKE_MAX_CHUNK 256

static const char ol_book[] =
    "{\"id\":\"b\",\"mediaType\":\"book\",\"media\":{\"metadata\":{\"title\":\"Book\","
    "\"authors\":[{\"name\":\"Ada\"}]},\"chapters\":[{\"start\":1.5,\"end\":4,\"title\":\"Two\"}],"
    "\"audioFiles\":[{\"ino\":\"1\",\"duration\":2,\"metadata\":{\"filename\":\"one.mp3\"}},"
    "{\"ino\":\"2\",\"duration\":2}]}}";
static const char ol_podcast[] =
    "{\"media\":{\"episodes\":[{\"audioFile\":{\"ino\":\"3\",\"duration\":5.125,"
    "\"metadata\":{\"filename\":\"episode.mp3\"}},\"publishedAt\":1700000000123,"
    "\"title\":\"Episode\",\"id\":\"e\"}],\"metadata\":{\"title\":\"Podcast\"}},"
    "\"id\":\"p\",\"mediaType\":\"podcast\"}";
static const char ol_audio[] = "simulated audio bytes";

static const char *ol_header(const ol_net_request_t *r, const char *name)
{
    for (size_t i=0; i<r->header_count; ++i)
        if (!strcmp(r->headers[i].name,name)) return r->headers[i].value;
    return "";
}
static void ol_route(ol_fake_net_t *f, const ol_net_request_t *r)
{
    const char *path = strstr(r->url,"/api/");
    unsigned limit, page;
    f->body = "";
    f->response = (ol_net_response_t){.status=200,.has_length=true};
    if (f->fault==OL_FAKE_401 || strcmp(ol_header(r,"Authorization"),"Bearer test"))
        f->response.status = 401;
    else if (f->fault==OL_FAKE_500) f->response.status = 500;
    else if (!path) f->response.status = 404;
    else if (f->json_override) f->body = f->json_override;
    else if (!strcmp(path,"/api/libraries"))
        f->body = "{\"libraries\":[{\"id\":\"lib\",\"name\":\"Library\"}]}";
    else if (sscanf(path,"/api/libraries/lib/items?limit=%u&page=%u",&limit,&page)==2) {
        const char *book = "{\"id\":\"b\",\"mediaType\":\"book\"}";
        const char *pod = "{\"id\":\"p\",\"mediaType\":\"podcast\"}";
        uint64_t start = (uint64_t)limit*page;
        snprintf(f->page,sizeof f->page,"{\"results\":[%s%s%s]}",start==0 ? book : "",
                 start==0 && limit>1 ? "," : "",start==1 || (start==0 && limit>1) ? pod : "");
        f->body = f->page;
    } else if (!strcmp(path,"/api/items/b?expanded=1")) f->body = ol_book;
    else if (!strcmp(path,"/api/items/p?expanded=1")) f->body = ol_podcast;
    else if (!strncmp(path,"/api/me/progress/",17)) {
        unsigned index = !strcmp(path,"/api/me/progress/p/e");
        if (!index && strcmp(path,"/api/me/progress/b")) {
            f->response.status = 404;
        } else if (!strcmp(r->method,"PATCH")) {
            if (r->body_len>=sizeof f->progress[index])
                f->response.status = 400;
            else {
                memcpy(f->progress[index],r->body,r->body_len);
                f->progress[index][r->body_len]=0;
                f->response.status = 204;
            }
        } else f->body = f->progress[index][0] ? f->progress[index] : "{\"currentTime\":0}";
    } else if (!strcmp(path,"/api/items/b/file/1") || !strcmp(path,"/api/items/b/file/2") ||
               !strcmp(path,"/api/items/p/file/3")) {
        const char *range = ol_header(r,"Range");
        uint64_t offset;
        if (!*range) f->body = ol_audio;
        else if (sscanf(range,"bytes=%" SCNu64 "-",&offset)==1 && offset<sizeof ol_audio-1) {
            f->response = (ol_net_response_t){.status=206,.has_length=true,.has_range=true,
                .first=offset,.last=sizeof ol_audio-2,.total=sizeof ol_audio-1};
            f->body = ol_audio+offset;
        } else f->response.status = 416;
    } else f->response.status = 404;
    f->size = strlen(f->body);
    f->response.length = f->size;
}
static ol_status_t ol_begin(void *ctx, const ol_net_request_t *r, const ol_net_receiver_t *receiver,
                            ol_net_handle_t *handle)
{
    ol_fake_net_t *f = ctx;
    if (f->receiver || f->wifi!=OL_WIFI_UP) return OL_ERR_STATE;
    if (!r || !receiver || !receiver->capacity || !receiver->buffer || !receiver->headers ||
        !receiver->data || !receiver->end || !handle || !f->chunk) return OL_ERR_ARG;
    f->request = r;
    f->receiver = receiver;
    f->aborted = f->headers_sent = false;
    f->pos = 0;
    *handle = ++f->handle;
    return OL_OK;
}
static void ol_poll(void *ctx)
{
    ol_fake_net_t *f = ctx;
    if (f->wifi==OL_WIFI_CONNECTING) f->wifi=OL_WIFI_UP;
    const ol_net_receiver_t *r = f->receiver;
    if (!r) return;
    ol_status_t rc = OL_OK;
    if (f->aborted || f->fault==OL_FAKE_TIMEOUT) rc=OL_ERR_IO;
    else if (!f->headers_sent) {
        ol_route(f,f->request);
        f->headers_sent = true;
        rc = r->headers(r->ctx,&f->response);
        if (rc==OL_OK) return;
    } else if (f->fault==OL_FAKE_CUT && f->pos>=f->cut_after) rc=OL_ERR_IO;
    else if (f->pos<f->size) {
        size_t n = f->size-f->pos;
        if (n>OL_FAKE_MAX_CHUNK) n=OL_FAKE_MAX_CHUNK;
        if (n>f->chunk) n=f->chunk;
        if (n>r->capacity) n=r->capacity;
        if (f->fault==OL_FAKE_CUT && n>f->cut_after-f->pos) n=f->cut_after-f->pos;
        memcpy(r->buffer,f->body+f->pos,n);
        rc = r->data(r->ctx,r->buffer,n);
        f->pos += n;
        if (rc==OL_OK) return;
    }
    f->receiver = NULL;
    r->end(r->ctx,rc);
}
static void ol_abort(void *ctx, ol_net_handle_t handle)
{
    ol_fake_net_t *f = ctx;
    if (handle==f->handle) f->aborted = true;
}
static ol_wifi_state_t ol_wifi(void *ctx) { return ((ol_fake_net_t *)ctx)->wifi; }
static ol_status_t ol_connect(void *ctx, const char *ssid, const char *psk)
{
    ol_fake_net_t *f = ctx;
    if (!ssid || !*ssid || !psk) return OL_ERR_ARG;
    f->wifi = OL_WIFI_CONNECTING;
    return OL_OK;
}
ol_net_port_t ol_fake_net_init(ol_fake_net_t *f)
{
    *f = (ol_fake_net_t){.chunk=32};
    return (ol_net_port_t){.ctx=f,.tls=false,.max_chunk=OL_FAKE_MAX_CHUNK,.wifi_status=ol_wifi,
        .wifi_connect=ol_connect,.http_begin=ol_begin,.poll=ol_poll,.http_abort=ol_abort};
}
