# Stage 21.4.1 – remote OTA download test (1.6.0)

This is deliberately a read-only transport test. It never writes firmware to
flash, updates LittleFS, or restarts the controller. The next stage will add
installation only after the real HTTPS connection and heap are proven.

1. Copy include/remote_ota_config.example.h to include/remote_ota_config.h.
2. Set REMOTE_OTA_HOST to the hostname of the deployed HTTPS IR Remote web
   server (from its production APP_URL), without scheme, port or trailing path.
   This is NOT necessarily the MQTT broker hostname. For example, if APP_URL
   is https://ir.example.com, use ir.example.com. The example is not a real
   server. Empty host disables the capability. The local file is Git-ignored.
3. Build d1 or d1_ota and install 1.6.0 through the already tested browser OTA
   (or USB). Keep a known-good USB binary available. Do not upload filesystem.
4. Deploy the matching server patch 21.4.1 to HTTPS, with MQTT TLS enabled.
   Upload an existing known-good BIN to that server's Firmware library.
5. Open device Diagnostics > Remote OTA > Open test, select the release and
   click Test download. The device must be online and normal tests must be idle.

The existing MQTT connection acknowledges the command, then releases TLS.
The controller connects to the configured HTTPS hostname using the existing
ISRG Root X1 CA and validated system time. Redirects are disabled. The
one-time secret is an Authorization header, never a URL. The controller
requires HTTP 200, exact length, plain/uncompressed content, firmware magic
and expected SHA-256. Data are hashed in 512-byte chunks and discarded.
The MQTT connection is re-established and device info reports the unique
probe ID, result, and byte count. The firmware version remains 1.6.0.

Example serial log:
    OTA probe started id=... heap=... max_block=...
    OTA probe 10% heap=... max_block=...
    OTA probe 100% heap=... max_block=...
    OTA probe result=verified bytes=562848

The probe requires at least 24000 bytes free heap and a 17000-byte maximum
block after MQTT disconnect. The standard 16 KiB TLS receive buffer is not
reduced without MFLN support. Do not disable certificate verification if
the TLS connection fails; inspect server certificate chain (ISRG Root X1),
system time, DNS and actual heap. An HTTPS hostname using another CA requires
a reviewed trust-anchor configuration.

HTTP handling blocks during the probe; serial output remains available.
Result is in RAM and will disappear on reset. No retry is automatic.
The probe may fail on the actual ESP8266 due to RAM, TLS or server setup.
SHA-256 checks bytes, not firmware publisher authenticity. Final installation
and signed firmware are not implemented by this stage.

Host-side simulated HTTP/SHA test (requires OpenSSL headers and libcrypto):
    g++ -std=c++17 -Wno-deprecated-declarations -Itools/ota_probe_test/stubs -Iinclude src/services/ota_probe.cpp tools/ota_probe_test/test_probe.cpp -lcrypto -o ota-probe-test
    ./ota-probe-test
