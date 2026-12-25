# ESP32-C3 stage 23.3: local IR transmission

Base firmware remains 1.8.2. Use the previously tested `esp32c3_stable`
PlatformIO environment (Espressif32 6.12.0, Arduino 2.0.17, COM8).
The original d1 environment and its IRService are unchanged. The experimental
esp32c3 environment still runs stage 23.2 without IR.

The stable environment adds IRremoteESP8266 2.9.0 and builds the shared IRService.
The library release notes describe an ESP32-C3 USB CDC build fix in 2.9.0.
C3 uses GPIO4 for IR TX; GPIO5 is reserved as a possible future RX pin.
There is no automatic transmission, restore, MQTT or OTA. Wi-Fi TX power
workaround and LittleFS mounting are unchanged.

## VS Code validation

1. Stop the COM8 monitor and select esp32c3_stable in PlatformIO.
2. Build, then Upload only after a successful build, then Monitor.
3. Check "C3 IR TX ready: GPIO4, NEC" and WiFi connected.
4. Check /api/status at the controller's current IP: stage 23.3,
   ir_enabled=true, ir_send_gpio=4, littlefs_ready=true.
5. Open /ir-test at the same IP; the 13 buttons use the existing command list.
6. After confirming the transmitter module's supply and signal requirements,
   connect its signal input to GPIO4 and ground to ESP32-C3 GND while unpowered.
   Supply the module according to its specification. ESP32-C3 GPIO is 3.3 V
   logic; never apply 5 V to it. Do not drive a bare LED directly without
   appropriate current limiting and driver circuitry.
7. Press a known button and verify the actual appliance responds. The serial log
   should contain "Sending: on" (or the selected command).

Do not upload a filesystem image again: the page is embedded and the existing
filesystem should be preserved. Do not upload to COM4. The test page is LAN-only
and is not authenticated. It uses POST with X-IR-Test-Request: 1; ordinary
cross-site form posts are rejected, but this is not access control.

## Host test

This test checks the shared service's exact NEC codes and allowlist using a mock
IRsend. It does not validate hardware waveform timing or physical transmission.

```sh
g++ -std=c++11 -Wall -Wextra -Werror -Itools/c3_ir_test/stubs -Iinclude src/services/ir_service.cpp tools/c3_ir_test/test.cpp -o /tmp/c3-ir-test
/tmp/c3-ir-test
```

Actual PlatformIO compilation and physical signal testing are required before
committing this stage as verified.
