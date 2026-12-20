# Stage 21.1: local OTA (firmware 1.4.0)

Only firmware OTA via the trusted LAN is supported in this stage. Cloud updates,
cryptographic signature verification and rollback are not implemented.
ArduinoOTA uses password authentication and an image integrity check, not TLS
or a firmware authenticity policy. Never forward port 8266 to the internet.

## First installation (USB)

Copy `include/ota_config.example.h` to `include/ota_config.h`, choose a
unique password of at least 16 characters (plain ASCII alphanumeric is easiest
for the Windows command line). Do not commit this file. Without it the firmware
still builds, but OTA cannot be opened. The existing settings login must be
configured independently. Build/upload the **d1** environment via USB.
Do not upload the filesystem or change the board/flash layout.

At boot the serial log prints `FLASH firmware=... real=... configured=...
sketch=... ota_free=... heap=... max_block=...`. The local authenticated
`/settings/ota` page displays these values in bytes. Free OTA space is the
space reported by the core; compare the size of the actual new firmware.bin
with it. The current-size precheck is conservative; the core validates the
incoming image size again.

## First OTA test (Windows CMD)

From the project folder, build **before** opening the window:

```cmd
"%USERPROFILE%\.platformio\penv\Scripts\platformio.exe" run -e d1_ota
```

Open `http://192.168.50.9/settings/ota` (use the actual IP if different),
log in with the controller settings credentials and click **Open OTA window**.
Wait for **Ready for upload**. MQTT is temporarily offline and local IR/settings
writes are blocked. The listener closes on timeout (180 seconds to initiate),
cancellation, observed Wi-Fi loss or reported OTA error. The core's transfer
routine blocks during the actual upload; the HTTP page may be unavailable then.
Do not open a window while running a remote sequence or diagnostic test.

In CMD, substitute your actual OTA password; don't paste the command containing
the real password in logs or commit it. The uploader flags can be visible in
local process listings and build output.

```cmd
set "PLATFORMIO_UPLOAD_FLAGS=--auth=YOUR_OTA_PASSWORD"
"%USERPROFILE%\.platformio\penv\Scripts\platformio.exe" run -e d1_ota -t upload --upload-port 192.168.50.9
set "PLATFORMIO_UPLOAD_FLAGS="
```

The PC and controller must be reachable in both directions. Permit the
PlatformIO uploader on the private Windows firewall network if asked; do not
turn off the firewall. USB upload remains available via the d1 environment.

After success the controller reboots and runs the saved restore plan before
network startup, just like a manual reboot. LittleFS and MQTT credentials
should be unchanged. The operation stops normal IR control temporarily; use
a stable power source. A failed upload before bootloader installation normally
leaves the old firmware; a power loss during installation or a bad new program
can require USB recovery. This is not an A/B rollback system.

## Verification checklist

- Read actual flash, free OTA bytes and heap in serial output / page.
- Arm, verify MQTT offline and increased heap; cancel, verify MQTT reconnects.
- Arm, wait 180 s without upload, verify expiry and MQTT reconnect.
- Try wrong OTA password, verify rejection and reconnect.
- Upload only `firmware.bin` using d1_ota with correct password.
- Confirm software reboot, boot restore before Wi-Fi, MQTT reconnect and
  working user remote; verify saved settings/plan and that OTA is closed.
- For an unambiguous changed binary test, change FIRMWARE_VERSION in
  include/firmware_version.h to 1.4.1 locally before compiling d1_ota.
  Keep the first known-good USB build available for recovery.

Never run `uploadfs` in the OTA environment. The firmware rejects a filesystem
command in the ArduinoOTA start callback (before data writes).

## Host-side state tests

From the source directory on a host with g++:

```sh
g++ -std=c++17 -Itools/ota_test/stubs -Iinclude src/services/ota_service.cpp tools/ota_test/test_ota.cpp -o ota-test
./ota-test
```

This runs the actual OTA service state machine against mock ArduinoOTA, Wi-Fi,
Updater and MQTT interfaces. It does not exercise the actual ESP8266 bootloader
or Wi-Fi transfer. The test-only password is not included in firmware builds.
