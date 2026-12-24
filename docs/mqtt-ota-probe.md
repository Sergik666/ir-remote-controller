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

## Stage 21.7 — installation (firmware 1.8.0)

Requires an explicitly requested install job from a trusted MQTT TLS server.
Existing !B/!D/!G/!Q read-only test is unchanged. The new capability
`remote_ota_mqtt_install` adds !I (begin install, same payload as !B) and
!C (commit, same layout as !Q). Installation uses grouped frames only.

The firmware writer checks available sketch space, real flash size, updater
ownership, and conservative heap thresholds (3800 bytes free, 3000 bytes
largest block before beginning, 3200 free after allocation). It streams
uncompressed firmware to U_FLASH using the ESP8266 updater. One final byte
is held back until the full SHA-256 matches and a separate !C for the same
job is received. Before commit, cancellation uses Update.end(false) while
the updater is deliberately incomplete. A timeout (30 s without new data),
disconnect or mismatch cancels that session. No filesystem update or reset
is requested in the test mode. The existing local OTA reservation is
blocked while an install is in progress or staged.

After successful commit, the device attempts to publish its receipt before
restarting, even if that publication fails. A random per-boot identifier is
reported in info and pong, allowing the server to verify a new boot rather
than treating a stale retained version as success. Only trusted BINs with
matching version metadata should be used. There is no signed-firmware
policy or automatic boot rollback. Keep USB available, never interrupt power
during activation, and use a separate test version.

Host protocol tests (same command above) cover early/wrong-job commit,
duplicate blocks, SHA mismatch, expiry, write/finish rejection and success.
Hardware compilation and updater behavior must still be tested on D1.
