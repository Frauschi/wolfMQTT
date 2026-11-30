# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(wolfmqtt_unit)

set(wolfmqtt_dir ${ZEPHYR_WOLFMQTT_MODULE_DIR})
set(wolfmqtt_runner ${wolfmqtt_dir}/tests/unit_test.c)
target_sources(app PRIVATE
  src/main.c
  ${wolfmqtt_runner}
  ${wolfmqtt_dir}/tests/test_framework.c
  ${wolfmqtt_dir}/tests/test_mqtt_packet.c
  ${wolfmqtt_dir}/tests/test_mqtt_client.c)
target_include_directories(app PRIVATE ${wolfmqtt_dir})

# Only the runner, so src/main.c keeps the real main().
set_source_files_properties(${wolfmqtt_runner} PROPERTIES
  COMPILE_DEFINITIONS "main=wolfmqtt_unit_main")

set(wolfmqtt_test_hooks
  "SHELL:-include ${wolfmqtt_dir}/tests/test_broker_alloc.h"
  "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/src/test_clock.h")
target_compile_options(app PRIVATE ${wolfmqtt_test_hooks})
target_compile_options(wolfmqtt_lib PRIVATE ${wolfmqtt_test_hooks})
