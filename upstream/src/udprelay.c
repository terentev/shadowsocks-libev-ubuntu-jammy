/*
 * udprelay.c - Setup UDP relay for both client and server
 *
 * Copyright (C) 2013 - 2019, Max Lv <max.c.lv@gmail.com>
 *
 * This file is part of the shadowsocks-libev.
 *
 * shadowsocks-libev is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * shadowsocks-libev is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with shadowsocks-libev; see the file COPYING. If not, see
 * <http://www.gnu.org/licenses/>.
 */

#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <locale.h>
#include <signal.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#ifndef __MINGW32__
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#endif
#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#if defined(HAVE_SYS_IOCTL_H) && defined(HAVE_NET_IF_H) && defined(__linux__)
#include <net/if.h>
#include <sys/ioctl.h>
#define SET_INTERFACE
#endif

#include <libcork/core.h>

#include "utils.h"
#include "netutils.h"
#include "cache.h"
#include "udprelay.h"
#ifdef SS_TUNNEL_OPENSSL_CHACHA20
#include "udp_chacha20.h"
#endif
#include "winsock.h"

#ifdef MODULE_REMOTE
#define MAX_UDP_CONN_NUM 512
#else
#define MAX_UDP_CONN_NUM 256
#endif

#ifdef MODULE_REMOTE
#ifdef MODULE_
#error "MODULE_REMOTE and MODULE_LOCAL should not be both defined"
#endif
#endif

#ifndef EAGAIN
#define EAGAIN EWOULDBLOCK
#endif

#ifndef EWOULDBLOCK
#define EWOULDBLOCK EAGAIN
#endif

#ifndef SS_TUNNEL_UDP_STAGE
#define SS_TUNNEL_UDP_STAGE 5
#endif
#ifndef SS_TUNNEL_UDP_BATCH_SIZE
#define SS_TUNNEL_UDP_BATCH_SIZE 32
#endif

#if defined(MODULE_TUNNEL) && SS_TUNNEL_UDP_STAGE >= 10
#include "stream.h"
#endif

#if defined(__linux__) && defined(MODULE_TUNNEL) && defined(HAVE_RECVMMSG) && defined(HAVE_SENDMMSG) && SS_TUNNEL_UDP_STAGE >= 4
#define TUNNEL_UDP_BATCH_SIZE SS_TUNNEL_UDP_BATCH_SIZE
static buffer_t tunnel_reply_buffers[TUNNEL_UDP_BATCH_SIZE];
#if SS_TUNNEL_UDP_STAGE >= 5
static buffer_t tunnel_request_buffers[TUNNEL_UDP_BATCH_SIZE];
#endif
#endif
#ifdef MODULE_TUNNEL
static buffer_t tunnel_request_buffer;
static buffer_t tunnel_single_reply_buffer;
#endif

static void server_recv_cb(EV_P_ ev_io *w, int revents);
static void remote_recv_cb(EV_P_ ev_io *w, int revents);
static void remote_timeout_cb(EV_P_ ev_timer *watcher, int revents);

static char *hash_key(const int af, const struct sockaddr_storage *addr);
#ifdef MODULE_REMOTE
static void resolv_free_cb(void *data);
static void resolv_cb(struct sockaddr *addr, void *data);
#endif
static void close_and_free_remote(EV_P_ remote_ctx_t *ctx);
static remote_ctx_t *new_remote(int fd, server_ctx_t *server_ctx);

#ifdef __ANDROID__
extern uint64_t tx;
extern uint64_t rx;
extern int vpn;
extern void stat_update_cb();
#endif

extern int verbose;
extern int reuse_port;
#ifdef MODULE_REMOTE
extern uint64_t tx;
extern uint64_t rx;

extern int is_bind_local_addr;
extern struct sockaddr_storage local_addr_v4;
extern struct sockaddr_storage local_addr_v6;
#endif

static int packet_size                               = DEFAULT_PACKET_SIZE;
static int buf_size                                  = DEFAULT_PACKET_SIZE * 2;
static int server_num                                = 0;
static server_ctx_t *server_ctx_list[MAX_REMOTE_NUM] = { NULL };

const char *s_port = NULL;

#ifndef __MINGW32__
static int
setnonblocking(int fd)
{
    int flags;
    if (-1 == (flags = fcntl(fd, F_GETFL, 0))) {
        flags = 0;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

#endif

#if defined(MODULE_REMOTE) && defined(SO_BROADCAST)
static int
set_broadcast(int socket_fd)
{
    int opt = 1;
    return setsockopt(socket_fd, SOL_SOCKET, SO_BROADCAST, &opt, sizeof(opt));
}

#endif

#ifdef SO_NOSIGPIPE
static int
set_nosigpipe(int socket_fd)
{
    int opt = 1;
    return setsockopt(socket_fd, SOL_SOCKET, SO_NOSIGPIPE, &opt, sizeof(opt));
}

#endif

#ifdef MODULE_REDIR

#ifndef IP_TRANSPARENT
#define IP_TRANSPARENT       19
#endif

#ifndef IPV6_TRANSPARENT
#define IPV6_TRANSPARENT     75
#endif

#ifndef IP_RECVORIGDSTADDR
#ifdef  IP_ORIGDSTADDR
#define IP_RECVORIGDSTADDR   IP_ORIGDSTADDR
#else
#define IP_RECVORIGDSTADDR   20
#endif
#endif

#ifndef IPV6_RECVORIGDSTADDR
#ifdef  IPV6_ORIGDSTADDR
#define IPV6_RECVORIGDSTADDR   IPV6_ORIGDSTADDR
#else
#define IPV6_RECVORIGDSTADDR   74
#endif
#endif

static int
get_dstaddr(struct msghdr *msg, struct sockaddr_storage *dstaddr)
{
    struct cmsghdr *cmsg;

    for (cmsg = CMSG_FIRSTHDR(msg); cmsg; cmsg = CMSG_NXTHDR(msg, cmsg)) {
        if (cmsg->cmsg_level == SOL_IP && cmsg->cmsg_type == IP_RECVORIGDSTADDR) {
            memcpy(dstaddr, CMSG_DATA(cmsg), sizeof(struct sockaddr_in));
            dstaddr->ss_family = AF_INET;
            return 0;
        } else if (cmsg->cmsg_level == SOL_IPV6 && cmsg->cmsg_type == IPV6_RECVORIGDSTADDR) {
            memcpy(dstaddr, CMSG_DATA(cmsg), sizeof(struct sockaddr_in6));
            dstaddr->ss_family = AF_INET6;
            return 0;
        }
    }

    return 1;
}

#endif

#define HASH_KEY_LEN sizeof(struct sockaddr_storage) + sizeof(int)
static char *
hash_key(const int af, const struct sockaddr_storage *addr)
{
    size_t addr_len = sizeof(struct sockaddr_storage);
    static char key[HASH_KEY_LEN];

    memset(key, 0, HASH_KEY_LEN);
    memcpy(key, &af, sizeof(int));
    memcpy(key + sizeof(int), (const uint8_t *)addr, addr_len);

    return key;
}

#if defined(MODULE_REDIR) || defined(MODULE_REMOTE)

static int
construct_udprelay_header(const struct sockaddr_storage *in_addr,
                          char *addr_header)
{
    int addr_header_len = 0;

    if (in_addr->ss_family == AF_INET) {
        struct sockaddr_in *addr = (struct sockaddr_in *)in_addr;
        size_t addr_len          = sizeof(struct in_addr);

        addr_header[addr_header_len++] = 1;
        memcpy(addr_header + addr_header_len, &addr->sin_addr, addr_len);
        addr_header_len += addr_len;
        memcpy(addr_header + addr_header_len, &addr->sin_port, 2);
        addr_header_len += 2;
    } else if (in_addr->ss_family == AF_INET6) {
        struct sockaddr_in6 *addr = (struct sockaddr_in6 *)in_addr;
        size_t addr_len           = sizeof(struct in6_addr);

        addr_header[addr_header_len++] = 4;
        memcpy(addr_header + addr_header_len, &addr->sin6_addr, addr_len);
        addr_header_len += addr_len;
        memcpy(addr_header + addr_header_len, &addr->sin6_port, 2);
        addr_header_len += 2;
    } else {
        return 0;
    }

    return addr_header_len;
}

#endif

static int
parse_udprelay_header(const char *buf, const size_t buf_len,
                      char *host, char *port, struct sockaddr_storage *storage)
{
    const uint8_t atyp = *(uint8_t *)buf;
    int offset         = 1;

    // get remote addr and port
    if ((atyp & ADDRTYPE_MASK) == 1) {
        // IP V4
        size_t in_addr_len = sizeof(struct in_addr);
        if (buf_len >= in_addr_len + 3) {
            if (storage != NULL) {
                struct sockaddr_in *addr = (struct sockaddr_in *)storage;
                addr->sin_family = AF_INET;
                memcpy(&addr->sin_addr, buf + offset, sizeof(struct in_addr));
                memcpy(&addr->sin_port, buf + offset + in_addr_len, sizeof(uint16_t));
            }
            if (host != NULL) {
                inet_ntop(AF_INET, (const void *)(buf + offset),
                          host, INET_ADDRSTRLEN);
            }
            offset += in_addr_len;
        }
    } else if ((atyp & ADDRTYPE_MASK) == 3) {
        // Domain name
        uint8_t name_len = *(uint8_t *)(buf + offset);
        if (name_len + 4 <= buf_len) {
            if (storage != NULL) {
                char tmp[MAX_HOSTNAME_LEN] = { 0 };
                struct cork_ip ip;
                memcpy(tmp, buf + offset + 1, name_len);
                if (cork_ip_init(&ip, tmp) != -1) {
                    if (ip.version == 4) {
                        struct sockaddr_in *addr = (struct sockaddr_in *)storage;
                        inet_pton(AF_INET, tmp, &(addr->sin_addr));
                        memcpy(&addr->sin_port, buf + offset + 1 + name_len, sizeof(uint16_t));
                        addr->sin_family = AF_INET;
                    } else if (ip.version == 6) {
                        struct sockaddr_in6 *addr = (struct sockaddr_in6 *)storage;
                        inet_pton(AF_INET, tmp, &(addr->sin6_addr));
                        memcpy(&addr->sin6_port, buf + offset + 1 + name_len, sizeof(uint16_t));
                        addr->sin6_family = AF_INET6;
                    }
                }
            }
            if (host != NULL) {
                memcpy(host, buf + offset + 1, name_len);
            }
            offset += 1 + name_len;
        }
    } else if ((atyp & ADDRTYPE_MASK) == 4) {
        // IP V6
        size_t in6_addr_len = sizeof(struct in6_addr);
        if (buf_len >= in6_addr_len + 3) {
            if (storage != NULL) {
                struct sockaddr_in6 *addr = (struct sockaddr_in6 *)storage;
                addr->sin6_family = AF_INET6;
                memcpy(&addr->sin6_addr, buf + offset, sizeof(struct in6_addr));
                memcpy(&addr->sin6_port, buf + offset + in6_addr_len, sizeof(uint16_t));
            }
            if (host != NULL) {
                inet_ntop(AF_INET6, (const void *)(buf + offset),
                          host, INET6_ADDRSTRLEN);
            }
            offset += in6_addr_len;
        }
    }

    if (offset == 1) {
        LOGE("[udp] invalid header with addr type %d", atyp);
        return 0;
    }

    if (port != NULL) {
        sprintf(port, "%d", load16_be(buf + offset));
    }
    offset += 2;

    return offset;
}

static char *
get_addr_str(const struct sockaddr *sa, bool has_port)
{
    static char s[SS_ADDRSTRLEN];
    memset(s, 0, SS_ADDRSTRLEN);
    char addr[INET6_ADDRSTRLEN] = { 0 };
    char port[PORTSTRLEN]       = { 0 };
    uint16_t p;
    struct sockaddr_in sa_in;
    struct sockaddr_in6 sa_in6;

    switch (sa->sa_family) {
    case AF_INET:
        memcpy(&sa_in, sa, sizeof(struct sockaddr_in));
        inet_ntop(AF_INET, &sa_in.sin_addr, addr, INET_ADDRSTRLEN);
        p = ntohs(sa_in.sin_port);
        sprintf(port, "%d", p);
        break;

    case AF_INET6:
        memcpy(&sa_in6, sa, sizeof(struct sockaddr_in6));
        inet_ntop(AF_INET6, &sa_in6.sin6_addr, addr, INET6_ADDRSTRLEN);
        p = ntohs(sa_in6.sin6_port);
        sprintf(port, "%d", p);
        break;

    default:
        strncpy(s, "Unknown AF", SS_ADDRSTRLEN);
    }

    int addr_len = strlen(addr);
    int port_len = strlen(port);
    memcpy(s, addr, addr_len);

    if (has_port) {
        memcpy(s + addr_len + 1, port, port_len);
        s[addr_len] = ':';
    }

    return s;
}

int
create_remote_socket(int ipv6)
{
    int remote_sock;

    if (ipv6) {
        // Try to bind IPv6 first
        struct sockaddr_in6 addr;
        memset(&addr, 0, sizeof(struct sockaddr_in6));
        addr.sin6_family = AF_INET6;
        addr.sin6_addr   = in6addr_any;
        addr.sin6_port   = 0;
        remote_sock      = socket(AF_INET6, SOCK_DGRAM, 0);
        if (remote_sock == -1) {
            ERROR("[udp] cannot create socket");
            return -1;
        }
#ifdef MODULE_REMOTE
        if (is_bind_local_addr) {
            if (local_addr_v6.ss_family == AF_INET6) {
                if (bind_to_addr(&local_addr_v6, remote_sock) == -1) {
                    ERROR("bind_to_addr");
                    FATAL("[udp] cannot bind socket");
                    return -1;
                }
            }
        } else {
#endif
        if (bind(remote_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            FATAL("[udp] cannot bind socket");
            return -1;
        }
#ifdef MODULE_REMOTE
    }
#endif
    } else {
        // Or else bind to IPv4
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(struct sockaddr_in));
        addr.sin_family      = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port        = 0;
        remote_sock          = socket(AF_INET, SOCK_DGRAM, 0);
        if (remote_sock == -1) {
            ERROR("[udp] cannot create socket");
            return -1;
        }
#ifdef MODULE_REMOTE
        if (is_bind_local_addr) {
            if (local_addr_v4.ss_family == AF_INET) {
                if (bind_to_addr(&local_addr_v4, remote_sock) == -1) {
                    ERROR("bind_to_addr");
                    FATAL("[udp] cannot bind socket");
                    return -1;
                }
            }
        } else {
#endif
        if (bind(remote_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
            FATAL("[udp] cannot bind remote");
            return -1;
        }
#ifdef MODULE_REMOTE
    }
#endif
    }

#if defined(__linux__)
    // Disable fragmentation
    int val = IP_PMTUDISC_DO;
    setsockopt(remote_sock, IPPROTO_IP, IP_MTU_DISCOVER, &val, sizeof(val));
#endif

    return remote_sock;
}

int
create_server_socket(const char *host, const char *port)
{
    struct addrinfo hints;
    struct addrinfo *result, *rp, *ipv4v6bindall;
    int s, server_sock = -1;

    memset(&hints, 0, sizeof(struct addrinfo));
    hints.ai_family   = AF_UNSPEC;               /* Return IPv4 and IPv6 choices */
    hints.ai_socktype = SOCK_DGRAM;              /* We want a UDP socket */
    hints.ai_flags    = AI_PASSIVE | AI_ADDRCONFIG; /* For wildcard IP address */
    hints.ai_protocol = IPPROTO_UDP;

    s = getaddrinfo(host, port, &hints, &result);
    if (s != 0) {
        LOGE("[udp] getaddrinfo: %s", gai_strerror(s));
        return -1;
    }

    if (result == NULL) {
        LOGE("[udp] cannot bind");
        return -1;
    }

    rp = result;

    /*
     * On Linux, with net.ipv6.bindv6only = 0 (the default), getaddrinfo(NULL) with
     * AI_PASSIVE returns 0.0.0.0 and :: (in this order). AI_PASSIVE was meant to
     * return a list of addresses to listen on, but it is impossible to listen on
     * 0.0.0.0 and :: at the same time, if :: implies dualstack mode.
     */
    if (!host) {
        ipv4v6bindall = result;

        /* Loop over all address infos found until a IPV6 address is found. */
        while (ipv4v6bindall) {
            if (ipv4v6bindall->ai_family == AF_INET6) {
                rp = ipv4v6bindall; /* Take first IPV6 address available */
                break;
            }
            ipv4v6bindall = ipv4v6bindall->ai_next; /* Get next address info, if any */
        }
    }

    for (/*rp = result*/; rp != NULL; rp = rp->ai_next) {
        server_sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (server_sock == -1) {
            continue;
        }

        if (rp->ai_family == AF_INET6) {
            int ipv6only = host ? 1 : 0;
            setsockopt(server_sock, IPPROTO_IPV6, IPV6_V6ONLY, &ipv6only, sizeof(ipv6only));
        }

        int opt = 1;
        setsockopt(server_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#ifdef SO_NOSIGPIPE
        set_nosigpipe(server_sock);
#endif
        if (reuse_port) {
            int err = set_reuseport(server_sock);
            if (err == 0) {
                LOGI("udp port reuse enabled");
            }
        }
#ifdef IP_TOS
        // Set QoS flag
        int tos   = 46 << 2;
        int rc = setsockopt(server_sock, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
        if (rc < 0 && errno != ENOPROTOOPT) {
            LOGE("setting ipv4 dscp failed: %d", errno);
        }
#ifdef IPV6_TCLASS
        rc = setsockopt(server_sock, IPPROTO_IPV6, IPV6_TCLASS, &tos, sizeof(tos));
        if (rc < 0 && errno != ENOPROTOOPT) {
            LOGE("setting ipv6 dscp failed: %d", errno);
        }
#endif
#endif

#ifdef MODULE_REDIR
        int sol    = rp->ai_family == AF_INET ? SOL_IP : SOL_IPV6;
        int flag_t = rp->ai_family == AF_INET ? IP_TRANSPARENT : IPV6_TRANSPARENT;
        int flag_r = rp->ai_family == AF_INET ? IP_RECVORIGDSTADDR : IPV6_RECVORIGDSTADDR;

        if (setsockopt(server_sock, sol, flag_t, &opt, sizeof(opt))) {
            ERROR("[udp] setsockopt IP_TRANSPARENT");
            exit(EXIT_FAILURE);
        }

        if (setsockopt(server_sock, sol, flag_r, &opt, sizeof(opt))) {
            FATAL("[udp] setsockopt IP_RECVORIGDSTADDR");
        }
#endif

        s = bind(server_sock, rp->ai_addr, rp->ai_addrlen);
        if (s == 0) {
            /* We managed to bind successfully! */
            break;
        } else {
            ERROR("[udp] bind");
        }

        close(server_sock);
        server_sock = -1;
    }

    freeaddrinfo(result);

#if defined(__linux__)
    // Disable fragmentation
    int val = IP_PMTUDISC_DO;
    setsockopt(server_sock, IPPROTO_IP, IP_MTU_DISCOVER, &val, sizeof(val));
#endif

    return server_sock;
}

remote_ctx_t *
new_remote(int fd, server_ctx_t *server_ctx)
{
    remote_ctx_t *ctx = ss_malloc(sizeof(remote_ctx_t));
    memset(ctx, 0, sizeof(remote_ctx_t));

    ctx->fd         = fd;
    ctx->server_ctx = server_ctx;
    ctx->af         = AF_UNSPEC;

    ev_io_init(&ctx->io, remote_recv_cb, fd, EV_READ);
    ev_timer_init(&ctx->watcher, remote_timeout_cb, server_ctx->timeout,
                  server_ctx->timeout);

    return ctx;
}

server_ctx_t *
new_server_ctx(int fd)
{
    server_ctx_t *ctx = ss_malloc(sizeof(server_ctx_t));
    memset(ctx, 0, sizeof(server_ctx_t));

    ctx->fd = fd;

    ev_io_init(&ctx->io, server_recv_cb, fd, EV_READ);

    return ctx;
}

#ifdef MODULE_REMOTE
struct query_ctx *
new_query_ctx(char *buf, size_t len)
{
    struct query_ctx *ctx = ss_malloc(sizeof(struct query_ctx));
    memset(ctx, 0, sizeof(struct query_ctx));
    ctx->buf = ss_malloc(sizeof(buffer_t));
    balloc(ctx->buf, len);
    memcpy(ctx->buf->data, buf, len);
    ctx->buf->len = len;
    return ctx;
}

void
close_and_free_query(EV_P_ struct query_ctx *ctx)
{
    if (ctx != NULL) {
        if (ctx->buf != NULL) {
            bfree(ctx->buf);
            ss_free(ctx->buf);
        }
        ss_free(ctx);
    }
}

#endif

void
close_and_free_remote(EV_P_ remote_ctx_t *ctx)
{
    if (ctx != NULL) {
#ifdef MODULE_TUNNEL
        if (ctx->server_ctx != NULL && ctx->server_ctx->last_remote == ctx) {
            ctx->server_ctx->last_remote = NULL;
        }
#endif
        ev_timer_stop(EV_A_ & ctx->watcher);
        ev_io_stop(EV_A_ & ctx->io);
        close(ctx->fd);
        ss_free(ctx);
    }
}

static void
remote_timeout_cb(EV_P_ ev_timer *watcher, int revents)
{
    remote_ctx_t *remote_ctx
        = cork_container_of(watcher, remote_ctx_t, watcher);

    if (verbose) {
        LOGI("[udp] connection timeout");
    }

    char *key = hash_key(remote_ctx->af, &remote_ctx->src_addr);
    cache_remove(remote_ctx->server_ctx->conn_cache, key, HASH_KEY_LEN);
}

#ifdef MODULE_REMOTE
static void
resolv_free_cb(void *data)
{
    struct query_ctx *ctx = (struct query_ctx *)data;
    if (ctx->buf != NULL) {
        bfree(ctx->buf);
        ss_free(ctx->buf);
    }
    ss_free(ctx);
}

static void
resolv_cb(struct sockaddr *addr, void *data)
{
    struct query_ctx *query_ctx = (struct query_ctx *)data;
    struct ev_loop *loop        = query_ctx->server_ctx->loop;

    if (addr == NULL) {
        LOGE("[udp] unable to resolve");
    } else {
        remote_ctx_t *remote_ctx = query_ctx->remote_ctx;
        int cache_hit            = 0;

        // Lookup in the conn cache
        if (remote_ctx == NULL) {
            char *key = hash_key(AF_UNSPEC, &query_ctx->src_addr);
            cache_lookup(query_ctx->server_ctx->conn_cache, key, HASH_KEY_LEN, (void *)&remote_ctx);
        }

        if (remote_ctx == NULL) {
            int remotefd = create_remote_socket(addr->sa_family == AF_INET6);
            if (remotefd != -1) {
                setnonblocking(remotefd);
#ifdef SO_BROADCAST
                set_broadcast(remotefd);
#endif
#ifdef SO_NOSIGPIPE
                set_nosigpipe(remotefd);
#endif
#ifdef IP_TOS
                // Set QoS flag
                int tos   = 46 << 2;
                int rc = setsockopt(remotefd, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
                if (rc < 0 && errno != ENOPROTOOPT) {
                    LOGE("setting ipv4 dscp failed: %d", errno);
                }
#ifdef IPV6_TCLASS
                rc = setsockopt(remotefd, IPPROTO_IPV6, IPV6_TCLASS, &tos, sizeof(tos));
                if (rc < 0 && errno != ENOPROTOOPT) {
                    LOGE("setting ipv6 dscp failed: %d", errno);
                }
#endif
#endif
#ifdef SET_INTERFACE
                if (query_ctx->server_ctx->iface) {
                    if (setinterface(remotefd, query_ctx->server_ctx->iface) == -1)
                        ERROR("setinterface");
                }
#endif
                remote_ctx             = new_remote(remotefd, query_ctx->server_ctx);
                remote_ctx->src_addr   = query_ctx->src_addr;
                remote_ctx->server_ctx = query_ctx->server_ctx;
            } else {
                ERROR("[udp] bind() error");
            }
        } else {
            cache_hit = 1;
        }

        if (remote_ctx != NULL) {
            if (addr->sa_family == AF_INET)
                memcpy(&remote_ctx->dst_addr, addr, sizeof(struct sockaddr_in));
            else
                memcpy(&remote_ctx->dst_addr, addr, sizeof(struct sockaddr_in6));

            size_t addr_len = get_sockaddr_len(addr);
            int s           = sendto(remote_ctx->fd, query_ctx->buf->data, query_ctx->buf->len,
                                     0, addr, addr_len);

            if (s == -1) {
                ERROR("[udp] sendto_remote");
                if (!cache_hit) {
                    close_and_free_remote(EV_A_ remote_ctx);
                }
            } else {
                if (!cache_hit) {
                    // Add to conn cache
                    char *key = hash_key(AF_UNSPEC, &remote_ctx->src_addr);
                    cache_insert(query_ctx->server_ctx->conn_cache, key, HASH_KEY_LEN, (void *)remote_ctx);
                    ev_io_start(EV_A_ & remote_ctx->io);
                    ev_timer_start(EV_A_ & remote_ctx->watcher);
                }
            }
        }
    }
}

#endif

void convert_ipv4_mapped_ipv6(struct sockaddr_storage* addr) {
    if (addr->ss_family == AF_INET) {
        struct sockaddr_in* ipv4_addr = (struct sockaddr_in*)addr;

        struct sockaddr_storage mapped_addr;
        memset(&mapped_addr, 0, sizeof(mapped_addr));

        struct sockaddr_in6* mapped_ipv6_addr = (struct sockaddr_in6*)&mapped_addr;
        mapped_ipv6_addr->sin6_family = AF_INET6;
        mapped_ipv6_addr->sin6_port = ipv4_addr->sin_port;
        uint8_t* ipv6_raw_addr = mapped_ipv6_addr->sin6_addr.s6_addr;
        ipv6_raw_addr[10] = 0xff;
        ipv6_raw_addr[11] = 0xff;
        in_addr_t ipv4_raw_addr = ntohl(ipv4_addr->sin_addr.s_addr);
        ipv6_raw_addr[12] = (ipv4_raw_addr >> 24) & 0xff;
        ipv6_raw_addr[13] = (ipv4_raw_addr >> 16) & 0xff;
        ipv6_raw_addr[14] = (ipv4_raw_addr >> 8) & 0xff;
        ipv6_raw_addr[15] = ipv4_raw_addr & 0xff;

        memcpy(addr, &mapped_addr, sizeof(mapped_addr));
    }
}

#ifdef MODULE_LOCAL
static int
decode_remote_response(server_ctx_t *server_ctx, buffer_t *buf,
                       const struct sockaddr *src_addr, struct sockaddr_storage *dst_addr)
{
    if (server_ctx->crypto->decrypt_all(buf, server_ctx->crypto->cipher, buf_size)) {
        LOGE("failed to handshake with %s: %s",
             get_addr_str(src_addr, false), "suspicious UDP packet");
        return 0;
    }

    int len = parse_udprelay_header(buf->data, buf->len, NULL, NULL, dst_addr);
#ifdef MODULE_REDIR
    if (dst_addr->ss_family != AF_INET && dst_addr->ss_family != AF_INET6) {
        LOGI("[udp] ss-redir does not support domain name");
        return 0;
    }
#endif
    if (len == 0) {
        LOGE("[udp] error in parse header");
    }
    return len;
}
#endif

#ifdef MODULE_TUNNEL
/* ss-tunnel handles UDP packets synchronously on one event loop. */
static void
reserve_tunnel_buffer(buffer_t *buf, size_t capacity)
{
    if (buf->capacity < capacity) {
        brealloc(buf, capacity, capacity);
    }
}

static void
release_tunnel_buffer(buffer_t *buf)
{
    bfree(buf);
    buf->data = NULL;
}
#endif

#ifdef TUNNEL_UDP_BATCH_SIZE
struct tunnel_datagrams {
    struct mmsghdr messages[TUNNEL_UDP_BATCH_SIZE];
    struct iovec iov[TUNNEL_UDP_BATCH_SIZE];
    struct sockaddr_storage sources[TUNNEL_UDP_BATCH_SIZE];
};

static int recvmmsg_supported = 1;

/* Return -1 only when the caller should use recvfrom instead. */
static int
receive_tunnel_messages(int fd, struct mmsghdr *messages)
{
    int count = recvmmsg(fd, messages, TUNNEL_UDP_BATCH_SIZE, MSG_DONTWAIT, NULL);
    if (count >= 0) {
        return count;
    }
    if (errno == ENOSYS) {
        recvmmsg_supported = 0;
        return -1;
    }
    if (errno != EAGAIN && errno != EINTR) {
        ERROR("[udp] recvmmsg");
    }
    return 0;
}

static int
receive_tunnel_datagrams(int fd, buffer_t *buffers, struct tunnel_datagrams *batch, size_t headroom)
{
    if (!recvmmsg_supported) {
        return -1;
    }

    for (int i = 0; i < TUNNEL_UDP_BATCH_SIZE; i++) {
        buffer_t *buf = &buffers[i];
        reserve_tunnel_buffer(buf, (size_t)buf_size + headroom);
        memset(&batch->sources[i], 0, sizeof(batch->sources[i]));
        batch->iov[i] = (struct iovec){ .iov_base = buf->data + headroom, .iov_len = buf_size };
        batch->messages[i] = (struct mmsghdr){ .msg_hdr = {
            .msg_name = &batch->sources[i], .msg_namelen = sizeof(batch->sources[i]),
            .msg_iov = &batch->iov[i], .msg_iovlen = 1
        } };
    }

    return receive_tunnel_messages(fd, batch->messages);
}

#if SS_TUNNEL_UDP_STAGE >= 11
/* Connected sockets only receive from their configured peer. */
static struct {
    struct mmsghdr messages[TUNNEL_UDP_BATCH_SIZE];
    struct iovec iov[TUNNEL_UDP_BATCH_SIZE];
} connected_replies;

static int
receive_connected_replies(int fd)
{
    if (!recvmmsg_supported) {
        return -1;
    }

    if (connected_replies.messages[0].msg_hdr.msg_iov == NULL ||
        connected_replies.iov[0].iov_len != (size_t)buf_size) {
        for (int i = 0; i < TUNNEL_UDP_BATCH_SIZE; i++) {
            buffer_t *buf = &tunnel_reply_buffers[i];
            reserve_tunnel_buffer(buf, buf_size);
            connected_replies.iov[i] = (struct iovec){ .iov_base = buf->data, .iov_len = buf_size };
            connected_replies.messages[i] = (struct mmsghdr){ .msg_hdr = {
                .msg_iov = &connected_replies.iov[i], .msg_iovlen = 1
            } };
        }
    }
    return receive_tunnel_messages(fd, connected_replies.messages);
}
#endif

static int
send_tunnel_datagrams(int fd, struct mmsghdr *messages, int count)
{
    static int sendmmsg_supported = 1;
#ifdef SS_TUNNEL_UDP_SINGLE_SENDTO
    const int minimum_batch_size = 2;
#else
    const int minimum_batch_size = 1;
#endif
    int sent = 0;
    int handled = 0;
    if (count >= minimum_batch_size && sendmmsg_supported) {
        sent = sendmmsg(fd, messages, count, MSG_DONTWAIT);
        if (sent > 0) {
            handled = 1;
        } else if (sent < 0 && errno == EAGAIN) {
            /* UDP replies are dropped on backpressure. */
            return 1;
        } else if (sent < 0 && errno == ENOSYS) {
            sendmmsg_supported = 0;
        }
    }
    /* Continue from the first unsent datagram after a partial send. */
    for (int i = max(sent, 0); i < count; i++) {
        struct msghdr *msg = &messages[i].msg_hdr;
        ssize_t n = sendto(fd, msg->msg_iov->iov_base, msg->msg_iov->iov_len,
                           MSG_DONTWAIT, msg->msg_name, msg->msg_namelen);
        if (n >= 0 || errno == EAGAIN) {
            handled = 1;
        } else {
            ERROR("[udp] sendto");
        }
    }
    return handled;
}

static int
receive_tunnel_replies(EV_P_ remote_ctx_t *remote_ctx)
{
    struct tunnel_datagrams batch;
    struct mmsghdr *messages = batch.messages;
    server_ctx_t *server_ctx = remote_ctx->server_ctx;
    const struct sockaddr *peer = NULL;
    int count;
#if SS_TUNNEL_UDP_STAGE >= 11
    if (remote_ctx->connected) {
        messages = connected_replies.messages;
        peer = server_ctx->remote_addr;
        count = receive_connected_replies(remote_ctx->fd);
    } else
#endif
    {
        count = receive_tunnel_datagrams(remote_ctx->fd, tunnel_reply_buffers, &batch, 0);
    }
    if (count < 0) {
        return 0;
    }

    struct sockaddr *client_addr = (struct sockaddr *)&remote_ctx->src_addr;
    socklen_t client_addr_len = get_sockaddr_len(client_addr);
    struct iovec send_iov[TUNNEL_UDP_BATCH_SIZE];
    struct mmsghdr replies[TUNNEL_UDP_BATCH_SIZE];
    int reply_count = 0;
    for (int i = 0; i < count; i++) {
        buffer_t *buf = &tunnel_reply_buffers[i];
        if (messages[i].msg_hdr.msg_flags & MSG_TRUNC) {
            continue;
        }
        if (verbose) {
            LOGI("[udp] remote receive a packet");
        }
        buf->len = messages[i].msg_len;
        buf->idx = 0;
        if (verbose && buf->len > (size_t)packet_size) {
            LOGI("[udp] remote_recv_recvmmsg fragmentation, MTU at least be: " SSIZE_FMT,
                 (ssize_t)(buf->len + PACKET_HEADER_SIZE));
        }
        const struct sockaddr *src = peer != NULL ? peer : (struct sockaddr *)&batch.sources[i];
        int len = decode_remote_response(server_ctx, buf, src, NULL);
#if SS_TUNNEL_UDP_STAGE >= 11
        /* Decryption can swap storage, even when the decoded header is invalid.
         * Both receive paths use these buffers. */
        connected_replies.iov[i].iov_base = buf->data;
#endif
        if (len == 0) {
            continue;
        }

        buf->len -= len;
        char *payload = buf->data + len;
#if SS_TUNNEL_UDP_STAGE < 8
        memmove(buf->data, payload, buf->len);
        payload = buf->data;
#endif
        if (verbose && buf->len > (size_t)packet_size) {
            LOGI("[udp] remote_recv_sendmmsg fragmentation, MTU at least be: " SSIZE_FMT,
                 (ssize_t)(buf->len + PACKET_HEADER_SIZE));
        }
        send_iov[reply_count] = (struct iovec){ .iov_base = payload, .iov_len = buf->len };
        replies[reply_count] = (struct mmsghdr){ .msg_hdr = {
            .msg_name = client_addr, .msg_namelen = client_addr_len,
            .msg_iov = &send_iov[reply_count], .msg_iovlen = 1
        } };
        reply_count++;
    }

    if (send_tunnel_datagrams(server_ctx->fd, replies, reply_count)) {
        ev_timer_again(EV_A_ &remote_ctx->watcher);
    }
    return 1;
}
#endif

static void
remote_recv_cb(EV_P_ ev_io *w, int revents)
{
    ssize_t r;
    remote_ctx_t *remote_ctx = (remote_ctx_t *)w;
    server_ctx_t *server_ctx = remote_ctx->server_ctx;

    // server has been closed
    if (server_ctx == NULL) {
        LOGE("[udp] invalid server");
        close_and_free_remote(EV_A_ remote_ctx);
        return;
    }

#ifdef TUNNEL_UDP_BATCH_SIZE
    if (receive_tunnel_replies(EV_A_ remote_ctx)) {
        return;
    }
#endif

    if (verbose) {
        LOGI("[udp] remote receive a packet");
    }

    struct sockaddr_storage src_addr;
    socklen_t src_addr_len = sizeof(struct sockaddr_storage);
    struct sockaddr *source = (struct sockaddr *)&src_addr;
#if defined(MODULE_TUNNEL) && defined(__linux__) && SS_TUNNEL_UDP_STAGE >= 11
    if (remote_ctx->connected) {
        source = NULL;
    }
#endif
    if (source != NULL) {
        memset(&src_addr, 0, src_addr_len);
    }

#ifdef MODULE_TUNNEL
    buffer_t *buf = &tunnel_single_reply_buffer;
    reserve_tunnel_buffer(buf, buf_size);
    buf->idx = 0;
#else
    buffer_t *buf = ss_malloc(sizeof(buffer_t));
    balloc(buf, buf_size);
#endif

    // recv
    r = recvfrom(remote_ctx->fd, buf->data, buf_size, 0, source, source != NULL ? &src_addr_len : NULL);

    if (r == -1) {
        // error on recv
        // simply drop that packet
        ERROR("[udp] remote_recv_recvfrom");
        goto CLEAN_UP;
    } else if (r > packet_size) {
        if (verbose) {
            LOGI("[udp] remote_recv_recvfrom fragmentation, MTU at least be: " SSIZE_FMT, r + PACKET_HEADER_SIZE);
        }
    }

    buf->len = r;
    size_t payload_offset = 0;

#ifdef MODULE_LOCAL
    const struct sockaddr *peer = source != NULL ? source : server_ctx->remote_addr;
#ifdef MODULE_REDIR
    struct sockaddr_storage dst_addr;
    memset(&dst_addr, 0, sizeof(struct sockaddr_storage));
    int len = decode_remote_response(server_ctx, buf, peer, &dst_addr);
#else
    int len = decode_remote_response(server_ctx, buf, peer, NULL);
#endif

    if (len == 0) {
        goto CLEAN_UP;
    }

#if defined(MODULE_TUNNEL) || defined(MODULE_REDIR)
    // Construct packet
    buf->len -= len;
#if defined(MODULE_TUNNEL) && SS_TUNNEL_UDP_STAGE >= 8
    payload_offset = len;
#else
    memmove(buf->data, buf->data + len, buf->len);
#endif
#else
#ifdef __ANDROID__
    rx += buf->len;
    stat_update_cb();
#endif
    // Construct packet
    brealloc(buf, buf->len + 3, buf_size);
    memmove(buf->data + 3, buf->data, buf->len);
    memset(buf->data, 0, 3);
    buf->len += 3;
#endif

#endif

#ifdef MODULE_REMOTE

    rx += buf->len;

    // Reconstruct UDP response header
    char addr_header[MAX_ADDR_HEADER_SIZE];
    int addr_header_len = construct_udprelay_header(&src_addr, addr_header);

    // Construct packet
    brealloc(buf, buf->len + addr_header_len, buf_size);
    memmove(buf->data + addr_header_len, buf->data, buf->len);
    memcpy(buf->data, addr_header, addr_header_len);
    buf->len += addr_header_len;

    int err = server_ctx->crypto->encrypt_all(buf, server_ctx->crypto->cipher, buf_size);
    if (err) {
        // drop the packet silently
        goto CLEAN_UP;
    }

#endif

    if (buf->len > packet_size) {
        if (verbose) {
            LOGI("[udp] remote_recv_sendto fragmentation, MTU at least be: " SSIZE_FMT, buf->len + PACKET_HEADER_SIZE);
        }
    }


#ifdef MODULE_REDIR
    convert_ipv4_mapped_ipv6(&dst_addr);

    size_t remote_dst_addr_len = get_sockaddr_len((struct sockaddr *)&dst_addr);

    int src_fd = socket(AF_INET6, SOCK_DGRAM, 0);
    if (src_fd < 0) {
        ERROR("[udp] remote_recv_socket");
        goto CLEAN_UP;
    }
    int opt = 1;
    if (setsockopt(src_fd, SOL_IPV6, IPV6_TRANSPARENT, &opt, sizeof(opt))) {
        ERROR("[udp] remote_recv_setsockopt");
        close(src_fd);
        goto CLEAN_UP;
    }
    if (setsockopt(src_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
        ERROR("[udp] remote_recv_setsockopt");
        close(src_fd);
        goto CLEAN_UP;
    }
    if (reuse_port) {
        if (set_reuseport(src_fd) != 0) {
            ERROR("[udp] remote_recv port_reuse");
        }
    }
#ifdef IP_TOS
    // Set QoS flag
    int tos = 46 << 2;
    int rc = setsockopt(src_fd, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
    if (rc < 0 && errno != ENOPROTOOPT) {
        LOGE("setting ipv4 dscp failed: %d", errno);
    }
#ifdef IPV6_TCLASS
    rc = setsockopt(src_fd, IPPROTO_IPV6, IPV6_TCLASS, &tos, sizeof(tos));
    if (rc < 0 && errno != ENOPROTOOPT) {
        LOGE("setting ipv6 dscp failed: %d", errno);
    }
#endif
#endif
    if (bind(src_fd, (struct sockaddr *)&dst_addr, remote_dst_addr_len) != 0) {
        ERROR("[udp] remote_recv_bind");
        close(src_fd);
        goto CLEAN_UP;
    }

    struct sockaddr_storage mapped_src_addr;
    memcpy(&mapped_src_addr, &remote_ctx->src_addr, sizeof(remote_ctx->src_addr));
    convert_ipv4_mapped_ipv6(&mapped_src_addr);

    size_t remote_src_addr_len = get_sockaddr_len((struct sockaddr *)&mapped_src_addr);

    int s = sendto(src_fd, buf->data + payload_offset, buf->len, 0,
                   (struct sockaddr *)&mapped_src_addr, remote_src_addr_len);
    if (s == -1 && !(errno == EAGAIN || errno == EWOULDBLOCK)) {
        ERROR("[udp] remote_recv_sendto");
        close(src_fd);
        goto CLEAN_UP;
    }
    close(src_fd);

#else
    size_t remote_src_addr_len = get_sockaddr_len((struct sockaddr *)&remote_ctx->src_addr);

    int s = sendto(server_ctx->fd, buf->data + payload_offset, buf->len, 0,
                   (struct sockaddr *)&remote_ctx->src_addr, remote_src_addr_len);
    if (s == -1 && !(errno == EAGAIN || errno == EWOULDBLOCK)) {
        ERROR("[udp] remote_recv_sendto");
        goto CLEAN_UP;
    }

#endif

    // handle the UDP packet successfully,
    // triger the timer
    ev_timer_again(EV_A_ & remote_ctx->watcher);

CLEAN_UP:

#ifndef MODULE_TUNNEL
    bfree(buf);
    ss_free(buf);
#endif
    return;
}

#ifdef MODULE_LOCAL
static remote_ctx_t *
open_local_udp_remote(EV_P_ server_ctx_t *server_ctx,
                      const struct sockaddr_storage *src_addr, char *key)
{
    const struct sockaddr *remote_addr = server_ctx->remote_addr;
    // Bind to any port
    int remotefd = create_remote_socket(remote_addr->sa_family == AF_INET6);
    if (remotefd < 0) {
        ERROR("[udp] udprelay bind() error");
        return NULL;
    }
    setnonblocking(remotefd);

#ifdef SO_NOSIGPIPE
    set_nosigpipe(remotefd);
#endif
#ifdef IP_TOS
    // Set QoS flag
    int tos = 46 << 2;
    int rc = setsockopt(remotefd, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
    if (rc < 0 && errno != ENOPROTOOPT) {
        LOGE("setting ipv4 dscp failed: %d", errno);
    }
#ifdef IPV6_TCLASS
    rc = setsockopt(remotefd, IPPROTO_IPV6, IPV6_TCLASS, &tos, sizeof(tos));
    if (rc < 0 && errno != ENOPROTOOPT) {
        LOGE("setting ipv6 dscp failed: %d", errno);
    }
#endif
#endif
#ifdef SET_INTERFACE
    if (server_ctx->iface) {
        if (setinterface(remotefd, server_ctx->iface) == -1)
            ERROR("setinterface");
    }
#endif

#ifdef __ANDROID__
    if (vpn) {
        if (protect_socket(remotefd) == -1) {
            ERROR("protect_socket");
            close(remotefd);
            return NULL;
        }
    }
#endif

    // Init remote_ctx
    remote_ctx_t *remote_ctx = new_remote(remotefd, server_ctx);
    remote_ctx->src_addr = *src_addr;
    remote_ctx->af       = remote_addr->sa_family;
#if defined(MODULE_TUNNEL) && defined(__linux__) && SS_TUNNEL_UDP_STAGE >= 6
    /* A socket without a route yet keeps using explicit destinations. */
    remote_ctx->connected = connect(remotefd, remote_addr, server_ctx->remote_addr_len) == 0;
#endif

    // Add to conn cache
    if (cache_insert(server_ctx->conn_cache, key, HASH_KEY_LEN, remote_ctx) != 0) {
        close_and_free_remote(EV_A_ remote_ctx);
        return NULL;
    }

    // Start remote io
    ev_io_start(EV_A_ & remote_ctx->io);
    ev_timer_start(EV_A_ & remote_ctx->watcher);
    return remote_ctx;
}
#endif

#ifdef MODULE_TUNNEL
static const struct sockaddr *
tunnel_udp_peer(const remote_ctx_t *remote, socklen_t *len)
{
#if defined(__linux__) && SS_TUNNEL_UDP_STAGE >= 6
    if (remote->connected) {
        *len = 0;
        return NULL;
    }
#endif
    *len = remote->server_ctx->remote_addr_len;
    return remote->server_ctx->remote_addr;
}

static size_t
encode_tunnel_destination(const ss_addr_t *destination, char *header)
{
    if (destination->host == NULL || destination->port == NULL) {
        return 0;
    }

    struct in_addr ipv4;
    struct in6_addr ipv6;
    size_t len = 0;
    if (inet_pton(AF_INET, destination->host, &ipv4) == 1) {
        header[len++] = 1;
        memcpy(header + len, &ipv4, sizeof(ipv4));
        len += sizeof(ipv4);
    } else if (inet_pton(AF_INET6, destination->host, &ipv6) == 1) {
        header[len++] = 4;
        memcpy(header + len, &ipv6, sizeof(ipv6));
        len += sizeof(ipv6);
    } else {
        size_t host_len = strlen(destination->host);
        if (host_len == 0 || host_len > UINT8_MAX) {
            return 0;
        }
        header[len++] = 3;
        header[len++] = (char)host_len;
        memcpy(header + len, destination->host, host_len);
        len += host_len;
    }
    uint16_t port = htons((uint16_t)atoi(destination->port));
    memcpy(header + len, &port, sizeof(port));
    return len + sizeof(port);
}

static remote_ctx_t *
tunnel_remote_for_client(EV_P_ server_ctx_t *server_ctx, struct sockaddr_storage *source)
{
    remote_ctx_t *remote = server_ctx->last_remote;
    /* The last client is already at the newest end of the LRU cache. */
    if (remote != NULL && memcmp(&remote->src_addr, source, sizeof(*source)) == 0) {
        ev_timer_again(EV_A_ &remote->watcher);
        return remote;
    }

    char *key = hash_key(server_ctx->remote_addr->sa_family, source);
    cache_lookup(server_ctx->conn_cache, key, HASH_KEY_LEN, &remote);
    if (remote == NULL) {
        remote = open_local_udp_remote(EV_A_ server_ctx, source, key);
    } else {
        ev_timer_again(EV_A_ &remote->watcher);
    }
    server_ctx->last_remote = remote;
    return remote;
}

#if SS_TUNNEL_UDP_STAGE >= 10
static const uint8_t *
tunnel_packet_ivs(const crypto_t *crypto, size_t count)
{
    enum { pool_count = 21, iv_size = crypto_stream_chacha20_ietf_NONCEBYTES };
    if (count == 0 || count > pool_count ||
        crypto->encrypt_all_with_random != stream_encrypt_all_with_nonce ||
        crypto->udp_random_len != crypto_stream_chacha20_ietf_NONCEBYTES) {
        return NULL;
    }

    /* Refill with 21 whole IVs in one draw of at most 256 bytes. The single
     * event loop consumes the pool only after daemonization. Refill early
     * when a request needs more contiguous IVs than remain in the pool. */
    static uint8_t pool[pool_count * iv_size];
    static size_t next = pool_count;
    if (count > pool_count - next) {
        rand_bytes(pool, sizeof(pool));
        next = 0;
    }
    const uint8_t *ivs = pool + next * iv_size;
    next += count;
    return ivs;
}
#endif

static int
encrypt_tunnel_request(server_ctx_t *server_ctx, buffer_t *buf, const uint8_t *packet_random)
{
    if (verbose) {
        LOGI("[udp] server receive a packet");
    }
    size_t header_len = server_ctx->tunnel_header_len;
    memcpy(buf->data, server_ctx->tunnel_header, header_len);
    buf->len += header_len;
    size_t capacity = (size_t)buf_size + header_len;
    crypto_t *crypto = server_ctx->crypto;
    int err = packet_random == NULL
              ? crypto->encrypt_all(buf, crypto->cipher, capacity)
              : crypto->encrypt_all_with_random(buf, crypto->cipher, capacity, packet_random);
    if (err) {
        return err;
    }

    if (verbose && buf->len > (size_t)packet_size) {
        LOGI("[udp] server_recv_sendto fragmentation, MTU at least be: " SSIZE_FMT,
             (ssize_t)(buf->len + PACKET_HEADER_SIZE));
    }
    return CRYPTO_OK;
}

#if defined(TUNNEL_UDP_BATCH_SIZE) && SS_TUNNEL_UDP_STAGE >= 5
static int
receive_tunnel_requests(EV_P_ server_ctx_t *server_ctx)
{
    struct tunnel_datagrams batch;
    int count = receive_tunnel_datagrams(server_ctx->fd, tunnel_request_buffers, &batch,
                                          server_ctx->tunnel_header_len);
    if (count < 0) {
        return 0;
    }

    uint8_t random_bytes[TUNNEL_UDP_BATCH_SIZE * max(MAX_KEY_LENGTH, MAX_NONCE_LENGTH)];
    size_t random_len = server_ctx->crypto->udp_random_len;
    const uint8_t *packet_randomness = NULL;
#if defined(SS_TUNNEL_UDP_SHARED_IV_POOL)
    packet_randomness = tunnel_packet_ivs(server_ctx->crypto, count);
#elif SS_TUNNEL_UDP_STAGE >= 10
    if (count == 1) {
        packet_randomness = tunnel_packet_ivs(server_ctx->crypto, 1);
    }
#endif
    if (packet_randomness == NULL && count > 0 && random_len > 0) {
        /* Each received datagram gets a separate slice. */
        rand_bytes(random_bytes, count * random_len);
        packet_randomness = random_bytes;
    }

    struct iovec send_iov[TUNNEL_UDP_BATCH_SIZE];
    struct mmsghdr requests[TUNNEL_UDP_BATCH_SIZE];
    remote_ctx_t *pending_remote = NULL;
    int pending_count = 0;
    for (int i = 0; i < count; i++) {
        if (batch.messages[i].msg_hdr.msg_flags & MSG_TRUNC) {
            continue;
        }
        struct sockaddr_storage *source = &batch.sources[i];
        if (pending_remote != NULL && memcmp(&pending_remote->src_addr, source, sizeof(*source)) != 0) {
            /* Flush before a lookup for another client can evict this socket. */
            if (pending_count > 0) {
                send_tunnel_datagrams(pending_remote->fd, requests, pending_count);
            }
            pending_count = 0;
            pending_remote = NULL;
        }

        /* Stage 9 refreshes the idle timer once for this client's run. */
        if (SS_TUNNEL_UDP_STAGE != 9 || pending_remote == NULL) {
            pending_remote = tunnel_remote_for_client(EV_A_ server_ctx, source);
        }
        if (pending_remote == NULL) {
            continue;
        }

        buffer_t *buf = &tunnel_request_buffers[i];
        buf->len = batch.messages[i].msg_len;
        buf->idx = 0;
        const uint8_t *packet_random = packet_randomness == NULL ? NULL : packet_randomness + i * random_len;
        if (encrypt_tunnel_request(server_ctx, buf, packet_random) != CRYPTO_OK) {
            continue;
        }

        socklen_t peer_len;
        const struct sockaddr *peer = tunnel_udp_peer(pending_remote, &peer_len);
        send_iov[pending_count] = (struct iovec){ .iov_base = buf->data, .iov_len = buf->len };
        requests[pending_count] = (struct mmsghdr){ .msg_hdr = {
            .msg_name = (void *)peer, .msg_namelen = peer_len,
            .msg_iov = &send_iov[pending_count], .msg_iovlen = 1
        } };
        pending_count++;
    }
    if (pending_count > 0) {
        send_tunnel_datagrams(pending_remote->fd, requests, pending_count);
    }
    return 1;
}
#endif

static void
server_recv_cb(EV_P_ ev_io *w, int revents)
{
    server_ctx_t *server_ctx = (server_ctx_t *)w;
#if defined(TUNNEL_UDP_BATCH_SIZE) && SS_TUNNEL_UDP_STAGE >= 5
    if (receive_tunnel_requests(EV_A_ server_ctx)) {
        return;
    }
#endif
    struct sockaddr_storage source = { 0 };
    socklen_t source_len = sizeof(source);
    buffer_t *buf = &tunnel_request_buffer;
    size_t header_len = server_ctx->tunnel_header_len;
    reserve_tunnel_buffer(buf, (size_t)buf_size + header_len);
    ssize_t n = recvfrom(server_ctx->fd, buf->data + header_len, buf_size, 0,
                         (struct sockaddr *)&source, &source_len);
    if (n < 0) {
        ERROR("[udp] server_recv_recvfrom");
        return;
    }

    buf->len = n;
    buf->idx = 0;
    remote_ctx_t *remote = tunnel_remote_for_client(EV_A_ server_ctx, &source);
    if (remote == NULL) {
        return;
    }
    const uint8_t *packet_random = NULL;
#if SS_TUNNEL_UDP_STAGE >= 10
    packet_random = tunnel_packet_ivs(server_ctx->crypto, 1);
#endif
    if (encrypt_tunnel_request(server_ctx, buf, packet_random) != CRYPTO_OK) {
        return;
    }
    socklen_t peer_len;
    const struct sockaddr *peer = tunnel_udp_peer(remote, &peer_len);
    if (sendto(remote->fd, buf->data, buf->len, 0, peer, peer_len) < 0) {
        ERROR("[udp] server_recv_sendto");
    }
}
#else
static void
server_recv_cb(EV_P_ ev_io *w, int revents)
{
    server_ctx_t *server_ctx = (server_ctx_t *)w;
    struct sockaddr_storage src_addr;
    memset(&src_addr, 0, sizeof(struct sockaddr_storage));

    buffer_t *buf = ss_malloc(sizeof(buffer_t));
    balloc(buf, buf_size);

    socklen_t src_addr_len = sizeof(struct sockaddr_storage);
    unsigned int offset    = 0;

#ifdef MODULE_REDIR
    char control_buffer[64] = { 0 };
    struct msghdr msg;
    memset(&msg, 0, sizeof(struct msghdr));
    struct iovec iov[1];
    struct sockaddr_storage dst_addr;
    memset(&dst_addr, 0, sizeof(struct sockaddr_storage));

    msg.msg_name       = &src_addr;
    msg.msg_namelen    = src_addr_len;
    msg.msg_control    = control_buffer;
    msg.msg_controllen = sizeof(control_buffer);

    iov[0].iov_base = buf->data;
    iov[0].iov_len  = buf_size;
    msg.msg_iov     = iov;
    msg.msg_iovlen  = 1;

    buf->len = recvmsg(server_ctx->fd, &msg, 0);
    if (buf->len == -1) {
        ERROR("[udp] server_recvmsg");
        goto CLEAN_UP;
    } else if (buf->len > packet_size) {
        if (verbose) {
            LOGI("[udp] UDP server_recv_recvmsg fragmentation, MTU at least be: " SSIZE_FMT,
                 buf->len + PACKET_HEADER_SIZE);
        }
    }

    if (get_dstaddr(&msg, &dst_addr)) {
        LOGE("[udp] unable to get dest addr");
        goto CLEAN_UP;
    }

    src_addr_len = msg.msg_namelen;
#else
    ssize_t r;
    r = recvfrom(server_ctx->fd, buf->data, buf_size,
                 0, (struct sockaddr *)&src_addr, &src_addr_len);

    if (r == -1) {
        // error on recv
        // simply drop that packet
        ERROR("[udp] server_recv_recvfrom");
        goto CLEAN_UP;
    } else if (r > packet_size) {
        if (verbose) {
            LOGI("[udp] server_recv_recvfrom fragmentation, MTU at least be: " SSIZE_FMT, r + PACKET_HEADER_SIZE);
        }
    }

    buf->len = r;
#endif

    if (verbose) {
        LOGI("[udp] server receive a packet");
    }

#ifdef MODULE_REMOTE
    tx += buf->len;

    int err = server_ctx->crypto->decrypt_all(buf, server_ctx->crypto->cipher, buf_size);
    if (err) {
        LOGE("failed to handshake with %s: %s",
                get_addr_str((struct sockaddr *)&src_addr, false), "suspicious UDP packet");
        // drop the packet silently
        goto CLEAN_UP;
    }
#endif

#ifdef MODULE_LOCAL
#ifndef MODULE_REDIR
#ifdef __ANDROID__
    tx += buf->len;
#endif
    uint8_t frag = *(uint8_t *)(buf->data + 2);
    offset += 3;
#endif
#endif

    /*
     *
     * SOCKS5 UDP Request
     * +----+------+------+----------+----------+----------+
     * |RSV | FRAG | ATYP | DST.ADDR | DST.PORT |   DATA   |
     * +----+------+------+----------+----------+----------+
     * | 2  |  1   |  1   | Variable |    2     | Variable |
     * +----+------+------+----------+----------+----------+
     *
     * SOCKS5 UDP Response
     * +----+------+------+----------+----------+----------+
     * |RSV | FRAG | ATYP | DST.ADDR | DST.PORT |   DATA   |
     * +----+------+------+----------+----------+----------+
     * | 2  |  1   |  1   | Variable |    2     | Variable |
     * +----+------+------+----------+----------+----------+
     *
     * shadowsocks UDP Request (before encrypted)
     * +------+----------+----------+----------+
     * | ATYP | DST.ADDR | DST.PORT |   DATA   |
     * +------+----------+----------+----------+
     * |  1   | Variable |    2     | Variable |
     * +------+----------+----------+----------+
     *
     * shadowsocks UDP Response (before encrypted)
     * +------+----------+----------+----------+
     * | ATYP | DST.ADDR | DST.PORT |   DATA   |
     * +------+----------+----------+----------+
     * |  1   | Variable |    2     | Variable |
     * +------+----------+----------+----------+
     *
     * shadowsocks UDP Request and Response (after encrypted)
     * +-------+--------------+
     * |   IV  |    PAYLOAD   |
     * +-------+--------------+
     * | Fixed |   Variable   |
     * +-------+--------------+
     *
     */

#ifdef MODULE_REDIR
    char addr_header[MAX_ADDR_HEADER_SIZE] = { 0 };
    int addr_header_len                    = construct_udprelay_header(&dst_addr, addr_header);

    if (addr_header_len == 0) {
        LOGE("[udp] failed to parse tproxy addr");
        goto CLEAN_UP;
    }

    // reconstruct the buffer
    brealloc(buf, buf->len + addr_header_len, buf_size);
    memmove(buf->data + addr_header_len, buf->data, buf->len);
    memcpy(buf->data, addr_header, addr_header_len);
    buf->len += addr_header_len;

#else

    char host[MAX_HOSTNAME_LEN] = { 0 };
    char port[MAX_PORT_STR_LEN] = { 0 };
    struct sockaddr_storage dst_addr;
    memset(&dst_addr, 0, sizeof(struct sockaddr_storage));

    int addr_header_len = parse_udprelay_header(buf->data + offset, buf->len - offset,
                                                host, port, &dst_addr);
    if (addr_header_len == 0) {
        // error in parse header
        goto CLEAN_UP;
    }

#endif

#ifdef MODULE_LOCAL
    char *key = hash_key(server_ctx->remote_addr->sa_family, &src_addr);
#else
    char *key = hash_key(dst_addr.ss_family, &src_addr);
#endif

    struct cache *conn_cache = server_ctx->conn_cache;

    remote_ctx_t *remote_ctx = NULL;
    cache_lookup(conn_cache, key, HASH_KEY_LEN, (void *)&remote_ctx);

    if (remote_ctx != NULL) {
        if (sockaddr_cmp(&src_addr, &remote_ctx->src_addr, sizeof(src_addr))) {
            remote_ctx = NULL;
        }
    }

    // reset the timer
    if (remote_ctx != NULL) {
        ev_timer_again(EV_A_ & remote_ctx->watcher);
    }

    if (remote_ctx == NULL) {
        if (verbose) {
#ifdef MODULE_REDIR
            char src[SS_ADDRSTRLEN];
            char dst[SS_ADDRSTRLEN];
            strcpy(src, get_addr_str((struct sockaddr *)&src_addr, true));
            strcpy(dst, get_addr_str((struct sockaddr *)&dst_addr, true));
            LOGI("[%s] [udp] cache miss: %s <-> %s", s_port, dst, src);
#else
            LOGI("[%s] [udp] cache miss: %s:%s <-> %s", s_port, host, port,
                 get_addr_str((struct sockaddr *)&src_addr, true));
#endif
        }
    } else {
        if (verbose) {
#ifdef MODULE_REDIR
            char src[SS_ADDRSTRLEN];
            char dst[SS_ADDRSTRLEN];
            strcpy(src, get_addr_str((struct sockaddr *)&src_addr, true));
            strcpy(dst, get_addr_str((struct sockaddr *)&dst_addr, true));
            LOGI("[%s] [udp] cache hit: %s <-> %s", s_port, dst, src);
#else
            LOGI("[%s] [udp] cache hit: %s:%s <-> %s", s_port, host, port,
                 get_addr_str((struct sockaddr *)&src_addr, true));
#endif
        }
    }

#ifdef MODULE_LOCAL

#ifndef MODULE_REDIR
    if (frag) {
        LOGE("[udp] drop a message since frag is not 0, but %d", frag);
        goto CLEAN_UP;
    }
#endif

    const struct sockaddr *remote_addr = server_ctx->remote_addr;
    const int remote_addr_len          = server_ctx->remote_addr_len;

    if (remote_ctx == NULL) {
        remote_ctx = open_local_udp_remote(EV_A_ server_ctx, &src_addr, key);
        if (remote_ctx == NULL) {
            goto CLEAN_UP;
        }
    }

    if (offset > 0) {
        buf->len -= offset;
        memmove(buf->data, buf->data + offset, buf->len);
    }

    int err = server_ctx->crypto->encrypt_all(buf, server_ctx->crypto->cipher, buf_size);

    if (err) {
        // drop the packet silently
        goto CLEAN_UP;
    }

    if (buf->len > packet_size) {
        if (verbose) {
            LOGI("[udp] server_recv_sendto fragmentation, MTU at least be: " SSIZE_FMT, buf->len + PACKET_HEADER_SIZE);
        }
    }

    int s = sendto(remote_ctx->fd, buf->data, buf->len, 0, remote_addr, remote_addr_len);

    if (s == -1) {
        ERROR("[udp] server_recv_sendto");
    }

#else

    int cache_hit  = 0;
    int need_query = 0;

    char *addr_header = buf->data + offset;

    if (buf->len - addr_header_len > packet_size) {
        if (verbose) {
            LOGI("[udp] server_recv_sendto fragmentation, MTU at least be: " SSIZE_FMT,
                 buf->len - addr_header_len + PACKET_HEADER_SIZE);
        }
    }

    if (remote_ctx != NULL) {
        cache_hit = 1;
        if (dst_addr.ss_family != AF_INET && dst_addr.ss_family != AF_INET6) {
            need_query = 1;
        }
    } else {
        if (dst_addr.ss_family == AF_INET || dst_addr.ss_family == AF_INET6) {
            int remotefd = create_remote_socket(dst_addr.ss_family == AF_INET6);
            if (remotefd != -1) {
                setnonblocking(remotefd);
#ifdef SO_BROADCAST
                set_broadcast(remotefd);
#endif
#ifdef SO_NOSIGPIPE
                set_nosigpipe(remotefd);
#endif
#ifdef IP_TOS
                // Set QoS flag
                int tos   = 46 << 2;
                int rc = setsockopt(remotefd, IPPROTO_IP, IP_TOS, &tos, sizeof(tos));
                if (rc < 0 && errno != ENOPROTOOPT) {
                    LOGE("setting ipv4 dscp failed: %d", errno);
                }
#ifdef IPV6_TCLASS
                rc = setsockopt(remotefd, IPPROTO_IPV6, IPV6_TCLASS, &tos, sizeof(tos));
                if (rc < 0 && errno != ENOPROTOOPT) {
                    LOGE("setting ipv6 dscp failed: %d", errno);
                }
#endif
#endif
#ifdef SET_INTERFACE
                if (server_ctx->iface) {
                    if (setinterface(remotefd, server_ctx->iface) == -1)
                        ERROR("setinterface");
                }
#endif
                remote_ctx             = new_remote(remotefd, server_ctx);
                remote_ctx->src_addr   = src_addr;
                remote_ctx->server_ctx = server_ctx;
                memcpy(&remote_ctx->dst_addr, &dst_addr, sizeof(struct sockaddr_storage));
            } else {
                ERROR("[udp] bind() error");
                goto CLEAN_UP;
            }
        }
    }

    if (remote_ctx != NULL && !need_query) {
        size_t addr_len = get_sockaddr_len((struct sockaddr *)&dst_addr);
        int s           = sendto(remote_ctx->fd, buf->data + addr_header_len,
                                 buf->len - addr_header_len, 0,
                                 (struct sockaddr *)&dst_addr, addr_len);

        if (s == -1) {
            ERROR("[udp] sendto_remote");
            if (!cache_hit) {
                close_and_free_remote(EV_A_ remote_ctx);
            }
        } else {
            if (!cache_hit) {
                // Add to conn cache
                remote_ctx->af = dst_addr.ss_family;
                char *key = hash_key(remote_ctx->af, &remote_ctx->src_addr);
                cache_insert(server_ctx->conn_cache, key, HASH_KEY_LEN, (void *)remote_ctx);

                ev_io_start(EV_A_ & remote_ctx->io);
                ev_timer_start(EV_A_ & remote_ctx->watcher);
            }
        }
    } else {
        struct query_ctx *query_ctx = new_query_ctx(buf->data + addr_header_len,
                                                    buf->len - addr_header_len);
        query_ctx->server_ctx      = server_ctx;
        query_ctx->addr_header_len = addr_header_len;
        query_ctx->src_addr        = src_addr;
        memcpy(query_ctx->addr_header, addr_header, addr_header_len);

        if (need_query) {
            query_ctx->remote_ctx = remote_ctx;
        }

        resolv_start(host, htons(atoi(port)), resolv_cb, resolv_free_cb, query_ctx);
    }
#endif

CLEAN_UP:
    bfree(buf);
    ss_free(buf);
}
#endif

void
free_cb(void *key, void *element)
{
    remote_ctx_t *remote_ctx = (remote_ctx_t *)element;

    if (verbose) {
        LOGI("[udp] one connection freed");
    }

    close_and_free_remote(EV_DEFAULT, remote_ctx);
}

int
init_udprelay(const char *server_host, const char *server_port,
#ifdef MODULE_LOCAL
              const struct sockaddr *remote_addr, const int remote_addr_len,
#ifdef MODULE_TUNNEL
              const ss_addr_t tunnel_addr,
#endif
#endif
              int mtu, crypto_t *crypto, int timeout, const char *iface)
{
#ifdef MODULE_TUNNEL
    char tunnel_header[MAX_ADDR_HEADER_SIZE];
    size_t tunnel_header_len = encode_tunnel_destination(&tunnel_addr, tunnel_header);
    if (tunnel_header_len == 0) {
        LOGE("[udp] invalid tunnel destination");
        return -1;
    }
#endif
    s_port = server_port;
    // Initialize ev loop
    struct ev_loop *loop = EV_DEFAULT;

    // Initialize MTU
    if (mtu > 0) {
        packet_size = mtu - PACKET_HEADER_SIZE;
        buf_size    = packet_size * 2;
    }

    // ////////////////////////////////////////////////
    // Setup server context

    // Bind to port
    int serverfd = create_server_socket(server_host, server_port);
    if (serverfd < 0) {
        return -1;
    }
    setnonblocking(serverfd);

    // Initialize cache
    struct cache *conn_cache;
    cache_create(&conn_cache, MAX_UDP_CONN_NUM, free_cb);

    server_ctx_t *server_ctx = new_server_ctx(serverfd);
#ifdef MODULE_REMOTE
    server_ctx->loop = loop;
#endif
    server_ctx->timeout    = max(timeout, MIN_UDP_TIMEOUT);
    server_ctx->crypto     = crypto;
    server_ctx->iface      = iface;
    server_ctx->conn_cache = conn_cache;
#ifdef MODULE_LOCAL
    server_ctx->remote_addr     = remote_addr;
    server_ctx->remote_addr_len = remote_addr_len;
#ifdef MODULE_TUNNEL
    memcpy(server_ctx->tunnel_header, tunnel_header, tunnel_header_len);
    server_ctx->tunnel_header_len = tunnel_header_len;
#endif
#endif

    ev_io_start(loop, &server_ctx->io);

    server_ctx_list[server_num++] = server_ctx;

    return serverfd;
}

void
free_udprelay()
{
    struct ev_loop *loop = EV_DEFAULT;
    while (server_num > 0) {
        server_ctx_t *server_ctx = server_ctx_list[--server_num];
        ev_io_stop(loop, &server_ctx->io);
        close(server_ctx->fd);
        cache_delete(server_ctx->conn_cache, 0);
#ifdef MODULE_LOCAL
        free((char*) server_ctx->remote_addr);
#endif
        ss_free(server_ctx);
        server_ctx_list[server_num] = NULL;
    }
#ifdef MODULE_TUNNEL
    release_tunnel_buffer(&tunnel_request_buffer);
    release_tunnel_buffer(&tunnel_single_reply_buffer);
#ifdef SS_TUNNEL_OPENSSL_CHACHA20
    udp_chacha20_cleanup();
#endif
#endif
#ifdef TUNNEL_UDP_BATCH_SIZE
#if SS_TUNNEL_UDP_STAGE >= 11
    memset(&connected_replies, 0, sizeof(connected_replies));
#endif
    for (int i = 0; i < TUNNEL_UDP_BATCH_SIZE; i++) {
        release_tunnel_buffer(&tunnel_reply_buffers[i]);
#if SS_TUNNEL_UDP_STAGE >= 5
        release_tunnel_buffer(&tunnel_request_buffers[i]);
#endif
    }
#endif
}
