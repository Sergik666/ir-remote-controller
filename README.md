# ESP8266 IR Remote — Wi-Fi controller for LED garlands

ESP8266 · PlatformIO · Arduino · LittleFS · NEC IR

![LED garland and original remote — product reference](docs/images/garland-remote.jpg)

A local Wi-Fi replacement for a 13-button infrared remote supplied with an AliExpress LED curtain/string light. Control power, timer, eight lighting modes and brightness from a phone, PC or HTTP API. No cloud service is required. The exact seller/model is unknown; compatibility with other garlands is not guaranteed.

## Hardware

| Component | Purpose |
|---|---|
| WEMOS D1 R1 (ESP8266, 4 MB flash) | Controller |
| HX-53 IR transmitter | Required for normal operation |
| HX-M121 IR receiver | Optional, for decoding remote buttons |
| USB data cable, jumper wires | Power, programming and wiring |
| Original NEC remote and garland controller | Target device |

<img src="docs/images/wemos-d1.jpg" width="340" alt="Actual WEMOS D1 R1 board"> <img src="docs/images/ir-modules.jpg" width="340" alt="IR module product reference">

## Wiring

![Wiring diagram](docs/images/wiring.svg)

Disconnect USB before wiring. Use the labels on your actual modules; connector order may differ. Both tested modules worked at 3.3 V. ESP8266 GPIOs are not 5 V tolerant. Do not connect to the garland's mains wiring.

| Module pin | WEMOS D1 R1 |
|---|---|
| HX-53 DAT | GPIO12 (MISO / D12) |
| HX-53 VCC | 3.3V |
| HX-53 GND | GND |
| HX-M121 DAT/OUT (optional) | GPIO14 (SCK / D13) |
| HX-M121 VCC | 3.3V |
| HX-M121 GND | GND |

The receiver and transmitter were tested separately; the current firmware needs only the transmitter. Aim it at the garland's IR sensor, initially from 5–10 cm.

<img src="docs/images/receiver.jpg" width="300" alt="Actual IR receiver"> <img src="docs/images/receiver-wiring.jpg" width="300" alt="Receiver wiring on the board">

## Installation

1. Install [VS Code](https://code.visualstudio.com/) and [PlatformIO IDE](https://platformio.org/install/ide?install=vscode).
2. Clone the repository and open its root folder in VS Code:

   ```sh
   git clone https://github.com/Sergik666/esp8266-ir-remote.git
   cd esp8266-ir-remote
   ```

3. Copy `include/wifi_config.example.h` to `include/wifi_config.h` and enter your 2.4 GHz Wi-Fi credentials:

   ```cpp
   #pragma once
   constexpr char WIFI_SSID[] = "YOUR_WIFI_NAME";
   constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
   ```

   Ensure `.gitignore` contains `/include/wifi_config.h`. Never commit real credentials.
4. Check `platformio.ini` (tested with Espressif8266 4.2.1, Arduino core 3.1.2, IRremoteESP8266 2.9.0):

   ```ini
   [env:d1]
   platform = espressif8266
   board = d1
   framework = arduino
   monitor_speed = 115200
   board_build.filesystem = littlefs
   lib_deps = crankyoldgit/IRremoteESP8266
   ```

5. Connect USB, close Serial Monitor and run these commands in the PlatformIO terminal:

   ```sh
   pio run -e d1 -t upload
   pio run -e d1 -t uploadfs
   pio device monitor -b 115200
   ```

   Alternatively use **Project Tasks → d1 → General → Upload**, then **Platform → Upload Filesystem Image**. Both uploads are required; ordinary firmware upload does not upload `data/`.
6. Reset the board if needed. Find `IP address:` in the serial output and open `http://<device-ip>/` on the same local network.

![Illustrative web remote preview](docs/images/web-remote.svg)

*Illustrative reconstruction of the implemented interface, not a live screenshot.*

## HTTP API

The examples use `192.168.0.2`. Replace it with the address printed by your board if different.

```sh
curl -X GET http://192.168.0.2/api/commands
curl -X POST http://192.168.0.2/api/send/on
curl -X POST http://192.168.0.2/api/send/off
```

On Windows PowerShell use `curl.exe` instead of `curl`. GET `/api/commands` returns a JSON array of command names. POST `/api/send/<command>` returns `{"success":true}` for a recognized command or HTTP 404 for an unknown command. Success confirms transmission, not the physical state of the lights.

| Command | NEC code (32 bits) |
|---|---|
| `on` | `0xFFA25D` |
| `off` | `0xFFE21D` |
| `timer` | `0xFF629D` |
| `mode1` | `0xFF22DD` |
| `mode2` | `0xFFC23D` |
| `mode3` | `0xFFE01F` |
| `mode4` | `0xFF906F` |
| `mode5` | `0xFF6897` |
| `mode6` | `0xFFB04F` |
| `mode7` | `0xFF30CF` |
| `mode8` | `0xFF7A85` |
| `brightness_up` | `0xFF5AA5` |
| `brightness_down` | `0xFF10EF` |

NEC address: `0x00`. Commands are defined in `include/ir_commands.h`. See [recorded commands](docs/garland_commands.md).

## Performance diagnostics

The `platformio.ini` build flags control timing logs:

- `ENABLE_PERF_DIAGNOSTICS=1`: enable timing logs; `0`: compile them out.
- `PERF_THRESHOLD_MS=100`: report operations taking at least 100 ms.

Logs cover Wi-Fi, HTTP, MQTT, the MQTT client loop and reply publication.
MQTT heap diagnostics remain enabled independently. Rebuild and upload after
changing flags. Web assets are embedded during the build; do not upload a
filesystem image for these changes, as it can overwrite stored settings.

## Troubleshooting

| Symptom | Check |
|---|---|
| `wifi_config.h` missing | Create it in `include/`, not `src/`; check the extension. |
| Wi-Fi never connects | Check SSID/password and 2.4 GHz network. |
| `Not found` on home page | Check that the web assets exist in `data/`, then rebuild and upload the firmware. |
| COM port busy | Close Serial Monitor before uploading. |
| Garlands do not respond | Check GPIO12, power, common ground, line of sight and compatibility. |
| Old web interface | Refresh without cache (Ctrl+F5). |

## Project layout

```text
src/main.cpp                 Firmware and HTTP API
include/ir_commands.h        Recorded NEC commands
include/wifi_config.h        Local credentials (ignored by Git)
include/wifi_config.example.h Credential template
data/                       HTML, CSS and JavaScript for LittleFS
examples/01_serial_test/     Board test
examples/02_ir_receiver/     Decode IR signals
examples/03_ir_transmitter/  Alternate ON/OFF every 5 seconds
docs/garland_commands.md     Command reference
docs/images/                 Documentation images
```

To run an example, temporarily copy its `main.cpp` into `src/main.cpp` (back up the original first), upload, then restore the main firmware. Receiver example uses GPIO14; transmitter example uses GPIO12.

## Scope and security

This repository is the finished garland-specific prototype. Universal remote learning, persistent user-defined commands and Wi-Fi provisioning are outside its current scope. Local settings require authentication, but HTTP is not encrypted and ordinary local IR endpoints are not authenticated. Use only on a trusted local network and do not forward its ports to the internet.

## References

- [PlatformIO — WEMOS D1 R1](https://docs.platformio.org/en/stable/boards/espressif8266/d1.html)
- [PlatformIO — ESP8266 and filesystem upload](https://docs.platformio.org/en/latest/platforms/espressif8266.html)
- [IRremoteESP8266](https://github.com/crankyoldgit/IRremoteESP8266)

Hardware photos are from the project build. Garland and module product images are supplied reference images; their original listing and reuse rights have not been verified.

## MQTT IR commands

Publish to `ir/devices/<device_id>/command` with QoS 1 and retain disabled.

```json
{"request_id":"ir-001","action":"send_ir","protocol":"NEC","code":"FFA25D","bits":32}
```

NEC only, 32 bits, 1–8 hexadecimal digits without a prefix. Responses are published to `response` with QoS 1 and retain disabled. Success means the transmitter routine completed, not that the appliance received the signal. The last eight executed IR request IDs are cached in RAM; identical retries return `duplicate: true` without retransmission. Reusing a cached ID with another code returns `request_id_conflict`. Cache is lost on reboot, identity change or eviction. A fixed FIFO stores up to eight parsed commands (configurable with MQTT_COMMAND_QUEUE_SIZE, 1–16). One command is processed per service loop. Queue overflow returns a deferred `queue_full` error when the separate static rejection FIFO has capacity (MQTT_ERROR_QUEUE_SIZE, default 24, range 1–32). Normal and rejection replies alternate when both queues have work. Oversized or malformed requests and overflow of the rejection FIFO may receive no response. Pending commands are discarded on disconnect to avoid stale execution. The server should wait for a response and retry with the same request ID on timeout, subject to the bounded deduplication cache. Queue wait measures time after receipt, not network latency. Counters reset on reboot; executed_ir counts physical IR send calls, not ping or validation errors. Never retain commands.

### Overflow diagnostics

`rejected` counts command FIFO overflow, `error_replies` counts successful queue_full publications, `error_lost` counts rejection replies discarded or failed locally, and `error_depth` is the current rejection FIFO depth. A failed QoS 1 publish can have reached the broker; counters do not prove end-to-end delivery. Both queues are cleared on disconnect. A queue_full reply means that arrival was not admitted; it does not establish whether another arrival with the same ID executed.

Run `python tools/mqtt_test/mqtt_test.py --mode overflow --count 16 --report overflow16-report.json` (or count 32). The test requires successful pings, at least one executed IR command and one explicit rejection, and no missing or unexpected responses. If no overflow occurs, the test exits nonzero. Normal burst mode still requires all IR commands to succeed.

## Restore on boot (20.0)

Experimental local boot plan, independent of Wi-Fi and MQTT. Disabled by
default; server 19.2 synchronizes successful user-view actions without
changing the enable flag. Server 20.0 manages restore settings on firmware
1.3.0 or newer. At boot the saved plan finishes before
Wi-Fi, HTTP and MQTT start.
See [Restore on boot](docs/restore-on-boot.md).

## Local firmware update (21.1–21.2)

Firmware 1.4.0 adds flash diagnostics and an authenticated, time-limited local
ArduinoOTA window. MQTT/TLS is suspended during the window and reconnects
after cancel, timeout or failure. Configure a separate OTA password before
the first USB upload. Normal USB uploads still use the d1 environment.
Firmware 1.5.0 also supports uploading a firmware BIN from the authenticated local web page, with CRC32 and size validation, without the PlatformIO callback port.
See [Local OTA guide](docs/ota.md) for setup and testing.

[Remote OTA download test (21.4.1)](docs/ota-probe.md)
