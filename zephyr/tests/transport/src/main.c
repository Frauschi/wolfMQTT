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

#define UNIT_TEST_IMPLEMENTATION
#include "tests/unit_test.h"

#define TEST_HOST           "127.0.0.1"
#define TEST_BASE_PORT      18890
#define TEST_CLOSED_PORT    18889
#define TEST_TIMEOUT_MS     2000

static MqttNet g_net;
static MqttZephyrNet g_ctx;
static MqttBrokerNet g_bnet;
static BROKER_SOCKET_T g_listen = BROKER_SOCKET_INVALID;
static BROKER_SOCKET_T g_peer = BROKER_SOCKET_INVALID;
static word16 g_port = TEST_BASE_PORT;

static int pending(int rc)
{
    if (rc != MQTT_CODE_CONTINUE) {
        return 0;
    }
    k_msleep(1);
    return 1;
}

static int client_connect(word16 port)
{
    int rc;

    do {
        rc = g_net.connect(g_net.context, TEST_HOST, port, TEST_TIMEOUT_MS);
    } while (pending(rc));
    return rc;
}

static int client_read(byte* buf, int len, int timeout_ms)
{
    int rc;

    do {
        rc = g_net.read(g_net.context, buf, len, timeout_ms);
    } while (pending(rc));
    return rc;
}

static int peer_accept(void)
{
    int rc;

    do {
        rc = g_bnet.accept(g_bnet.ctx, g_listen, &g_peer);
    } while (pending(rc));
    return rc;
}

/* Fresh port per case, so no case waits on an earlier one's TIME_WAIT */
static void setup(void)
{
    g_port++;
    (void)MqttZephyrNet_Init(&g_net, &g_ctx);
    (void)MqttBrokerNet_Zephyr_Init(&g_bnet);
    if (g_bnet.listen(g_bnet.ctx, &g_listen, g_port, 4) !=
            MQTT_CODE_SUCCESS) {
        g_listen = BROKER_SOCKET_INVALID;
    }
}

static void teardown(void)
{
    (void)MqttZephyrNet_DeInit(&g_net);
    (void)g_bnet.close(g_bnet.ctx, g_peer);
    (void)g_bnet.close(g_bnet.ctx, g_listen);
    g_peer = BROKER_SOCKET_INVALID;
    g_listen = BROKER_SOCKET_INVALID;
}

TEST(init_rejects_null_arguments)
{
    ASSERT_EQ(MQTT_CODE_ERROR_BAD_ARG, MqttZephyrNet_Init(NULL, &g_ctx));
    ASSERT_EQ(MQTT_CODE_ERROR_BAD_ARG, MqttZephyrNet_Init(&g_net, NULL));
    ASSERT_EQ(MQTT_CODE_ERROR_BAD_ARG, MqttZephyrNet_DeInit(NULL));
    ASSERT_EQ(MQTT_CODE_ERROR_BAD_ARG, MqttBrokerNet_Zephyr_Init(NULL));
}

TEST(connect_to_closed_port_is_network_error)
{
    ASSERT_EQ(MQTT_CODE_ERROR_NETWORK, client_connect(TEST_CLOSED_PORT));
    ASSERT_EQ(-1, g_ctx.fd);
}

TEST(connect_to_unparsable_host_is_network_error)
{
    int rc;

    rc = g_net.connect(g_net.context, "not an address", g_port,
        TEST_TIMEOUT_MS);
    ASSERT_EQ(MQTT_CODE_ERROR_NETWORK, rc);
    ASSERT_EQ(-1, g_ctx.fd);
}

TEST(accept_without_peer_continues)
{
    ASSERT_NE(BROKER_SOCKET_INVALID, g_listen);
    ASSERT_EQ(MQTT_CODE_CONTINUE,
        g_bnet.accept(g_bnet.ctx, g_listen, &g_peer));
}

TEST(bytes_cross_in_both_directions)
{
    byte buf[4];

    ASSERT_NE(BROKER_SOCKET_INVALID, g_listen);
    ASSERT_EQ(MQTT_CODE_SUCCESS, client_connect(g_port));
    ASSERT_EQ(MQTT_CODE_SUCCESS, peer_accept());

    ASSERT_EQ(4, g_net.write(g_net.context, (const byte*)"ping", 4,
        TEST_TIMEOUT_MS));
    ASSERT_EQ(4, g_bnet.read(g_bnet.ctx, g_peer, buf, sizeof(buf),
        TEST_TIMEOUT_MS));
    ASSERT_MEM_EQ("ping", buf, 4);

    ASSERT_EQ(4, g_bnet.write(g_bnet.ctx, g_peer, (const byte*)"pong", 4,
        TEST_TIMEOUT_MS));
    ASSERT_EQ(4, client_read(buf, sizeof(buf), TEST_TIMEOUT_MS));
    ASSERT_MEM_EQ("pong", buf, 4);
}

TEST(read_without_data_does_not_block)
{
    byte buf[4];
    int rc;

    ASSERT_NE(BROKER_SOCKET_INVALID, g_listen);
    ASSERT_EQ(MQTT_CODE_SUCCESS, client_connect(g_port));
    ASSERT_EQ(MQTT_CODE_SUCCESS, peer_accept());

    rc = g_net.read(g_net.context, buf, sizeof(buf), 100);
#ifdef WOLFMQTT_NONBLOCK
    ASSERT_EQ(MQTT_CODE_CONTINUE, rc);
#else
    ASSERT_EQ(MQTT_CODE_ERROR_TIMEOUT, rc);
#endif
}

TEST(read_after_peer_close_is_network_error)
{
    byte buf[4];

    ASSERT_NE(BROKER_SOCKET_INVALID, g_listen);
    ASSERT_EQ(MQTT_CODE_SUCCESS, client_connect(g_port));
    ASSERT_EQ(MQTT_CODE_SUCCESS, peer_accept());

    (void)g_bnet.close(g_bnet.ctx, g_peer);
    g_peer = BROKER_SOCKET_INVALID;
    ASSERT_EQ(MQTT_CODE_ERROR_NETWORK,
        client_read(buf, sizeof(buf), TEST_TIMEOUT_MS));
}

TEST(io_after_disconnect_is_bad_arg)
{
    byte buf[4];

    ASSERT_NE(BROKER_SOCKET_INVALID, g_listen);
    ASSERT_EQ(MQTT_CODE_SUCCESS, client_connect(g_port));
    ASSERT_EQ(MQTT_CODE_SUCCESS, g_net.disconnect(g_net.context));
    ASSERT_EQ(MQTT_CODE_ERROR_BAD_ARG,
        g_net.read(g_net.context, buf, sizeof(buf), 100));
    ASSERT_EQ(MQTT_CODE_ERROR_BAD_ARG,
        g_net.write(g_net.context, buf, sizeof(buf), 100));
}

#ifndef CONFIG_NET_NATIVE_OFFLOADED_SOCKETS
/* Zephyr drops SYNs to a full backlog; host sockets accept past it */
TEST(connect_to_full_backlog_times_out)
{
    MqttNet fill_net;
    MqttZephyrNet fill_ctx;
    int fill_rc;
    int rc = MQTT_CODE_ERROR_BAD_ARG;

    (void)g_bnet.close(g_bnet.ctx, g_listen);
    g_listen = BROKER_SOCKET_INVALID;
    ASSERT_EQ(MQTT_CODE_SUCCESS,
        g_bnet.listen(g_bnet.ctx, &g_listen, g_port, 1));

    (void)MqttZephyrNet_Init(&fill_net, &fill_ctx);
    do {
        fill_rc = fill_net.connect(fill_net.context, TEST_HOST, g_port,
            TEST_TIMEOUT_MS);
    } while (pending(fill_rc));
    if (fill_rc == MQTT_CODE_SUCCESS) {
        do {
            rc = g_net.connect(g_net.context, TEST_HOST, g_port, 300);
        } while (pending(rc));
    }
    (void)MqttZephyrNet_DeInit(&fill_net);

    ASSERT_EQ(MQTT_CODE_SUCCESS, fill_rc);
    ASSERT_EQ(MQTT_CODE_ERROR_TIMEOUT, rc);
    ASSERT_EQ(-1, g_ctx.fd);
}
#endif

static int run_tests(void)
{
    TEST_RUNNER_BEGIN();
    TEST_SUITE_BEGIN("zephyr_net", setup, teardown);
#ifndef CONFIG_NET_NATIVE_OFFLOADED_SOCKETS
    RUN_TEST(connect_to_full_backlog_times_out);
#endif
    RUN_TEST(init_rejects_null_arguments);
    RUN_TEST(connect_to_closed_port_is_network_error);
    RUN_TEST(connect_to_unparsable_host_is_network_error);
    RUN_TEST(accept_without_peer_continues);
    RUN_TEST(bytes_cross_in_both_directions);
    RUN_TEST(read_without_data_does_not_block);
    RUN_TEST(read_after_peer_close_is_network_error);
    RUN_TEST(io_after_disconnect_is_bad_arg);
    TEST_SUITE_END();
    TEST_RUNNER_END();
}

int main(void)
{
    printk("wolfMQTT transport test result: %d\n", run_tests());
    return 0;
}
