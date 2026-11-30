/* mqtt_zephyr_net.c
 *
 * Copyright (C) 2006-2026 wolfSSL Inc.
 *
 * This file is part of wolfMQTT.
 *
 * wolfMQTT is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * wolfMQTT is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1335, USA
 */

#include "wolfmqtt/mqtt_client.h"
#include "wolfmqtt/mqtt_zephyr_net.h"

#include <errno.h>
#include <zephyr/net/socket.h>

/* Zephyr 4.x prefixes the socket names and can build without the old ones */
#ifdef NET_AF_INET
    #define WMQ_AF_INET         NET_AF_INET
    #define WMQ_AF_INET6        NET_AF_INET6
    #define WMQ_AF_UNSPEC       NET_AF_UNSPEC
    #define WMQ_SOCK_STREAM     NET_SOCK_STREAM
    #define WMQ_IPPROTO_TCP     NET_IPPROTO_TCP
    #define WMQ_HTONS(x)        net_htons(x)
    typedef struct net_sockaddr     wmq_sockaddr;
    typedef struct net_sockaddr_in  wmq_sockaddr_in;
    typedef struct net_sockaddr_in6 wmq_sockaddr_in6;
    typedef net_socklen_t           wmq_socklen_t;
#else
    #define WMQ_AF_INET         AF_INET
    #define WMQ_AF_INET6        AF_INET6
    #define WMQ_AF_UNSPEC       AF_UNSPEC
    #define WMQ_SOCK_STREAM     SOCK_STREAM
    #define WMQ_IPPROTO_TCP     IPPROTO_TCP
    #define WMQ_HTONS(x)        htons(x)
    typedef struct sockaddr         wmq_sockaddr;
    typedef struct sockaddr_in      wmq_sockaddr_in;
    typedef struct sockaddr_in6     wmq_sockaddr_in6;
    typedef socklen_t               wmq_socklen_t;
#endif
#ifdef ZSOCK_SOL_SOCKET
    #define WMQ_SOL_SOCKET      ZSOCK_SOL_SOCKET
    #define WMQ_SO_ERROR        ZSOCK_SO_ERROR
    #define WMQ_SO_REUSEADDR    ZSOCK_SO_REUSEADDR
#else
    #define WMQ_SOL_SOCKET      SOL_SOCKET
    #define WMQ_SO_ERROR        SO_ERROR
    #define WMQ_SO_REUSEADDR    SO_REUSEADDR
#endif
#ifdef ZVFS_F_SETFL
    #define WMQ_F_GETFL         ZVFS_F_GETFL
    #define WMQ_F_SETFL         ZVFS_F_SETFL
    #define WMQ_O_NONBLOCK      ZVFS_O_NONBLOCK
#else
    #include <zephyr/posix/fcntl.h>
    #define WMQ_F_GETFL         F_GETFL
    #define WMQ_F_SETFL         F_SETFL
    #define WMQ_O_NONBLOCK      O_NONBLOCK
#endif

static int ZephyrNet_Wait(int fd, short events, int timeout_ms)
{
    struct zsock_pollfd pfd;
    int n;

    pfd.fd = fd;
    pfd.events = events;
    pfd.revents = 0;
    n = zsock_poll(&pfd, 1, timeout_ms);
    if (n == 0) {
        return MQTT_CODE_ERROR_TIMEOUT;
    }
    if (n < 0 || (pfd.revents & (ZSOCK_POLLERR | ZSOCK_POLLNVAL)) != 0) {
        return MQTT_CODE_ERROR_NETWORK;
    }
    return MQTT_CODE_SUCCESS;
}

static int ZephyrNet_SetNonBlock(int fd, int on)
{
    int flags = zsock_fcntl(fd, WMQ_F_GETFL, 0);

    if (flags < 0) {
        return MQTT_CODE_ERROR_NETWORK;
    }
    flags = on ? (flags | WMQ_O_NONBLOCK) : (flags & ~WMQ_O_NONBLOCK);
    if (zsock_fcntl(fd, WMQ_F_SETFL, flags) < 0) {
        return MQTT_CODE_ERROR_NETWORK;
    }
    return MQTT_CODE_SUCCESS;
}

/* Waits up to timeout_ms, then sends or receives once. Returns
 * MQTT_CODE_CONTINUE when the socket would block. */
static int ZephyrNet_Io(int fd, byte* buf, int buf_len, int timeout_ms,
    int is_write)
{
    int rc = MQTT_CODE_SUCCESS;
    ssize_t n;

    /* A zero-timeout poll() never sees readiness on NSOS, so do not poll */
    if (timeout_ms > 0) {
        rc = ZephyrNet_Wait(fd, is_write ? ZSOCK_POLLOUT : ZSOCK_POLLIN,
            timeout_ms);
    }
    if (rc == MQTT_CODE_SUCCESS) {
        if (is_write) {
            n = zsock_send(fd, buf, (size_t)buf_len, ZSOCK_MSG_DONTWAIT);
        }
        else {
            n = zsock_recv(fd, buf, (size_t)buf_len, ZSOCK_MSG_DONTWAIT);
        }
        if (n > 0) {
            rc = (n > buf_len) ? buf_len : (int)n;
        }
        else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            rc = MQTT_CODE_CONTINUE;
        }
        else {
            rc = MQTT_CODE_ERROR_NETWORK;
        }
    }
    return rc;
}

#ifdef CONFIG_WOLFMQTT_BUILTIN_TRANSPORT
typedef union {
    wmq_sockaddr     sa;
    wmq_sockaddr_in  in;
#ifdef CONFIG_NET_IPV6
    wmq_sockaddr_in6 in6;
#endif
} ZephyrNetAddr;

static int ZephyrNet_Resolve(const char* host, word16 port,
    ZephyrNetAddr* addr, int* addr_len)
{
    int rc = MQTT_CODE_ERROR_NETWORK;
#ifdef CONFIG_DNS_RESOLVER
    struct zsock_addrinfo hints;
    struct zsock_addrinfo* res = NULL;
    struct zsock_addrinfo* cur = NULL;
#endif

    XMEMSET(addr, 0, sizeof(*addr));
    if (zsock_inet_pton(WMQ_AF_INET, host, &addr->in.sin_addr) == 1) {
        addr->in.sin_family = WMQ_AF_INET;
        addr->in.sin_port = WMQ_HTONS(port);
        *addr_len = (int)sizeof(addr->in);
        rc = MQTT_CODE_SUCCESS;
    }
#ifdef CONFIG_NET_IPV6
    else if (zsock_inet_pton(WMQ_AF_INET6, host, &addr->in6.sin6_addr) == 1) {
        addr->in6.sin6_family = WMQ_AF_INET6;
        addr->in6.sin6_port = WMQ_HTONS(port);
        *addr_len = (int)sizeof(addr->in6);
        rc = MQTT_CODE_SUCCESS;
    }
#endif
#ifdef CONFIG_DNS_RESOLVER
    else {
        XMEMSET(&hints, 0, sizeof(hints));
    #ifdef CONFIG_NET_IPV6
        hints.ai_family = WMQ_AF_UNSPEC;
    #else
        hints.ai_family = WMQ_AF_INET;
    #endif
        hints.ai_socktype = WMQ_SOCK_STREAM;
        if (zsock_getaddrinfo(host, NULL, &hints, &res) == 0) {
            for (cur = res; cur != NULL; cur = cur->ai_next) {
                if (cur->ai_family == WMQ_AF_INET) {
                    break;
                }
            }
            if (cur == NULL) {
                cur = res;
            }
        }
        if (cur != NULL && cur->ai_addrlen <= sizeof(*addr)) {
            XMEMCPY(addr, cur->ai_addr, cur->ai_addrlen);
            *addr_len = (int)cur->ai_addrlen;
            /* sin_port and sin6_port share an offset */
            addr->in.sin_port = WMQ_HTONS(port);
            rc = MQTT_CODE_SUCCESS;
        }
        if (res != NULL) {
            zsock_freeaddrinfo(res);
        }
    }
#endif

    return rc;
}

static int ZephyrNet_Disconnect(void* context)
{
    MqttZephyrNet* ctx = (MqttZephyrNet*)context;

    if (ctx == NULL) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
    if (ctx->fd >= 0) {
        (void)zsock_close(ctx->fd);
    }
    ctx->fd = -1;
    ctx->connecting = 0;
    return MQTT_CODE_SUCCESS;
}

static int ZephyrNet_Connect(void* context, const char* host, word16 port,
    int timeout_ms)
{
    MqttZephyrNet* ctx = (MqttZephyrNet*)context;
    ZephyrNetAddr addr;
    int addr_len = 0;
    int rc = MQTT_CODE_SUCCESS;

    if (ctx == NULL || host == NULL) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }

    if (!ctx->connecting) {
        if (ctx->fd >= 0) {
            (void)ZephyrNet_Disconnect(ctx);
        }
        rc = ZephyrNet_Resolve(host, port, &addr, &addr_len);
        if (rc == MQTT_CODE_SUCCESS && addr_len > (int)sizeof(ctx->addr)) {
            rc = MQTT_CODE_ERROR_NETWORK;
        }
        if (rc == MQTT_CODE_SUCCESS) {
            XMEMCPY(ctx->addr, &addr, (size_t)addr_len);
            ctx->addr_len = addr_len;
            ctx->fd = zsock_socket(addr.sa.sa_family, WMQ_SOCK_STREAM,
                WMQ_IPPROTO_TCP);
            if (ctx->fd < 0) {
                rc = MQTT_CODE_ERROR_NETWORK;
            }
        }
        if (rc == MQTT_CODE_SUCCESS) {
            rc = ZephyrNet_SetNonBlock(ctx->fd, 1);
        }
        if (rc == MQTT_CODE_SUCCESS) {
            if (zsock_connect(ctx->fd, &addr.sa, addr_len) == 0) {
                ctx->connecting = 0;
            }
            else if (errno == EINPROGRESS) {
                ctx->connecting = 1;
                ctx->connect_start = k_uptime_get();
            }
            else {
                rc = MQTT_CODE_ERROR_NETWORK;
            }
        }
    }

    if (rc == MQTT_CODE_SUCCESS && ctx->connecting) {
    #ifndef WOLFMQTT_NONBLOCK
        int so_error = 0;
        wmq_socklen_t so_len = sizeof(so_error);
    #endif
    #ifdef WOLFMQTT_NONBLOCK
        /* Ask connect() for the outcome; see ZephyrNet_Io() on poll() */
        XMEMCPY(&addr, ctx->addr, (size_t)ctx->addr_len);
        if (zsock_connect(ctx->fd, &addr.sa, ctx->addr_len) == 0 ||
                errno == EISCONN) {
            ctx->connecting = 0;
        }
        else if (errno != EALREADY && errno != EINPROGRESS) {
            rc = MQTT_CODE_ERROR_NETWORK;
        }
        else if (timeout_ms > 0 &&
                k_uptime_get() - ctx->connect_start >= timeout_ms) {
            rc = MQTT_CODE_ERROR_TIMEOUT;
        }
        else {
            return MQTT_CODE_CONTINUE;
        }
    #else
        rc = ZephyrNet_Wait(ctx->fd, ZSOCK_POLLOUT,
            (timeout_ms > 0) ? timeout_ms : -1);
        if (rc == MQTT_CODE_SUCCESS) {
            ctx->connecting = 0;
            if (zsock_getsockopt(ctx->fd, WMQ_SOL_SOCKET, WMQ_SO_ERROR,
                    &so_error, &so_len) != 0 || so_error != 0) {
                rc = MQTT_CODE_ERROR_NETWORK;
            }
        }
    #endif
    }

#ifndef WOLFMQTT_NONBLOCK
    if (rc == MQTT_CODE_SUCCESS) {
        rc = ZephyrNet_SetNonBlock(ctx->fd, 0);
    }
#endif

    if (rc != MQTT_CODE_SUCCESS) {
        (void)ZephyrNet_Disconnect(ctx);
    }
    return rc;
}

static int ZephyrNet_Read(void* context, byte* buf, int buf_len,
    int timeout_ms)
{
    MqttZephyrNet* ctx = (MqttZephyrNet*)context;
    int rc;

    if (ctx == NULL || buf == NULL || buf_len <= 0 || ctx->fd < 0) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
#ifdef WOLFMQTT_NONBLOCK
    rc = ZephyrNet_Io(ctx->fd, buf, buf_len, 0, 0);
    (void)timeout_ms;
#else
    rc = ZephyrNet_Io(ctx->fd, buf, buf_len, timeout_ms, 0);
    if (rc == MQTT_CODE_CONTINUE) {
        rc = MQTT_CODE_ERROR_TIMEOUT;
    }
#endif
    return rc;
}

static int ZephyrNet_Write(void* context, const byte* buf, int buf_len,
    int timeout_ms)
{
    MqttZephyrNet* ctx = (MqttZephyrNet*)context;
    int rc;

    if (ctx == NULL || buf == NULL || buf_len <= 0 || ctx->fd < 0) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
#ifdef WOLFMQTT_NONBLOCK
    rc = ZephyrNet_Io(ctx->fd, (byte*)buf, buf_len, 0, 1);
    (void)timeout_ms;
#else
    rc = ZephyrNet_Io(ctx->fd, (byte*)buf, buf_len, timeout_ms, 1);
    if (rc == MQTT_CODE_CONTINUE) {
        rc = MQTT_CODE_ERROR_TIMEOUT;
    }
#endif
    return rc;
}

int MqttZephyrNet_Init(MqttNet* net, MqttZephyrNet* ctx)
{
    if (net == NULL || ctx == NULL) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }

    XMEMSET(ctx, 0, sizeof(*ctx));
    ctx->fd = -1;

    XMEMSET(net, 0, sizeof(*net));
    net->context = ctx;
    net->connect = ZephyrNet_Connect;
    net->read = ZephyrNet_Read;
    net->write = ZephyrNet_Write;
    net->disconnect = ZephyrNet_Disconnect;

    return MQTT_CODE_SUCCESS;
}

int MqttZephyrNet_DeInit(MqttNet* net)
{
    if (net == NULL) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
    if (net->context != NULL) {
        (void)ZephyrNet_Disconnect(net->context);
    }
    XMEMSET(net, 0, sizeof(*net));
    return MQTT_CODE_SUCCESS;
}
#endif /* CONFIG_WOLFMQTT_BUILTIN_TRANSPORT */

#ifdef WOLFMQTT_BROKER
static int ZephyrBroker_Listen(void* ctx, BROKER_SOCKET_T* sock, word16 port,
    int backlog)
{
    wmq_sockaddr_in addr;
    int opt = 1;
    int fd;
    int rc;

    (void)ctx;
    if (sock == NULL) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
    fd = zsock_socket(WMQ_AF_INET, WMQ_SOCK_STREAM, WMQ_IPPROTO_TCP);
    if (fd < 0) {
        return MQTT_CODE_ERROR_NETWORK;
    }
    (void)zsock_setsockopt(fd, WMQ_SOL_SOCKET, WMQ_SO_REUSEADDR, &opt,
        sizeof(opt));

    XMEMSET(&addr, 0, sizeof(addr));
    addr.sin_family = WMQ_AF_INET;
    addr.sin_port = WMQ_HTONS(port);

    rc = ZephyrNet_SetNonBlock(fd, 1);
    if (rc == MQTT_CODE_SUCCESS &&
            zsock_bind(fd, (wmq_sockaddr*)&addr, sizeof(addr)) < 0) {
        rc = MQTT_CODE_ERROR_NETWORK;
    }
    if (rc == MQTT_CODE_SUCCESS && zsock_listen(fd, backlog) < 0) {
        rc = MQTT_CODE_ERROR_NETWORK;
    }
    if (rc == MQTT_CODE_SUCCESS) {
        *sock = fd;
    }
    else {
        (void)zsock_close(fd);
    }
    return rc;
}

static int ZephyrBroker_Accept(void* ctx, BROKER_SOCKET_T listen_sock,
    BROKER_SOCKET_T* client_sock)
{
    int fd;

    (void)ctx;
    if (client_sock == NULL) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
    fd = zsock_accept(listen_sock, NULL, NULL);
    if (fd < 0) {
        /* Only an unusable listening socket is fatal */
        if (errno == EBADF || errno == EINVAL || errno == ENOTSOCK) {
            return MQTT_CODE_ERROR_NETWORK;
        }
        return MQTT_CODE_CONTINUE;
    }
    if (ZephyrNet_SetNonBlock(fd, 1) != MQTT_CODE_SUCCESS) {
        (void)zsock_close(fd);
        return MQTT_CODE_CONTINUE;
    }
    *client_sock = fd;
    return MQTT_CODE_SUCCESS;
}

static int ZephyrBroker_Read(void* ctx, BROKER_SOCKET_T sock, byte* buf,
    int buf_len, int timeout_ms)
{
    (void)ctx;
    if (buf == NULL || buf_len <= 0) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
    if (sock < 0) {
        return MQTT_CODE_ERROR_NETWORK;
    }
    return ZephyrNet_Io(sock, buf, buf_len, timeout_ms, 0);
}

static int ZephyrBroker_Write(void* ctx, BROKER_SOCKET_T sock,
    const byte* buf, int buf_len, int timeout_ms)
{
    (void)ctx;
    if (buf == NULL || buf_len <= 0) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
    if (sock < 0) {
        return MQTT_CODE_ERROR_NETWORK;
    }
    return ZephyrNet_Io(sock, (byte*)buf, buf_len, timeout_ms, 1);
}

static int ZephyrBroker_Close(void* ctx, BROKER_SOCKET_T sock)
{
    (void)ctx;
    if (sock != BROKER_SOCKET_INVALID) {
        (void)zsock_close(sock);
    }
    return MQTT_CODE_SUCCESS;
}

int MqttBrokerNet_Zephyr_Init(MqttBrokerNet* net)
{
    if (net == NULL) {
        return MQTT_CODE_ERROR_BAD_ARG;
    }
    XMEMSET(net, 0, sizeof(*net));
    net->listen = ZephyrBroker_Listen;
    net->accept = ZephyrBroker_Accept;
    net->read = ZephyrBroker_Read;
    net->write = ZephyrBroker_Write;
    net->close = ZephyrBroker_Close;
    return MQTT_CODE_SUCCESS;
}
#endif /* WOLFMQTT_BROKER */
