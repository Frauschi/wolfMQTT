/* main.c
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

#include <zephyr/kernel.h>

#include "wolfmqtt/mqtt_client.h"
#include "wolfmqtt/mqtt_zephyr_net.h"

#ifdef CONFIG_WOLFMQTT_TLS
    #include <time.h>
    #include <wolfssl/ssl.h>
#endif

#define SAMPLE_CMD_TIMEOUT_MS   5000
#define SAMPLE_KEEP_ALIVE_SEC   60
#define SAMPLE_BUF_SZ           1024
#define SAMPLE_PAYLOAD          "hello from Zephyr"

static MqttClient g_client;
static MqttNet g_net;
static MqttZephyrNet g_net_ctx;
static byte g_tx_buf[SAMPLE_BUF_SZ];
static byte g_rx_buf[SAMPLE_BUF_SZ];
static int g_received;

#ifdef CONFIG_WOLFMQTT_TLS
static const unsigned char g_ca_cert[] = {
    #include "mqtt_sample_ca.inc"
};

static int sample_tls_cb(MqttClient* client)
{
    const char* peer = CONFIG_WOLFMQTT_SAMPLE_TLS_PEER_NAME;
    int rc = WOLFSSL_FAILURE;

    client->tls.ctx = wolfSSL_CTX_new(wolfSSLv23_client_method());
    if (client->tls.ctx != NULL) {
        wolfSSL_CTX_set_verify(client->tls.ctx, WOLFSSL_VERIFY_PEER, NULL);
        rc = wolfSSL_CTX_load_verify_buffer(client->tls.ctx, g_ca_cert,
            (long)sizeof(g_ca_cert), WOLFSSL_FILETYPE_PEM);
    }

    /* Verify the certificate against peer when it names another host */
    if (rc == WOLFSSL_SUCCESS && peer[0] != '\0') {
        client->tls.ssl = wolfSSL_new(client->tls.ctx);
        rc = (client->tls.ssl != NULL) ? WOLFSSL_SUCCESS : WOLFSSL_FAILURE;
        if (rc == WOLFSSL_SUCCESS) {
            rc = wolfSSL_check_domain_name(client->tls.ssl, peer);
        }
    #ifdef HAVE_SNI
        if (rc == WOLFSSL_SUCCESS) {
            rc = wolfSSL_UseSNI(client->tls.ssl, WOLFSSL_SNI_HOST_NAME, peer,
                (word16)XSTRLEN(peer));
        }
    #endif
        if (rc == WOLFSSL_SUCCESS) {
            (void)MqttClient_Flags(client, 0,
                MQTT_CLIENT_FLAG_TLS_CUSTOM_PEER_NAME);
        }
    }

    return rc;
}
#endif /* CONFIG_WOLFMQTT_TLS */

static int sample_message_cb(MqttClient* client, MqttMessage* msg,
    byte msg_new, byte msg_done)
{
    (void)client;

    if (msg_new) {
        printk("Received %u bytes on QoS %d\n", (unsigned)msg->total_len,
            msg->qos);
    }
    if (msg_done && msg->total_len == XSTRLEN(SAMPLE_PAYLOAD)) {
        g_received++;
    }
    return MQTT_CODE_SUCCESS;
}

/* Non-blocking calls return MQTT_CODE_CONTINUE; yield before retrying. */
static int sample_pending(int rc)
{
    if (rc != MQTT_CODE_CONTINUE) {
        return 0;
    }
    k_msleep(1);
    return 1;
}

static int sample_wait_messages(int expected)
{
    int64_t deadline = k_uptime_get() + SAMPLE_CMD_TIMEOUT_MS;
    int rc = MQTT_CODE_SUCCESS;

    while (rc == MQTT_CODE_SUCCESS && g_received < expected) {
        rc = MqttClient_WaitMessage(&g_client, SAMPLE_CMD_TIMEOUT_MS);
        if (sample_pending(rc)) {
            rc = MQTT_CODE_SUCCESS;
        }
        if (rc == MQTT_CODE_SUCCESS && k_uptime_get() > deadline) {
            rc = MQTT_CODE_ERROR_TIMEOUT;
        }
    }
    return rc;
}

static int sample_run(void)
{
    MqttConnect connect;
    MqttSubscribe subscribe;
    MqttPublish publish;
    MqttDisconnect disconnect;
    MqttTopic topic;
    word16 packet_id = 0;
    int qos;
    int rc;

    rc = MqttZephyrNet_Init(&g_net, &g_net_ctx);
    if (rc == MQTT_CODE_SUCCESS) {
        rc = MqttClient_Init(&g_client, &g_net, sample_message_cb,
            g_tx_buf, sizeof(g_tx_buf), g_rx_buf, sizeof(g_rx_buf),
            SAMPLE_CMD_TIMEOUT_MS);
    }

    if (rc == MQTT_CODE_SUCCESS) {
        do {
        #ifdef CONFIG_WOLFMQTT_TLS
            rc = MqttClient_NetConnect(&g_client,
                CONFIG_WOLFMQTT_SAMPLE_BROKER_HOST,
                CONFIG_WOLFMQTT_SAMPLE_BROKER_PORT, SAMPLE_CMD_TIMEOUT_MS,
                1, sample_tls_cb);
        #else
            rc = MqttClient_NetConnect(&g_client,
                CONFIG_WOLFMQTT_SAMPLE_BROKER_HOST,
                CONFIG_WOLFMQTT_SAMPLE_BROKER_PORT, SAMPLE_CMD_TIMEOUT_MS,
                0, NULL);
        #endif
        } while (sample_pending(rc));
        printk("Connect to %s:%d: %d\n", CONFIG_WOLFMQTT_SAMPLE_BROKER_HOST,
            CONFIG_WOLFMQTT_SAMPLE_BROKER_PORT, rc);
    }

    if (rc == MQTT_CODE_SUCCESS) {
        XMEMSET(&connect, 0, sizeof(connect));
        connect.keep_alive_sec = SAMPLE_KEEP_ALIVE_SEC;
        connect.clean_session = 1;
        connect.client_id = CONFIG_WOLFMQTT_SAMPLE_CLIENT_ID;
        do {
            rc = MqttClient_Connect(&g_client, &connect);
        } while (sample_pending(rc));
    }

    if (rc == MQTT_CODE_SUCCESS) {
        XMEMSET(&subscribe, 0, sizeof(subscribe));
        XMEMSET(&topic, 0, sizeof(topic));
        topic.topic_filter = CONFIG_WOLFMQTT_SAMPLE_TOPIC;
        topic.qos = (MqttQoS)WOLFMQTT_MAX_QOS;
        subscribe.packet_id = ++packet_id;
        subscribe.topic_count = 1;
        subscribe.topics = &topic;
        do {
            rc = MqttClient_Subscribe(&g_client, &subscribe);
        } while (sample_pending(rc));
    }

    for (qos = 0; rc == MQTT_CODE_SUCCESS && qos <= WOLFMQTT_MAX_QOS; qos++) {
        XMEMSET(&publish, 0, sizeof(publish));
        publish.qos = (MqttQoS)qos;
        publish.topic_name = CONFIG_WOLFMQTT_SAMPLE_TOPIC;
        publish.packet_id = (qos > 0) ? ++packet_id : 0;
        publish.buffer = (byte*)SAMPLE_PAYLOAD;
        publish.total_len = (word32)XSTRLEN(SAMPLE_PAYLOAD);
        do {
            rc = MqttClient_Publish(&g_client, &publish);
        } while (sample_pending(rc));
        if (rc == MQTT_CODE_SUCCESS) {
            rc = sample_wait_messages(qos + 1);
        }
        printk("Publish QoS %d: %d\n", qos, rc);
    }

    if (rc == MQTT_CODE_SUCCESS) {
        XMEMSET(&disconnect, 0, sizeof(disconnect));
        do {
            rc = MqttClient_Disconnect_ex(&g_client, &disconnect);
        } while (sample_pending(rc));
    }

    (void)MqttClient_NetDisconnect(&g_client);
    MqttClient_DeInit(&g_client);
    (void)MqttZephyrNet_DeInit(&g_net);
    return rc;
}

int main(void)
{
    int rc;
#ifdef CONFIG_WOLFMQTT_TLS
    struct timespec ts = { 0 };

    /* Certificate dates need a wall clock; use the build time. */
    ts.tv_sec = (time_t)WOLFMQTT_SAMPLE_EPOCH;
    if (clock_settime(CLOCK_REALTIME, &ts) != 0) {
        printk("clock_settime failed\n");
        return 1;
    }
#endif

    rc = sample_run();
    if (rc == MQTT_CODE_SUCCESS) {
        printk("wolfMQTT sample passed\n");
    }
    else {
        printk("wolfMQTT sample failed: %d (%s)\n", rc,
            MqttClient_ReturnCodeToString(rc));
    }
    return (rc == MQTT_CODE_SUCCESS) ? 0 : 1;
}
