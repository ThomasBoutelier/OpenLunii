/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_HTTP_H
#define OL_HTTP_H
#include "ol_net.h"

#define OL_HTTP_MAX_LINE 512
#define OL_HTTP_MAX_HEADERS 48

/* Build headers and binary body, returning the byte count in used. */
ol_status_t ol_http_build(const ol_net_request_t *request, uint8_t *out, size_t cap, size_t *used);
typedef struct {
    ol_net_receiver_t receiver;
    ol_net_response_t response;
    char line[OL_HTTP_MAX_LINE + 1];
    size_t used;
    uint64_t remaining;
    unsigned state, headers;
    bool cr, chunked, head;
    ol_status_t error;
} ol_http_parser_t;

/* One response per connection. Set head for HEAD requests. Call finish at EOF.
 * The parser emits end exactly once. */
ol_status_t ol_http_init(ol_http_parser_t *, ol_net_receiver_t, bool head);
ol_status_t ol_http_feed(ol_http_parser_t *, const uint8_t *, size_t);
ol_status_t ol_http_finish(ol_http_parser_t *);
#endif
