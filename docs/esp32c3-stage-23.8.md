# Stage 23.8 — ESP32-C3 fast MQTT OTA (1.8.7)

ESP8266 stays at 1.8.2. ESP32-C3 advertises remote_ota_mqtt_fast_v1.
The server chooses the fast profile only for ESP32-C3 with grouped OTA
and this explicit capability. Older C3 firmware (including 1.8.6),
old servers and D1 use the original protocol.

| Parameter | Legacy grouped | C3 fast v1 |
|---|---:|---:|
| Raw bytes/block | 240 | 600 |
| Blocks/group | 4 | 16 |
| Pace after publish | 40 ms | 5 ms |
| Settle before group | 80 ms | 10 ms |

The fast begin frame adds eight lowercase hex digits for block size
after the SHA-256 digest (00000258). Legacy begin is unchanged.
The C3 receiver accepts 240 or 600, with fast groups only. G/Q frames
retain offsets, cumulative ACK, duplicate handling and bounded retry.
600 bytes encode into 800 Base64 bytes, with 42 bytes of G header;
a standard command topic plus conservative 9-byte MQTT overhead
results in 902 bytes, below the 1024-byte C3 MQTT packet buffer.
No change to SHA-256, explicit install commit or inactive-partition
writer. No automatic retry with a different protocol after job failure.

## VS Code validation

1. Update and rebuild the local server first. Firmware 1.8.6 remains
   compatible with the original profile.
2. Apply the controller archive, select esp32c3_stable, Build and
   USB Upload (or use the previously verified local browser OTA).
3. Keep Serial Monitor open; check stage 23.8, version 1.8.7, MQTT/FS.
4. Upload the new esp32c3_stable firmware.bin to the C3 firmware catalog.
   Test download on C3; expected Grouped · 16 × 600 B · Fast,
   Download verified and sha256_verified. No flash write or reboot.
5. Compare speed and retries with 1.8.6 baseline (1745 B/s test,
   1756 B/s installation). Hardware throughput is not yet measured.
6. Only after a successful dry run, build a distinct C3 version 1.8.8
   and explicitly install via MQTT. Verify boot, new version, ping, FS.
   Keep D1 unchanged. Do not issue simultaneous commands from prod and local.

Host C++ tests cover both profiles, malformed sizes, oversized frames,
gaps, duplicates, partial final block, SHA-256 and two-phase install.
Real PlatformIO build and hardware validation remain required.
