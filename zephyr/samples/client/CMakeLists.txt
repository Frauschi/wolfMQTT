# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(wolfmqtt_client)

target_sources(app PRIVATE src/main.c)

if(CONFIG_WOLFMQTT_TLS)
  if(CONFIG_WOLFMQTT_SAMPLE_CA_CERT STREQUAL "")
    set(wolfmqtt_ca_cert
      "${ZEPHYR_WOLFMQTT_MODULE_DIR}/scripts/broker_test/ca-cert.pem")
  else()
    get_filename_component(wolfmqtt_ca_cert "${CONFIG_WOLFMQTT_SAMPLE_CA_CERT}"
      ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
  if(NOT EXISTS "${wolfmqtt_ca_cert}" OR IS_DIRECTORY "${wolfmqtt_ca_cert}")
    message(FATAL_ERROR "trust anchor ${wolfmqtt_ca_cert} is not a file")
  endif()
  generate_inc_file_for_target(app "${wolfmqtt_ca_cert}"
    "${ZEPHYR_BINARY_DIR}/include/generated/mqtt_sample_ca.inc")

  # The sample sets the clock to when CMake last configured.
  string(TIMESTAMP wolfmqtt_build_epoch "%s" UTC)
  target_compile_definitions(app PRIVATE
    WOLFMQTT_SAMPLE_EPOCH=${wolfmqtt_build_epoch})
endif()
