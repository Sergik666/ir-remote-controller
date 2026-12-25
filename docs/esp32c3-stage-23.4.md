# Stage 23.4: shared local web remote on ESP32-C3

Build in the already tested `esp32c3_stable` environment, on COM8.
The firmware version remains 1.8.2 (base), while C3 diagnostics report stage 23.4.
The experimental esp32c3 environment remains diagnostic-only.

The existing common `data/index.html`, `data/style.css`, `data/app.js`
are embedded by the same pre-build script used for d1. The C3 local web
module serves them directly from flash; there is no filesystem upload.
The shared app.js sends a custom header for IR POST requests. The established
d1 firmware handler still accepts its usual requests; no d1 C++ code or
PlatformIO options are changed.

Routes:

- GET /: existing remote UI.
- GET /settings: C3 read-only controller details, not editable settings.
- GET /api/status: existing diagnostic JSON with stage 23.4 and local_web_enabled.
- GET /api/mqtt/status: reports disabled; no connection attempted.
- GET /ir-test: independent diagnostic remote retained.
- GET /api/commands: existing allowlist.
- POST /api/send/{name}: exact routes registered from IR_COMMANDS.
  Requires X-IR-Test-Request: 1; no GET-based transmission.
- GET /favicon.ico: 204 empty response.

The routes are registered before starting WebServer. A valid IR request no
longer goes through onNotFound, removing the misleading handler-not-found
log for ordinary commands. Unknown URLs still produce 404.

No boot restore, MQTT traffic, local OTA, remote OTA or automatic IR sending.
GPIO4, Wi-Fi TX workaround and LittleFS configuration remain unchanged.
Read-only diagnostics and local control are intended for a trusted LAN only;
the custom header is not authentication.

## Verify on the board

1. Stop COM8 monitor. Select esp32c3_stable in VS Code, Build, Upload, Monitor.
2. Do not use Upload Filesystem Image again.
3. Confirm stage 23.4 and HTTP local remote started.
4. Open the current IP (previously http://192.168.50.157/) and hard-refresh.
5. Check the familiar remote, MQTT: Disabled, and physically test the buttons.
6. Open the gear icon, confirm read-only details and navigate back.
7. Check /api/status, /ir-test, Wi-Fi and LittleFS readiness.
8. Confirm that valid IR commands print Sending: ... without the previous
   handler-not-found log. Unknown paths may still trigger that log.
9. Build d1 separately for regression coverage; do not upload to COM4.

## Host tests

Run `python tools/c3_web_test/run.py` (requires Python 3 and g++).
This generates the actual shared assets and tests the route module with
mock WebServer and IRsend. It checks all 13 routes, HTTP methods, missing
header rejection, unknown and unsupported operations, and MQTT disabled.
It does not substitute for the PlatformIO hardware build or browser test.

## Stage 23.4 UI polish

The diagnostic /ir-test now uses the same embedded dark stylesheet as the
main remote, plus scoped layout styles and links back to the remote and
controller details. No IR or network behavior changed. Rebuild and upload
the firmware; do not upload LittleFS. Hard-refresh /ir-test to see the change.
