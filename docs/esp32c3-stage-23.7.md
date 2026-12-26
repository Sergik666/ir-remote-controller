# Stage 23.7: MQTT OTA on ESP32-C3

Requires the matching server stage 23.7 patch. Only the stable ESP32-C3
environment changes; D1 stays at 1.8.2, stable C3 starts at 1.8.5.
No partition table/FS update, MQTT credentials remain in /config-c3.json.
The existing MQTT TLS connection, 240-byte blocks, four-block checkpoints,
30-second idle timeout and two-phase SHA-256 protocol are unchanged.
C3 uses mbedTLS SHA-256 and the Arduino ESP32 updater for the inactive app
partition. Read-only probe does not use Update. Install verifies chip ID 5
and application descriptor magic before writing, checks actual partition
size and heap, and aborts on disconnect, timeout, bad digest or failed write.
Only the final commit writes the withheld byte and changes the boot partition.
Local IR commands, local OTA and MQTT config changes are reserved during
remote OTA. Keep USB recovery available. No signatures or automatic rollback.

## VS Code and cloud test
1. Apply the controller patch. Select esp32c3_stable, Build only. Install
   the resulting 1.8.5 firmware.bin over the already tested local browser OTA
   (or USB Upload to COM8). No Upload Filesystem Image.
2. Confirm stage 23.7, firmware 1.8.5, MQTT online, LittleFS mounted and IR works.
3. Apply/deploy server stage 23.7 (backend AND frontend; nginx upload limit).
   Check existing D1 online and firmware catalog unchanged.
4. Change only the C3 version in include/firmware_version.h to 1.8.6.
   Build only. Upload .pio/build/esp32c3_stable/firmware.bin to the cloud
   firmware library with target ESP32-C3 SuperMini and version 1.8.6.
5. From the C3 diagnostics, select that release and Test download.
   Confirm SHA-256 verified, no reboot, C3 still running 1.8.5.
6. Select Install firmware; confirm user action. Controller stages the image,
   verifies digest and activates on explicit commit. Check serial logs and
   server new_version_ping_verified, running alternate app partition, C3
   version 1.8.6, WiFi/MQTT and filesystem ready. Run ping and IR tests.
   If failure/unknown outcome, do not automatically retry; check device and
   wait at least 30 seconds for incomplete session expiry.
7. Keep D1 firmware binaries separate. Only trusted application BINs.
   Never upload bootloader.bin, partitions.bin, littlefs.bin or merged BINs.
   Firmware may embed credentials; keep catalog administrator-only.

## Host tests
```sh
g++ -std=c++11 -Wno-deprecated-declarations -DIR_REMOTE_C3_REMOTE_OTA=1 -Itools/c3_remote_ota_test/stubs -Itools/c3_ota_test/stubs -Itools/ota_test/stubs -Iinclude src/services/mqtt_ota_probe.cpp src/platform/esp32c3_mqtt_ota_writer.cpp tools/c3_remote_ota_test/test.cpp -lcrypto -o /tmp/c3-remote-ota-test
/tmp/c3-remote-ota-test
python tools/c3_mqtt_test/check_port.py
```
Host tests model protocol and Update lifecycle; real PlatformIO build and real
hardware testing are still required.
