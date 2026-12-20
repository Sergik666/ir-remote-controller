#pragma once
#include <Arduino.h>
static const char OTA_PAGE[] PROGMEM = R"OTA(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<link rel="icon" href="data:,"><title>Firmware / OTA</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#f1f5f9;color:#172033;font:15px system-ui,sans-serif}main{max-width:720px;margin:auto;padding:28px 18px}a{color:#2563eb;text-decoration:none}h1{font-size:28px}h2{font-size:18px;margin:0 0 16px}.card{background:white;border:1px solid #dce4ed;border-radius:14px;padding:20px;margin:14px 0}.notice{background:#fff7e6;border:1px solid #f4d49b;border-radius:10px;padding:14px;font-size:14px}dl{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin:0}dt{color:#58677a}dd{margin:0;text-align:right;overflow-wrap:anywhere}button{font:600 14px system-ui;border:1px solid #cbd5e1;border-radius:9px;padding:12px;background:#fff;color:#172033;cursor:pointer}button:disabled{opacity:.5;cursor:default}#arm{background:#2563eb;color:white;border-color:#2563eb}.actions{display:flex;gap:8px;flex-wrap:wrap}#message{white-space:pre-wrap;color:#9a3412}#state{font-weight:600}small{color:#58677a}
</style></head><body><main><a href="/settings">&larr; MQTT settings</a><h1>Firmware / OTA</h1>
<div class="notice">Trusted local network only. OTA uses password authentication, not encrypted transfer or a signed firmware policy. Do not forward port 8266. Keep power connected during upload.</div>
<section class="card"><h2>Flash diagnostics</h2><dl>
<dt>Firmware</dt><dd id="firmware">—</dd><dt>Physical flash</dt><dd id="flash_real">—</dd><dt>Configured flash</dt><dd id="flash_configured">—</dd><dt>Running sketch</dt><dd id="sketch_size">—</dd><dt>Free OTA space</dt><dd id="ota_free">—</dd><dt>Free heap</dt><dd id="free_heap">—</dd><dt>Largest heap block</dt><dd id="max_block">—</dd><dt>OTA space check</dt><dd id="flash_ready">—</dd></dl></section>
<section class="card"><h2>Local firmware update</h2><p id="state" role="status">Loading...</p><p id="remaining"></p>
<p>Build the <b>d1_ota</b> environment first. Open the update window, then upload firmware from PlatformIO using the controller IP and OTA password. MQTT and IR control are unavailable while the window is open.</p>
<p><small>Only firmware; never upload a filesystem image. The window closes after 180 seconds if no transfer starts. The running firmware is restarted on a successful transfer.</small></p>
<div class="actions"><button id="arm" disabled>Open OTA window</button><button id="cancel" disabled>Cancel</button><button id="refresh">Refresh status</button></div><p id="message" role="alert"></p></section>
</main><script>
const el=id=>document.getElementById(id);
const names={idle:'Closed',password_not_configured:'OTA password not configured',preparing:'Preparing',waiting_upload:'Ready for upload',uploading:'Uploading',complete:'Complete; rebooting',expired:'Window expired',cancelled:'Cancelled',wifi_lost:'Wi-Fi disconnected',mqtt_busy:'MQTT busy',insufficient_heap:'Not enough free heap',filesystem_rejected:'Filesystem update rejected',upload_error:'Upload failed'};
let busy=false, timer, status;
const bytes=n=>n.toLocaleString()+' B';
function render(s){status=s;el('firmware').textContent=s.firmware;
for(const k of ['flash_real','flash_configured','sketch_size','ota_free','free_heap','max_block'])el(k).textContent=bytes(s[k]);
el('flash_ready').textContent=s.flash_ready?'Pass (current size)':'Insufficient or incompatible';
el('state').textContent=names[s.state]||s.state;
el('remaining').textContent=s.active?'Time to start: '+s.remaining_s+' s':'';
controls();}
function controls(){el('arm').disabled=busy||!status||!status.configured||!status.flash_ready||status.active;el('cancel').disabled=busy||!status||!status.active;el('refresh').disabled=busy;}
async function run(action){if(busy)return;busy=true;clearTimeout(timer);controls();try{
if(action){const r=await fetch('/api/settings/ota/'+action,{method:'POST',headers:{'Content-Type':'application/json','X-Settings-Request':'1'},body:'{}'});if(!r.ok)throw Error(await r.text());}
const abort=new AbortController();const timeout=setTimeout(()=>abort.abort(),5000);
try{const r=await fetch('/api/settings/ota',{cache:'no-store',signal:abort.signal});if(!r.ok)throw Error('Status: '+r.status);render(await r.json());el('message').textContent='';}finally{clearTimeout(timeout);}
}catch(e){status=null;el('message').textContent='Unable to confirm status: '+e.message+'. If uploading, wait for the controller to return.';}finally{busy=false;controls();if(!document.hidden && status && status.active)timer=setTimeout(()=>run(),2500);}}
el('arm').onclick=()=>{if(confirm('Pause MQTT and open OTA for 3 minutes?'))run('arm');};
el('cancel').onclick=()=>run('cancel');el('refresh').onclick=()=>run();
document.addEventListener('visibilitychange',()=>{clearTimeout(timer);if(!document.hidden)run();});run();
</script></body></html>)OTA";
