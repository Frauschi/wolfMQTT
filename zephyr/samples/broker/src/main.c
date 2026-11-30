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
#include "wolfmqtt/mqtt_broker.h"
#include "wolfmqtt/mqtt_zephyr_net.h"

#define SAMPLE_CMD_TIMEOUT_MS   5000
#define SAMPLE_BUF_SZ           512
#define SAMPLE_PAYLOAD          "hello broker"
#define SAMPLE_BROKER_STACK_SZ  8192

static MqttBroker g_broker;
static MqttBrokerNet g_broker_net;
static K_THREAD_STACK_DEFINE(g_broker_stack, SAMPLE_BROKER_STACK_SZ);
static struct k_thread g_broker_thread;

static MqttClient g_client;
static MqttNet g_net;
static MqttZephyrNet g_net_ctx;
static byte g_tx_buf[SAMPLE_BUF_SZ];
static byte g_rx_buf[SAMPLE_BUF_SZ];
static int g_received;

/* The loop of MqttBroker_Run(), after main() has already started it */
static void broker_thread(void* p1, void* p2, void* p3)
{
    int rc;

    (void)p1;
    (void)p2;
    (void)p3;
    while (g_broker.running) {
        rc = MqttBroker_Step(&g_broker);
        if (rc == MQTT_CODE_CONTINUE) {
            k_msleep(10);
        }
        else if (rc < 0) {
            printk("Broker step failed: %d\n", rc);
            break;
        }
    }
}

static int sample_message_cb(MqttClient* client, MqttMessage* msg,
    byte msg_new, byte msg_done)
{
    (void)client;
    (void)msg_new;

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

static int sample_client(void)
{
    MqttConnect connect;
    MqttSubscribe subscribe;
    MqttPublish publish;
    MqttTopic topic;
    int64_t deadline;
    int rc;

    rc = MqttZephyrNet_Init(&g_net, &g_net_ctx);
    if (rc == MQTT_CODE_SUCCESS) {
        rc = MqttClient_Init(&g_client, &g_net, sample_message_cb,
            g_tx_buf, sizeof(g_tx_buf), g_rx_buf, sizeof(g_rx_buf),
            SAMPLE_CMD_TIMEOUT_MS);
    }
    if (rc == MQTT_CODE_SUCCESS) {
        do {
            rc = MqttClient_NetConnect(&g_client, "127.0.0.1",
                CONFIG_WOLFMQTT_SAMPLE_BROKER_PORT, SAMPLE_CMD_TIMEOUT_MS, 0,
                NULL);
        } while (sample_pending(rc));
    }
    if (rc == MQTT_CODE_SUCCESS) {
        XMEMSET(&connect, 0, sizeof(connect));
        connect.keep_alive_sec = 60;
        connect.clean_session = 1;
        connect.client_id = "wolfMQTT-zephyr-local";
        do {
            rc = MqttClient_Connect(&g_client, &connect);
        } while (sample_pending(rc));
    }
    if (rc == MQTT_CODE_SUCCESS) {
        XMEMSET(&subscribe, 0, sizeof(subscribe));
        XMEMSET(&topic, 0, sizeof(topic));
        topic.topic_filter = CONFIG_WOLFMQTT_SAMPLE_TOPIC;
        topic.qos = MQTT_QOS_1;
        subscribe.packet_id = 1;
        subscribe.topic_count = 1;
        subscribe.topics = &topic;
        do {
            rc = MqttClient_Subscribe(&g_client, &subscribe);
        } while (sample_pending(rc));
    }
    if (rc == MQTT_CODE_SUCCESS) {
        XMEMSET(&publish, 0, sizeof(publish));
        publish.qos = MQTT_QOS_1;
        publish.topic_name = CONFIG_WOLFMQTT_SAMPLE_TOPIC;
        publish.packet_id = 2;
        publish.buffer = (byte*)SAMPLE_PAYLOAD;
        publish.total_len = (word32)XSTRLEN(SAMPLE_PAYLOAD);
        do {
            rc = MqttClient_Publish(&g_client, &publish);
        } while (sample_pending(rc));
    }
    deadline = k_uptime_get() + SAMPLE_CMD_TIMEOUT_MS;
    while (rc == MQTT_CODE_SUCCESS && g_received == 0) {
        rc = MqttClient_WaitMessage(&g_client, SAMPLE_CMD_TIMEOUT_MS);
        if (sample_pending(rc)) {
            rc = MQTT_CODE_SUCCESS;
        }
        if (rc == MQTT_CODE_SUCCESS && k_uptime_get() > deadline) {
            rc = MQTT_CODE_ERROR_TIMEOUT;
        }
    }
    if (rc == MQTT_CODE_SUCCESS) {
        do {
            rc = MqttClient_Disconnect(&g_client);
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

    rc = MqttBrokerNet_Zephyr_Init(&g_broker_net);
    if (rc == MQTT_CODE_SUCCESS) {
        rc = MqttBroker_Init(&g_broker, &g_broker_net);
    }
    if (rc == MQTT_CODE_SUCCESS) {
        g_broker.port = CONFIG_WOLFMQTT_SAMPLE_BROKER_PORT;
        rc = MqttBroker_Start(&g_broker);
        printk("Broker listening on port %d: %d\n",
            CONFIG_WOLFMQTT_SAMPLE_BROKER_PORT, rc);
    }
    if (rc == MQTT_CODE_SUCCESS) {
        k_thread_create(&g_broker_thread, g_broker_stack,
            K_THREAD_STACK_SIZEOF(g_broker_stack), broker_thread,
            NULL, NULL, NULL, K_PRIO_PREEMPT(1), 0, K_NO_WAIT);

        rc = sample_client();

        (void)MqttBroker_Stop(&g_broker);
        (void)k_thread_join(&g_broker_thread, K_FOREVER);
    }
    (void)MqttBroker_Free(&g_broker);

    if (rc == MQTT_CODE_SUCCESS) {
        printk("wolfMQTT broker sample passed\n");
    }
    else {
        printk("wolfMQTT broker sample failed: %d (%s)\n", rc,
            MqttClient_ReturnCodeToString(rc));
    }
    return (rc == MQTT_CODE_SUCCESS) ? 0 : 1;
}
