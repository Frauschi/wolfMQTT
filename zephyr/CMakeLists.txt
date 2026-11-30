# SPDX-License-Identifier: GPL-3.0-or-later

if(CONFIG_WOLFMQTT)
  zephyr_interface_library_named(wolfMQTT)

  set(WOLFMQTT_DIR ${ZEPHYR_CURRENT_MODULE_DIR})

  target_compile_definitions(wolfMQTT INTERFACE
    WOLFMQTT_ZEPHYR WOLFMQTT_USER_SETTINGS)
  target_include_directories(wolfMQTT INTERFACE
    ${WOLFMQTT_DIR}
    ${WOLFMQTT_DIR}/zephyr
    ${WOLFMQTT_DIR}/zephyr/include)

  if(CONFIG_WOLFMQTT_HAS_SETTINGS_FILE)
    target_compile_definitions(wolfMQTT INTERFACE
      WOLFMQTT_SETTINGS_FILE="${CONFIG_WOLFMQTT_SETTINGS_FILE}")
    target_include_directories(wolfMQTT INTERFACE
      ${APPLICATION_CONFIG_DIR}
      ${APPLICATION_CONFIG_DIR}/src)
  endif()

  if(CONFIG_WOLFMQTT_TLS)
    target_link_libraries(wolfMQTT INTERFACE wolfSSL)
  endif()
  target_link_libraries(wolfMQTT INTERFACE zephyr_interface)

  zephyr_library_named(wolfmqtt_lib)
  zephyr_library_sources(
    ${WOLFMQTT_DIR}/src/mqtt_client.c
    ${WOLFMQTT_DIR}/src/mqtt_packet.c
    ${WOLFMQTT_DIR}/src/mqtt_socket.c)
  zephyr_library_sources_ifdef(CONFIG_WOLFMQTT_SN
    ${WOLFMQTT_DIR}/src/mqtt_sn_client.c
    ${WOLFMQTT_DIR}/src/mqtt_sn_packet.c)
  zephyr_library_sources_ifdef(CONFIG_WOLFMQTT_BROKER
    ${WOLFMQTT_DIR}/src/mqtt_broker.c
    ${WOLFMQTT_DIR}/src/mqtt_broker_persist.c)
  zephyr_library_compile_definitions(NO_MAIN_DRIVER)
  if(CONFIG_WOLFMQTT_BUILTIN_TRANSPORT OR CONFIG_WOLFMQTT_BROKER)
    zephyr_library_sources(${WOLFMQTT_DIR}/zephyr/src/mqtt_zephyr_net.c)
  endif()
  zephyr_library_link_libraries(wolfMQTT)
endif()
