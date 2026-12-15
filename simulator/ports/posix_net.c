/* SPDX-License-Identifier: GPL-3.0-only */
#include "posix_net.h"
#include "net/ol_http.h"
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static ol_wifi_state_t ol_posix_wifi_status(void *ctx)
{
    (void)ctx;
    return OL_WIFI_UP;
}

static ol_status_t ol_posix_wifi_connect(void *ctx, const char *ssid, const char *psk)
{
    (void)ctx;
    (void)ssid;
    (void)psk;
    return OL_OK;
}

static ol_status_t ol_posix_http_begin(void *ctx, const ol_net_request_t *req,
                                      const ol_net_receiver_t *receiver,
                                      ol_net_handle_t *handle)
{
    ol_posix_net_t *pn = (ol_posix_net_t *)ctx;
    if (!pn || !req || !receiver || !handle) return OL_ERR_ARG;
    if (pn->receiver != NULL) return OL_ERR_STATE;
    if (!receiver->capacity || !receiver->buffer || !receiver->headers ||
        !receiver->data || !receiver->end) return OL_ERR_ARG;

    pn->request = req;
    pn->receiver = receiver;
    pn->aborted = false;
    *handle = ++pn->handle;
    return OL_OK;
}

static void ol_posix_http_abort(void *ctx, ol_net_handle_t handle)
{
    ol_posix_net_t *pn = (ol_posix_net_t *)ctx;
    if (!pn) return;
    if (pn->receiver && pn->handle == handle) {
        pn->aborted = true;
    }
}

static ol_status_t ol_posix_parse_url(const char *url, char *host, size_t host_cap,
                                      char *port, size_t port_cap)
{
    if (!url || strncmp(url, "http://", 7) != 0) return OL_ERR_UNSUPPORTED;
    const char *p = url + 7;
    const char *slash = strchr(p, '/');
    const char *host_end = slash ? slash : p + strlen(p);
    const char *colon = NULL;

    for (const char *s = p; s < host_end; ++s) {
        if (*s == ':') {
            colon = s;
            break;
        }
    }

    if (colon) {
        size_t hlen = (size_t)(colon - p);
        size_t plen = (size_t)(host_end - (colon + 1));
        if (hlen >= host_cap || plen >= port_cap || hlen == 0 || plen == 0) return OL_ERR_ARG;
        memcpy(host, p, hlen);
        host[hlen] = '\0';
        memcpy(port, colon + 1, plen);
        port[plen] = '\0';
    } else {
        size_t hlen = (size_t)(host_end - p);
        if (hlen >= host_cap || hlen == 0) return OL_ERR_ARG;
        memcpy(host, p, hlen);
        host[hlen] = '\0';
        snprintf(port, port_cap, "80");
    }
    return OL_OK;
}

static int ol_posix_connect(const char *host, const char *port, uint32_t conn_timeout_ms,
                            uint32_t read_timeout_ms, ol_status_t *out_status)
{
    struct addrinfo hints;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = NULL;
    int gai_err = getaddrinfo(host, port, &hints, &res);
    if (gai_err != 0 || !res) {
        *out_status = OL_ERR_COMM;
        return -1;
    }

    int sock = -1;
    ol_status_t last_status = OL_ERR_COMM;

    for (struct addrinfo *rp = res; rp != NULL; rp = rp->ai_next) {
        int s = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (s < 0) continue;

        int flags = fcntl(s, F_GETFL, 0);
        if (flags < 0 || fcntl(s, F_SETFL, flags | O_NONBLOCK) < 0) {
            close(s);
            continue;
        }

        int cr = connect(s, rp->ai_addr, rp->ai_addrlen);
        if (cr < 0) {
            if (errno == EINPROGRESS) {
                fd_set wfds;
                fd_set efds;
                FD_ZERO(&wfds);
                FD_SET(s, &wfds);
                FD_ZERO(&efds);
                FD_SET(s, &efds);

                struct timeval tv;
                tv.tv_sec = (time_t)(conn_timeout_ms / 1000);
                tv.tv_usec = (suseconds_t)((conn_timeout_ms % 1000) * 1000);

                int sel = select(s + 1, NULL, &wfds, &efds, &tv);
                if (sel == 0) {
                    last_status = OL_ERR_TIMEOUT;
                    close(s);
                    continue;
                }
                if (sel < 0) {
                    last_status = OL_ERR_COMM;
                    close(s);
                    continue;
                }

                int so_err = 0;
                socklen_t optlen = sizeof so_err;
                if (getsockopt(s, SOL_SOCKET, SO_ERROR, &so_err, &optlen) < 0 || so_err != 0) {
                    last_status = (so_err == ETIMEDOUT) ? OL_ERR_TIMEOUT : OL_ERR_COMM;
                    close(s);
                    continue;
                }
            } else {
                last_status = (errno == ETIMEDOUT) ? OL_ERR_TIMEOUT : OL_ERR_COMM;
                close(s);
                continue;
            }
        }

        /* Connected: restore blocking mode */
        if (fcntl(s, F_SETFL, flags) < 0) {
            close(s);
            continue;
        }

        /* Set read/write timeout */
        struct timeval rtv;
        rtv.tv_sec = (time_t)(read_timeout_ms / 1000);
        rtv.tv_usec = (suseconds_t)((read_timeout_ms % 1000) * 1000);
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &rtv, sizeof rtv);
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &rtv, sizeof rtv);

        sock = s;
        break;
    }

    freeaddrinfo(res);
    if (sock < 0) {
        *out_status = last_status;
        return -1;
    }

    *out_status = OL_OK;
    return sock;
}

static void ol_posix_poll(void *ctx)
{
    ol_posix_net_t *pn = (ol_posix_net_t *)ctx;
    if (!pn || !pn->receiver) return;

    const ol_net_receiver_t r = *pn->receiver;
    const ol_net_request_t *req = pn->request;

    if (pn->aborted) {
        pn->receiver = NULL;
        pn->request = NULL;
        r.end(r.ctx, OL_ERR_IO);
        return;
    }

    char host[256];
    char port[16];
    ol_status_t url_rc = ol_posix_parse_url(req->url, host, sizeof host, port, sizeof port);
    if (url_rc != OL_OK) {
        pn->receiver = NULL;
        pn->request = NULL;
        r.end(r.ctx, url_rc);
        return;
    }

    ol_status_t conn_st = OL_OK;
    int sock = ol_posix_connect(host, port, pn->connect_timeout_ms, pn->read_timeout_ms, &conn_st);
    if (sock < 0) {
        pn->receiver = NULL;
        pn->request = NULL;
        r.end(r.ctx, conn_st);
        return;
    }

    size_t req_bytes = 0;
    ol_status_t build_rc = ol_http_build(req, pn->req_buf, sizeof pn->req_buf, &req_bytes);
    if (build_rc != OL_OK) {
        close(sock);
        pn->receiver = NULL;
        pn->request = NULL;
        r.end(r.ctx, build_rc);
        return;
    }

    size_t sent = 0;
    while (sent < req_bytes) {
        if (pn->aborted) {
            close(sock);
            pn->receiver = NULL;
            pn->request = NULL;
            r.end(r.ctx, OL_ERR_IO);
            return;
        }
        ssize_t sn = send(sock, pn->req_buf + sent, req_bytes - sent, 0);
        if (sn < 0) {
            if (errno == EINTR) continue;
            ol_status_t err = (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT)
                                  ? OL_ERR_TIMEOUT
                                  : OL_ERR_COMM;
            close(sock);
            pn->receiver = NULL;
            pn->request = NULL;
            r.end(r.ctx, err);
            return;
        }
        sent += (size_t)sn;
    }

    ol_http_parser_t parser;
    bool is_head = (strcmp(req->method, "HEAD") == 0);
    ol_status_t parse_init_rc = ol_http_init(&parser, r, is_head);
    if (parse_init_rc != OL_OK) {
        close(sock);
        pn->receiver = NULL;
        pn->request = NULL;
        r.end(r.ctx, parse_init_rc);
        return;
    }

    for (;;) {
        if (pn->aborted) {
            close(sock);
            pn->receiver = NULL;
            pn->request = NULL;
            r.end(r.ctx, OL_ERR_IO);
            return;
        }

        ssize_t rn = recv(sock, pn->chunk_buf, sizeof pn->chunk_buf, 0);
        if (rn < 0) {
            if (errno == EINTR) continue;
            ol_status_t err = (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT)
                                  ? OL_ERR_TIMEOUT
                                  : OL_ERR_COMM;
            close(sock);
            pn->receiver = NULL;
            pn->request = NULL;
            r.end(r.ctx, err);
            return;
        }

        if (rn == 0) {
            /* Server closed socket: finish parser (handles close-delimited and errors) */
            close(sock);
            pn->receiver = NULL;
            pn->request = NULL;
            ol_http_finish(&parser);
            return;
        }

        ol_status_t feed_rc = ol_http_feed(&parser, pn->chunk_buf, (size_t)rn);
        if (parser.state == 9 /* OL_DONE */ || feed_rc != OL_OK) {
            close(sock);
            pn->receiver = NULL;
            pn->request = NULL;
            return;
        }
    }
}

ol_net_port_t ol_posix_net_init_timeout(ol_posix_net_t *pn, uint32_t connect_timeout_ms,
                                        uint32_t read_timeout_ms)
{
    memset(pn, 0, sizeof *pn);
    pn->connect_timeout_ms = connect_timeout_ms ? connect_timeout_ms : OL_POSIX_NET_DEFAULT_TIMEOUT_MS;
    pn->read_timeout_ms = read_timeout_ms ? read_timeout_ms : OL_POSIX_NET_DEFAULT_TIMEOUT_MS;

    ol_net_port_t port;
    memset(&port, 0, sizeof port);
    port.ctx = pn;
    port.tls = false;
    port.max_chunk = OL_POSIX_NET_CHUNK;
    port.indicative_bytes_per_second = 0;
    port.wifi_status = ol_posix_wifi_status;
    port.wifi_connect = ol_posix_wifi_connect;
    port.http_begin = ol_posix_http_begin;
    port.poll = ol_posix_poll;
    port.http_abort = ol_posix_http_abort;
    return port;
}

ol_net_port_t ol_posix_net_init(ol_posix_net_t *pn)
{
    return ol_posix_net_init_timeout(pn, OL_POSIX_NET_DEFAULT_TIMEOUT_MS,
                                    OL_POSIX_NET_DEFAULT_TIMEOUT_MS);
}
