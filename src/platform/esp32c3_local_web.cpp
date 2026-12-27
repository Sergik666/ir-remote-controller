#if defined(IR_REMOTE_C3_STAGE) && defined(IR_REMOTE_C3_IR_ENABLED)
#include "platform/esp32c3_local_web.h"
#include "platform/esp32c3_ir_test_page.h"
#include "ir_commands.h"
#include "web_assets.generated.h"

namespace {
const char SETTINGS_PAGE_C3[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-C3 controller details</title><link rel="icon" href="data:,">
<link rel="stylesheet" href="/style.css">
<style>
.remote{text-align:left;max-width:400px}a{color:#93c5fd}
dt{color:#9ca3af;font-size:13px;margin-top:12px}dd{margin:4px 0;overflow-wrap:anywhere}
.note{color:#9ca3af;line-height:1.5;font-size:14px}
</style></head>
<body><main class="remote"><a href="/">Back to remote</a>
<h2 style="color:white;font-size:22px">Controller details</h2>
<p class="note" id="stage-note">Read-only diagnostics.</p>
<dl id="details" aria-live="polite"><dt>Status</dt><dd>Loading...</dd></dl>
<p id="restore-link" hidden><a href="/settings/restore">Restore on boot</a></p>
<p id="ota-link" hidden><a href="/settings/ota">Firmware / OTA</a></p>
<p id="mqtt-link" hidden><a href="/settings/mqtt">MQTT settings</a></p>
<p><a href="/api/status">Raw diagnostics (JSON)</a></p>
<p><a href="/ir-test">IR test</a></p>
</main>
<script>
(async()=>{
 const details=document.getElementById('details');
 try{
  const response=await fetch('/api/status',{cache:'no-store'});
  if(!response.ok)throw Error('HTTP '+response.status);
  const d=await response.json();
  document.getElementById('mqtt-link').hidden=!d.mqtt_supported;
  document.getElementById('restore-link').hidden=!d.restore_supported;
  document.getElementById('stage-note').textContent=d.restore_supported?'Read-only diagnostics. Restore settings are available below.':'Read-only diagnostics. Boot restore is not available on this stage.';
  document.getElementById('ota-link').hidden=!d.ota_enabled;
  const fields=[
   ['Hardware',d.hardware],['Stage',d.stage],['Firmware',d.base_firmware],
   ['IP address',d.ip_address],['Wi-Fi signal',d.wifi_rssi+' dBm'],
   ['Free heap',d.free_heap+' B'],['LittleFS',d.littlefs_ready?'Ready':'Unavailable'],
   ['IR transmitter','GPIO'+d.ir_send_gpio],['MQTT',d.mqtt_status??'disabled'],['Uptime',d.uptime+' s']
  ];
  if(d.restore_supported)fields.push(['Restore on boot',d.restore_enabled?'Enabled':'Disabled'],['Last boot',d.restore_boot_status]);
  details.replaceChildren();
  for(const [label,value] of fields){
   const dt=document.createElement('dt'),dd=document.createElement('dd');
   dt.textContent=label;dd.textContent=value;details.append(dt,dd);
  }
 }catch(e){details.textContent='Diagnostics unavailable: '+e.message;}
})();
</script></body></html>)HTML";

void sendPage(WebServer& server, const char* type, const char* content) {
    server.sendHeader("Cache-Control", "no-cache");
    server.sendHeader("X-Frame-Options", "DENY");
    server.send_P(200, type, content);
}
}

void registerC3LocalWeb(WebServer& server, IRService& ir
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    , OtaService& ota
#endif
) {
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    const char* headerKeys[] = {"X-IR-Test-Request", "X-Settings-Request", "Content-Type", "X-Firmware-Size", "X-Firmware-CRC32"};
    server.collectHeaders(headerKeys, 5);
#elif defined(IR_REMOTE_C3_MQTT_ENABLED)
    const char* headerKeys[] = {"X-IR-Test-Request", "X-Settings-Request", "Content-Type"};
    server.collectHeaders(headerKeys, 3);
#else
    const char* headerKeys[] = {"X-IR-Test-Request"};
    server.collectHeaders(headerKeys, 1);
#endif

    server.on("/", HTTP_GET, [&server]() {
        sendPage(server, "text/html; charset=utf-8", WEB_INDEX);
    });
    server.on("/style.css", HTTP_GET, [&server]() {
        sendPage(server, "text/css; charset=utf-8", WEB_STYLE);
    });
    server.on("/app.js", HTTP_GET, [&server]() {
        sendPage(server, "application/javascript; charset=utf-8", WEB_APP);
    });
    server.on("/settings", HTTP_GET, [&server]() {
        sendPage(server, "text/html; charset=utf-8", SETTINGS_PAGE_C3);
    });
    server.on("/ir-test", HTTP_GET, [&server]() {
        sendPage(server, "text/html; charset=utf-8", C3_IR_TEST_PAGE);
    });
    server.on("/favicon.ico", HTTP_GET, [&server]() {
        server.send(204, "text/plain", "");
    });
#if !defined(IR_REMOTE_C3_MQTT_ENABLED)
    server.on("/api/mqtt/status", HTTP_GET, [&server]() {
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", "{\"status\":\"disabled\"}");
    });
#endif
    server.on("/api/commands", HTTP_GET, [&server, &ir]() {
        server.send(200, "application/json", ir.commandsJson());
    });
    // Register exact routes from the same allowlist as IRService.
    // Valid button presses no longer go through the not-found handler.
    for (const auto& command : IR_COMMANDS) {
        const char* name = command.name; // static storage in IR_COMMANDS
        const String path = String("/api/send/") + name;
        server.on(path.c_str(), HTTP_POST, [&server, &ir, name
#if defined(IR_REMOTE_C3_LOCAL_OTA)
            , &ota
#endif
        ]() {
#if defined(IR_REMOTE_C3_LOCAL_OTA)
            if (ota.blocksControl()) {
                server.send(409, "application/json", "{\"error\":\"ota_busy\"}");
                return;
            }
#endif
            if (server.header("X-IR-Test-Request") != "1") {
                server.send(403, "application/json", "{\"error\":\"missing_test_header\"}");
                return;
            }
            if (ir.sendCommand(name)) {
                server.send(200, "application/json", "{\"success\":true}");
            } else {
                server.send(404, "application/json", "{\"error\":\"unknown_command\"}");
            }
        });
    }
    server.onNotFound([&server]() {
        server.send(404, "text/plain", "Not found");
    });
}
#endif
