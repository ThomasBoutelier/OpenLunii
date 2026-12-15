/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef OL_POSIX_NET_H
#define OL_POSIX_NET_H

#include "net/ol_net.h"

#define OL_POSIX_NET_CHUNK 2048
#define OL_POSIX_NET_REQ_BUF 8192
#define OL_POSIX_NET_DEFAULT_TIMEOUT_MS 5000

typedef struct {
    uint32_t connect_timeout_ms;
    uint32_t read_timeout_ms;
    const ol_net_request_t *request;
    const ol_net_receiver_t *receiver;
    uint32_t handle;
    bool aborted;
    uint8_t req_buf[OL_POSIX_NET_REQ_BUF];
    uint8_t chunk_buf[OL_POSIX_NET_CHUNK];
} ol_posix_net_t;

/* Initialize posix_net with default connect and read timeouts (5000 ms). */
ol_net_port_t ol_posix_net_init(ol_posix_net_t *pn);

/* Initialize posix_net with custom connect and read timeouts in milliseconds. */
ol_net_port_t ol_posix_net_init_timeout(ol_posix_net_t *pn, uint32_t connect_timeout_ms,
                                        uint32_t read_timeout_ms);

#endif /* OL_POSIX_NET_H */
