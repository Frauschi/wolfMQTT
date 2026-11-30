# wolfMQTT Zephyr module

Zephyr integration for wolfMQTT. For what the library does and how its API works, see the top-level `README.md` and the headers in `wolfmqtt/`. This file covers only what is specific to building it under Zephyr.

## Requirements

- Zephyr **v3.7** (LTS), **v4.4** or **v4.5**, with the matching Zephyr SDK (0.16.8 for v3.7, 1.0.1 for v4.x). CI runs all three.
- The wolfSSL Zephyr module, only for TLS.

## Adding wolfMQTT to a west workspace

```yaml
manifest:
  remotes:
    - name: wolfssl
      url-base: https://github.com/wolfssl

  projects:
    - name: wolfssl         # only for CONFIG_WOLFMQTT_TLS
      path: modules/crypto/wolfssl
      revision: master
      remote: wolfssl
    - name: wolfMQTT
      path: modules/lib/wolfmqtt
      revision: master
      remote: wolfssl
```

Then run `west update`. To build from a local checkout without touching the manifest, pass it as an extra module:

```sh
WOLFMQTT=/path/to/wolfMQTT
west build -b qemu_x86 <app> -- -DEXTRA_ZEPHYR_MODULES=$WOLFMQTT
```

The commands below run inside your west workspace, with `WOLFMQTT` set to wolfMQTT's absolute path.

## Configuration

`CONFIG_WOLFMQTT=y` enables the library. `menuconfig` lists the rest under **wolfMQTT Support**.

| Option | Default | Effect |
|---|---|---|
| `CONFIG_WOLFMQTT_TLS` | n | `ENABLE_MQTT_TLS`; needs `CONFIG_WOLFSSL=y` |
| `CONFIG_WOLFMQTT_SN` | n | MQTT-SN client (`WOLFMQTT_SN`) |
| `CONFIG_WOLFMQTT_BROKER` | n | Embedded broker (`WOLFMQTT_BROKER`), see below |
| `CONFIG_WOLFMQTT_BUILTIN_TRANSPORT` | y with `NET_SOCKETS` | `MqttZephyrNet_Init()`, see below |
| `CONFIG_WOLFMQTT_V5` | n | MQTT v5.0 (`WOLFMQTT_V5`), with `CONFIG_WOLFMQTT_PROPERTY_CB` |
| `CONFIG_WOLFMQTT_DISCONNECT_CB` | n | `WOLFMQTT_DISCONNECT_CB` |
| `CONFIG_WOLFMQTT_NONBLOCK` | n | `WOLFMQTT_NONBLOCK` |
| `CONFIG_WOLFMQTT_MULTITHREAD` | n | `WOLFMQTT_MULTITHREAD`, locking with Zephyr semaphores |
| `CONFIG_WOLFMQTT_MAX_QOS` | 2 | `WOLFMQTT_MAX_QOS` |
| `CONFIG_WOLFMQTT_ERROR_STRINGS` | y | `n` defines `WOLFMQTT_NO_ERROR_STRINGS` |
| `CONFIG_WOLFMQTT_DEBUG` | n | `DEBUG_WOLFMQTT` with client and socket logging through `printk()` |

### Using your own settings file

To configure wolfMQTT with macros instead, point `CONFIG_WOLFMQTT_SETTINGS_FILE` at a header in your application directory (or its `src/`):

```
CONFIG_WOLFMQTT_SETTINGS_FILE="wolfmqtt_settings_app.h"
```

That file then replaces `zephyr/wolfmqtt_zephyr_settings.h`, which maps the Kconfig options above to macros, and Kconfig hides the options it no longer applies. TLS, MQTT-SN and the broker stay Kconfig options either way, because they decide which sources are compiled and what the module links. The module defines `ENABLE_MQTT_TLS`, `WOLFMQTT_SN` and `WOLFMQTT_BROKER` from those options before it includes your file, so the file can test them, and the build stops if the file defines one without the matching option. This is the same split as the wolfSSL module's `CONFIG_WOLFSSL_SETTINGS_FILE`.

## Built-in transport

wolfMQTT does its I/O through the callbacks in an `MqttNet`. With `CONFIG_WOLFMQTT_BUILTIN_TRANSPORT` the module provides TCP callbacks on Zephyr's socket API, so an application does not need its own:

```c
#include "wolfmqtt/mqtt_client.h"
#include "wolfmqtt/mqtt_zephyr_net.h"

static MqttNet net;
static MqttZephyrNet net_ctx;

MqttZephyrNet_Init(&net, &net_ctx);
MqttClient_Init(&client, &net, msg_cb, tx_buf, sizeof(tx_buf),
                rx_buf, sizeof(rx_buf), timeout_ms);
MqttClient_NetConnect(&client, "192.0.2.10", 1883, timeout_ms, 0, NULL);
```

`zephyr/include/wolfmqtt/mqtt_zephyr_net.h` documents which addresses it takes and how it times out, blocking or with `CONFIG_WOLFMQTT_NONBLOCK`. TLS runs on top of it unchanged: pass `use_tls` and a TLS callback to `MqttClient_NetConnect()`. It does not serve MQTT-SN, which runs over UDP and needs a peek callback.

## Embedded broker

With `CONFIG_WOLFMQTT_BROKER`, `MqttBrokerNet_Zephyr_Init()` fills an `MqttBrokerNet` with socket callbacks, and the module points the broker's clock and sleep at the kernel. `zephyr/include/wolfmqtt/mqtt_zephyr_net.h` says what it listens on and how to give it TLS. Persistence (`WOLFMQTT_BROKER_PERSIST` in a settings file) stores wall-clock times, so it also needs your own `WOLFMQTT_BROKER_GET_TIME_S` backed by an RTC or SNTP.

```c
static MqttBroker broker;
static MqttBrokerNet broker_net;

MqttBrokerNet_Zephyr_Init(&broker_net);
MqttBroker_Init(&broker, &broker_net);
broker.port = 1883;
MqttBroker_Start(&broker);
while (broker.running) {
    rc = MqttBroker_Step(&broker);
    if (rc == MQTT_CODE_CONTINUE) {
        k_msleep(10);
    }
    else if (rc < 0) {
        break;
    }
}
```

`MqttBroker_Run()` does the same loop in one call. `samples/broker/` runs the broker in a thread and publishes to it from a client in the same image over `127.0.0.1`, so it needs no host broker.

## Client sample

`samples/client/` connects to a broker, subscribes to a topic, publishes one message on every QoS level up to `CONFIG_WOLFMQTT_MAX_QOS`, waits for each to come back, and prints `wolfMQTT sample passed`. `overlay-tls.conf` runs the same over TLS.

| Option | Default |
|---|---|
| `CONFIG_WOLFMQTT_SAMPLE_BROKER_HOST` | `10.0.2.2`, the host as seen from QEMU |
| `CONFIG_WOLFMQTT_SAMPLE_BROKER_PORT` | `11883`, or `18883` with TLS |
| `CONFIG_WOLFMQTT_SAMPLE_CLIENT_ID` | `wolfMQTT-zephyr-sample` |
| `CONFIG_WOLFMQTT_SAMPLE_TOPIC` | `wolfMQTT/zephyr/sample` |
| `CONFIG_WOLFMQTT_SAMPLE_TLS_PEER_NAME` | `localhost`, the name in the test broker's certificate |
| `CONFIG_WOLFMQTT_SAMPLE_CA_CERT` | empty: `scripts/broker_test/ca-cert.pem` |

The defaults match the test broker in `scripts/broker_test/`. Start it on the host from the wolfMQTT checkout, then build and run the sample:

```sh
(cd $WOLFMQTT && mosquitto -c scripts/broker_test/mosquitto.conf)

west build -p -b qemu_x86 $WOLFMQTT/zephyr/samples/client \
    -- -DEXTRA_ZEPHYR_MODULES=$WOLFMQTT
west build -t run
```

For TLS, add `-DEXTRA_CONF_FILE=overlay-tls.conf` after `--`. The TLS build sets the clock to the time CMake configured, so certificate dates check out without an RTC; rebuild with `-p` if the image is older than the certificates. A real device needs an RTC or SNTP instead.

On a Linux host the sample also runs on `native_sim` (and `native_sim/native/64`); CI runs qemu_x86 only. Its board file there uses the host's sockets through `CONFIG_NET_NATIVE_OFFLOADED_SOCKETS` and connects to `127.0.0.1`, so start the broker as above and run `build/zephyr/zephyr.exe`.

### Networking on qemu_x86

`boards/qemu_x86.conf` uses QEMU user-mode networking (`CONFIG_NET_QEMU_USER`), which reaches the host at `10.0.2.2` and needs no TAP device or root. It needs a QEMU with the SLIRP backend: the Zephyr SDK's Linux build has one, its macOS build does not, so there install QEMU from Homebrew and `export QEMU_BIN_PATH=/opt/homebrew/bin` before configuring.

qemu_x86 has no entropy device, so the same file enables `CONFIG_TEST_RANDOM_GENERATOR` and defines `WOLFSSL_ACCEPT_WEAK_ENTROPY`. Neither is random; on real hardware enable the board's entropy driver instead.

### Adding a board

Add `boards/<board>.conf` with the network interface and how it gets an address (DHCPv4, or a static `CONFIG_NET_CONFIG_MY_IPV4_ADDR`), and for TLS an entropy source. Set `CONFIG_WOLFMQTT_SAMPLE_BROKER_HOST` to the broker's address on that network.

## Upgrading from earlier versions

Earlier versions of the module compiled wolfMQTT into the application and read all of its configuration from `CONFIG_WOLFMQTT_SETTINGS_FILE`. When moving an application over:

1. Set `CONFIG_WOLFSSL=y` along with `CONFIG_WOLFMQTT_TLS=y`. The TLS option now depends on wolfSSL instead of selecting it.
2. Move the settings header into the application directory (or its `src/`) and give its name, not a path under the module, in `CONFIG_WOLFMQTT_SETTINGS_FILE`. Or drop it and use the Kconfig options above.
3. Set `CONFIG_WOLFMQTT_TLS`, `CONFIG_WOLFMQTT_SN` or `CONFIG_WOLFMQTT_BROKER` if the header defines `ENABLE_MQTT_TLS`, `WOLFMQTT_SN` or `WOLFMQTT_BROKER`; otherwise the build stops.
4. Put wolfMQTT macros in the settings header, not in `add_definitions()` or the application's compile options. The library is now its own Zephyr library, so the application's definitions no longer reach it.
5. Replace a copy of `examples/mqttnet.c` with `MqttZephyrNet_Init()`. The module no longer builds the examples' Zephyr network code.

## Running the tests

`tests/unit/` builds the host unit tests (`tests/unit_test.c`, `test_mqtt_packet.c`, `test_mqtt_client.c`) unchanged as a Zephyr image, in several configurations. `tests/transport/` checks the built-in transport and broker sockets against each other over loopback: refused connect, a read with no data, a peer that closes. Neither needs a host broker:

```sh
west twister -T $WOLFMQTT/zephyr/tests -p qemu_x86 \
    -x=EXTRA_ZEPHYR_MODULES=$WOLFMQTT
```

The client sample's twister entries need a broker. Start the test broker as above, then pass the fixture:

```sh
west twister -T $WOLFMQTT/zephyr/samples -p qemu_x86 --fixture mqtt_broker \
    -x=EXTRA_ZEPHYR_MODULES=$WOLFMQTT
```

`.github/workflows/zephyr.yml` runs both on every supported Zephyr version.
