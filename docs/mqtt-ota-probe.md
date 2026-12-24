# Stage 21.5 — MQTT firmware transfer diagnostic (1.7.0)

Apply to the **stable 1.5.1** controller (041b15d7), not the failed HTTPS
1.6.x experiment. Keep existing local config and PlatformIO options.
No second TLS socket, no flash write, no filesystem changes, no restart.
Local ArduinoOTA and browser OTA remain unchanged.

The existing 512-byte MQTT client receives non-retained QoS 1 requests
on the normal command topic. Begin is !B + 32 hex request/job ID + 8
hexadecimal image length + 64 lowercase hexadecimal SHA-256. Each data
request is !D + 32 hex request ID + 32 hex job ID + 8 hex offset +
base64 of at most 240 bytes. Only one request is in flight. Replies use
the normal response topic. The controller streams SHA-256 and confirms
the last block only if the hash is correct. An incomplete session expires
after 30 seconds without progress; a disconnect discards it. No automatic
retransmission at the application level; the latest receipt is cached
to tolerate immediate QoS 1 duplicates. Remote commands are reserved
on the server during the test, and rejected on-device while active.
For a 562848-byte image, 2346 blocks may take many minutes.

Host protocol tests (Linux, libssl-dev):
g++ -std=c++11 -Wno-deprecated-declarations -Itools/mqtt_ota_probe_test/stubs -Iinclude src/services/mqtt_ota_probe.cpp tools/mqtt_ota_probe_test/test.cpp -lcrypto -o /tmp/test-mqtt-probe
/tmp/test-mqtt-probe

The OpenSSL shim is only for host tests; ESP8266 uses the existing BearSSL
SHA-256. Actual PlatformIO compile and device test are required.

## Stage 21.6 — grouped transfer (1.7.1)

The original !B / !D protocol stays supported. Firmware advertises
`remote_ota_mqtt_group` only when it supports grouped mode. The server uses
one group of up to eight 240-byte data blocks at a time, with a 10 ms
pacing interval between MQTT publishes. Group data is QoS 0, non-retained,
on the same command topic:

- !G + job ID (32 hex) + offset (8 hex) + base64 data.
- !Q + unique request ID (32 hex) + job ID (32 hex), QoS 1 and non-retained.
- The response to !Q is `ota_mqtt_group` and reports the cumulative
  contiguous bytes hashed by the controller. Only the correct final
  SHA-256 produces verified=true.

No extra firmware image or group-sized buffer is held on the controller.
Duplicate and out-of-order group frames are ignored; a partial ACK makes
the server resend from the first missing block. Requests and their exact
receipt snapshots are cached for immediate retry. Missing ACKs are retried
with the same request ID; a partial group is retried at most twice.
All state is volatile and expires after 30 seconds without accepted data.
No automatic resume across a broken MQTT connection, no flash writes.
The older server can still use single-block mode with this firmware.

Test on actual ESP8266: confirm stable idle connection, then use the
server's MQTT download test. It should show Grouped · 8 blocks and finish
with SHA-256 verified. Check heap before, during and after. Throughput is
network-dependent; host tests do not measure it.
