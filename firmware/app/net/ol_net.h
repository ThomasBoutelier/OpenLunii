/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_NET_H
#define OL_NET_H

#include "core/ol_common.h"

typedef enum { OL_WIFI_DOWN, OL_WIFI_CONNECTING, OL_WIFI_UP, OL_WIFI_ERROR } ol_wifi_state_t;
typedef uint32_t ol_net_handle_t;
typedef struct { const char *name, *value; } ol_net_header_t;

typedef struct {
    unsigned status;
    bool has_length, has_range;
    uint64_t length, first, last, total; /* Inclusive byte offsets and known total. */
} ol_net_response_t;

typedef struct {
    const char *method, *url;
    const ol_net_header_t *headers;
    size_t header_count;
    const uint8_t *body;
    size_t body_len;
} ol_net_request_t;

typedef struct {
    void *ctx;
    uint8_t *buffer;
    size_t capacity;
    ol_status_t (*headers)(void *, const ol_net_response_t *);
    ol_status_t (*data)(void *, const uint8_t *, size_t);
    void (*end)(void *, ol_status_t);
} ol_net_receiver_t;

/* Keep request and receiver storage alive until end. Connect and begin return
 * immediately. Only poll dispatches callbacks: headers, bounded data slices,
 * then exactly one end (also on abort or callback failure). No reentrancy.
 * Data is borrowed until data returns. Never forward credentials on redirect.
 * TLS capability requires certificate chain and hostname verification.
 *
 * HYP (stock V3 ESP-AT): AT+HTTPCLIENT may limit custom Bearer/Range headers
 * and streaming. AT+CIPSTART "SSL" plus manual HTTP using AT+CIPSEND may be
 * an alternative. Measure AT and SDIO buffers before advertising max_chunk.
 * Command availability, certificate provisioning and throughput are unverified. */
typedef struct {
    void *ctx;
    bool tls;
    size_t max_chunk;
    uint32_t indicative_bytes_per_second; /* 0 if unknown */
    ol_wifi_state_t (*wifi_status)(void *);
    ol_status_t (*wifi_connect)(void *, const char *ssid, const char *psk);
    ol_status_t (*http_begin)(void *, const ol_net_request_t *, const ol_net_receiver_t *,
                              ol_net_handle_t *);
    void (*poll)(void *);
    void (*http_abort)(void *, ol_net_handle_t);
} ol_net_port_t;

#endif
