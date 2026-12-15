/* SPDX-License-Identifier: GPL-3.0-only */
#include "ol_test.h"
#include "net/ol_http.h"

typedef struct {
    ol_net_response_t response;
    char data[32];
    size_t n;
    unsigned ends, headers;
    ol_status_t status;
} ol_capture_t;
static ol_status_t ol_headers(void *ctx, const ol_net_response_t *r)
{
    ol_capture_t *c = ctx;
    c->response = *r;
    ++c->headers;
    return OL_OK;
}
static ol_status_t ol_data(void *ctx, const uint8_t *buf, size_t n)
{
    ol_capture_t *c = ctx;
    if (n>3 || n>=sizeof c->data-c->n) return OL_ERR_FULL;
    memcpy(c->data+c->n,buf,n);
    c->n+=n;
    return OL_OK;
}
static void ol_end(void *ctx, ol_status_t rc)
{
    ol_capture_t *c = ctx;
    ++c->ends;
    c->status = rc;
}
static ol_capture_t ol_parse(const char *wire, size_t stride, bool head)
{
    uint8_t buf[3];
    ol_capture_t c = {0};
    ol_http_parser_t parser;
    ol_net_receiver_t r = {&c,buf,sizeof buf,ol_headers,ol_data,ol_end};
    OL_CHECK_EQ_INT(ol_http_init(&parser,r,head),OL_OK);
    size_t remaining = strlen(wire);
    while (remaining) {
        size_t n = remaining<stride ? remaining : stride;
        if (ol_http_feed(&parser,(const uint8_t *)wire,n)!=OL_OK) break;
        remaining -= n;
        wire += n;
    }
    ol_status_t rc = ol_http_finish(&parser);
    OL_CHECK_EQ_INT(rc,c.status);
    OL_CHECK_EQ_INT(c.ends,1);
    return c;
}
OL_TEST(ol_framing)
{
    const char *chunked = "HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 206 Partial\r\n"
        "Content-Range: bytes 3-10/11\r\nTransfer-Encoding: Chunked\r\n\r\n"
        "5;ext=x\r\nhello\r\n3\r\n123\r\n0\r\nTrailer-Example: yes\r\n\r\n";
    for (size_t stride=1; stride<=strlen(chunked); ++stride) {
        ol_capture_t c = ol_parse(chunked,stride,false);
        OL_CHECK_EQ_INT(c.status,OL_OK);
        OL_CHECK_EQ_INT(c.headers,1);
        OL_CHECK_EQ_INT(c.response.status,206);
        OL_CHECK_EQ_INT(c.response.first,3);
        OL_CHECK_EQ_INT(c.response.last,10);
        OL_CHECK_EQ_INT(c.response.total,11);
        OL_CHECK_EQ_STR(c.data,"hello123");
    }
    ol_capture_t close = ol_parse("HTTP/1.0 200 OK\r\n\r\neof",1,false);
    OL_CHECK_EQ_STR(close.data,"eof");
    OL_CHECK_EQ_INT(close.status,OL_OK);
    const char *fixed = "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\n";
    OL_CHECK_EQ_INT(ol_parse(fixed,2,true).status,OL_OK);
    OL_CHECK_EQ_INT(ol_parse(fixed,2,false).status,OL_ERR_FORMAT);
    ol_capture_t c = ol_parse("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nabcd",1,false);
    OL_CHECK_EQ_STR(c.data,"abcd");
    OL_CHECK_EQ_INT(c.status,OL_OK);
}
OL_TEST(ol_malformed)
{
    const char *cases[] = {
        "HTTP/1.1 x\r\n", "HTTP/1.1 200 OK\n",
        "HTTP/1.1 200 OK\r\nContent-Length: 18446744073709551616\r\n",
        "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nTransfer-Encoding: chunked\r\n\r\n",
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nX\r\n",
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nab\rX",
        "HTTP/1.1 206 Partial\r\nContent-Range: bytes 4-2/3\r\n"
    };
    for (size_t i=0;i<OL_ARRAY_SIZE(cases);++i)
        OL_CHECK_EQ_INT(ol_parse(cases[i],1,false).status,OL_ERR_FORMAT);
    char line[OL_HTTP_MAX_LINE+2];
    memset(line,'x',sizeof line-1);
    line[sizeof line-1]=0;
    OL_CHECK_EQ_INT(ol_parse(line,1,false).status,OL_ERR_FULL);
}
OL_TEST(ol_request)
{
    uint8_t out[256];
    const uint8_t body[] = {0,255};
    ol_net_header_t h = {"Authorization","Bearer test"};
    ol_net_request_t r = {"PATCH","https://abs:123/api/x",&h,1,body,2};
    size_t used;
    const char *prefix = "PATCH /api/x HTTP/1.1\r\nHost: abs:123\r\nConnection: close\r\n"
        "Authorization: Bearer test\r\nContent-Length: 2\r\n\r\n";
    OL_CHECK_EQ_INT(ol_http_build(&r,out,sizeof out,&used),OL_OK);
    OL_CHECK_EQ_INT(used,strlen(prefix)+2);
    OL_CHECK(!memcmp(out,prefix,strlen(prefix)));
    OL_CHECK(!memcmp(out+strlen(prefix),body,2));
    OL_CHECK_EQ_INT(ol_http_build(&r,out,used-1,&used),OL_ERR_FULL);
    h.value="x\r\nBad: y";
    OL_CHECK_EQ_INT(ol_http_build(&r,out,sizeof out,&used),OL_ERR_ARG);
}
int main(void) { return OL_RUN(ol_framing,ol_malformed,ol_request); }
