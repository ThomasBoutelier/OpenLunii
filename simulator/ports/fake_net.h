/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_FAKE_NET_H
#define OL_FAKE_NET_H
#include "net/ol_net.h"
typedef enum { OL_FAKE_OK, OL_FAKE_CUT, OL_FAKE_401, OL_FAKE_500, OL_FAKE_TIMEOUT } ol_fake_fault_t;
typedef struct {
    ol_wifi_state_t wifi;
    size_t chunk, cut_after;
    ol_fake_fault_t fault;
    const char *json_override;
    const ol_net_request_t *request;
    const ol_net_receiver_t *receiver;
    ol_net_response_t response;
    const char *body;
    size_t pos, size;
    unsigned handle;
    bool headers_sent, aborted;
    char page[512], progress[2][256];
} ol_fake_net_t;
/* The fixture accepts Bearer test. Set chunk and faults between requests. */
ol_net_port_t ol_fake_net_init(ol_fake_net_t *);
#endif
