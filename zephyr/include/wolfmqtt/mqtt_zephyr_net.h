/* mqtt_zephyr_net.h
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

/* Socket networking for the Zephyr module's client and broker */

#ifndef WOLFMQTT_ZEPHYR_NET_H
#define WOLFMQTT_ZEPHYR_NET_H

#include <stdint.h>
#include "wolfmqtt/mqtt_socket.h"
#ifdef WOLFMQTT_BROKER
    #include "wolfmqtt/mqtt_broker.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifdef CONFIG_WOLFMQTT_BUILTIN_TRANSPORT
/* Socket state behind an MqttNet; the members are private. */
typedef struct MqttZephyrNet {
    int64_t connect_start;
    unsigned char addr[32];
    int addr_len;
    int fd;
    int connecting;
} MqttZephyrNet;

/*! \brief      Fill net with TCP callbacks on Zephyr's socket API.
 *  \note       The connect callback takes a numeric IPv4 address, an IPv6
 *              address with CONFIG_NET_IPV6, or a host name with
 *              CONFIG_DNS_RESOLVER, preferring its IPv4 address. It gives up
 *              after timeout_ms, and waits without limit when timeout_ms is 0
 *              or less. With WOLFMQTT_NONBLOCK the socket is non-blocking and
 *              the callbacks return MQTT_CODE_CONTINUE instead of waiting,
 *              except that resolving a host name blocks; end an abandoned
 *              connect with MqttClient_NetDisconnect() before connecting
 *              elsewhere. Read and write return the byte count,
 *              MQTT_CODE_ERROR_TIMEOUT when the socket stays idle for
 *              timeout_ms (at once for 0), MQTT_CODE_ERROR_NETWORK on a
 *              socket error or once the peer has closed, and
 *              MQTT_CODE_ERROR_BAD_ARG without an open socket. ctx holds the
 *              socket and must stay valid until MqttZephyrNet_DeInit().
 *  \param      net     MqttNet to pass to MqttClient_Init()
 *  \param      ctx     Socket state, owned by the caller
 *  \return     MQTT_CODE_SUCCESS or MQTT_CODE_ERROR_BAD_ARG
 */
WOLFMQTT_API int MqttZephyrNet_Init(MqttNet* net, MqttZephyrNet* ctx);

/*! \brief      Close the socket, if open, and clear net.
 *  \param      net     MqttNet set up by MqttZephyrNet_Init()
 *  \return     MQTT_CODE_SUCCESS or MQTT_CODE_ERROR_BAD_ARG
 */
WOLFMQTT_API int MqttZephyrNet_DeInit(MqttNet* net);
#endif /* CONFIG_WOLFMQTT_BUILTIN_TRANSPORT */

#ifdef WOLFMQTT_BROKER
/*! \brief      Fill net with broker callbacks on Zephyr's socket API.
 *  \note       The broker listens on IPv4 INADDR_ANY. For TLS, set
 *              broker->use_tls and broker->tls_ctx before MqttBroker_Start(),
 *              since the broker's own TLS setup reads files. Pass net to
 *              MqttBroker_Init().
 *  \param      net     MqttBrokerNet to fill
 *  \return     MQTT_CODE_SUCCESS or MQTT_CODE_ERROR_BAD_ARG
 */
WOLFMQTT_API int MqttBrokerNet_Zephyr_Init(MqttBrokerNet* net);
#endif

#ifdef __cplusplus
}
#endif

#endif /* WOLFMQTT_ZEPHYR_NET_H */
