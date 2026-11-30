/* wolfmqtt_zephyr_settings.h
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

/* wolfMQTT configuration for the Zephyr module, included by mqtt_types.h */

#ifndef WOLFMQTT_ZEPHYR_SETTINGS_H
#define WOLFMQTT_ZEPHYR_SETTINGS_H

#ifdef CONFIG_WOLFMQTT_TLS
    #define ENABLE_MQTT_TLS
#endif
#ifdef CONFIG_WOLFMQTT_SN
    #define WOLFMQTT_SN
#endif
#ifdef CONFIG_WOLFMQTT_BROKER
    #define WOLFMQTT_BROKER
    #define WOLFMQTT_BROKER_CUSTOM_NET
#endif

#ifdef WOLFMQTT_SETTINGS_FILE
    #include WOLFMQTT_SETTINGS_FILE
#else

#ifdef CONFIG_WOLFMQTT_V5
    #define WOLFMQTT_V5
#endif
#ifdef CONFIG_WOLFMQTT_PROPERTY_CB
    #define WOLFMQTT_PROPERTY_CB
#endif
#ifdef CONFIG_WOLFMQTT_DISCONNECT_CB
    #define WOLFMQTT_DISCONNECT_CB
#endif
#ifdef CONFIG_WOLFMQTT_NONBLOCK
    #define WOLFMQTT_NONBLOCK
#endif
#ifdef CONFIG_WOLFMQTT_MULTITHREAD
    #define WOLFMQTT_MULTITHREAD
#endif
#define WOLFMQTT_MAX_QOS CONFIG_WOLFMQTT_MAX_QOS
#ifndef CONFIG_WOLFMQTT_ERROR_STRINGS
    #define WOLFMQTT_NO_ERROR_STRINGS
#endif
#ifdef CONFIG_WOLFMQTT_DEBUG
    #define DEBUG_WOLFMQTT
    #define WOLFMQTT_DEBUG_CLIENT
    #define WOLFMQTT_DEBUG_SOCKET
#endif

#ifdef CONFIG_WOLFMQTT_BROKER
    #ifndef CONFIG_WOLFMQTT_BROKER_RETAINED
        #define WOLFMQTT_BROKER_NO_RETAINED
    #endif
    #ifndef CONFIG_WOLFMQTT_BROKER_WILL
        #define WOLFMQTT_BROKER_NO_WILL
    #endif
    #ifndef CONFIG_WOLFMQTT_BROKER_WILDCARDS
        #define WOLFMQTT_BROKER_NO_WILDCARDS
    #endif
    #ifndef CONFIG_WOLFMQTT_BROKER_AUTH
        #define WOLFMQTT_BROKER_NO_AUTH
    #endif
#endif

#endif /* WOLFMQTT_SETTINGS_FILE */

#ifdef CONFIG_WOLFMQTT_BROKER
    #include <zephyr/kernel.h>
    #if defined(WOLFMQTT_BROKER_PERSIST) && \
            !defined(WOLFMQTT_BROKER_GET_TIME_S)
        #error "Broker persistence needs WOLFMQTT_BROKER_GET_TIME_S"
    #endif
    #ifndef WOLFMQTT_BROKER_GET_TIME_S
        #define WOLFMQTT_BROKER_GET_TIME_S() \
            ((WOLFMQTT_BROKER_TIME_T)(k_uptime_get() / 1000))
    #endif
    #ifndef BROKER_SLEEP_MS
        #define BROKER_SLEEP_MS(ms) k_msleep(ms)
    #endif
#endif

#if defined(ENABLE_MQTT_TLS) && !defined(CONFIG_WOLFMQTT_TLS)
    #error "ENABLE_MQTT_TLS needs CONFIG_WOLFMQTT_TLS=y"
#endif
#if defined(WOLFMQTT_SN) && !defined(CONFIG_WOLFMQTT_SN)
    #error "WOLFMQTT_SN needs CONFIG_WOLFMQTT_SN=y"
#endif
#if defined(WOLFMQTT_BROKER) && !defined(CONFIG_WOLFMQTT_BROKER)
    #error "WOLFMQTT_BROKER needs CONFIG_WOLFMQTT_BROKER=y"
#endif

#endif /* WOLFMQTT_ZEPHYR_SETTINGS_H */
