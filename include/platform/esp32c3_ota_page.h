#pragma once
#include <Arduino.h>
static const char C3_OTA_PAGE[] PROGMEM = R"OTA(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<link rel="icon" href="data:,"><title>Firmware / OTA</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#f1f5f9;color:#172033;font:15px system-ui,sans-serif}main{max-width:720px;margin:auto;padding:28px 18px}a{color:#2563eb;text-decoration:none}h1{font-size:28px}h2{font-size:18px;margin:0 0 16px}.card{background:white;border:1px solid #dce4ed;border-radius:14px;padding:20px;margin:14px 0}.notice{background:#fff7e6;border:1px solid #f4d49b;border-radius:10px;padding:14px;font-size:14px}dl{display:grid;grid-template-columns:1fr 1fr;gap:12px;margin:0}dt{color:#58677a}dd{margin:0;text-align:right;overflow-wrap:anywhere}button{font:600 14px system-ui;border:1px solid #cbd5e1;border-radius:9px;padding:12px;background:#fff;color:#172033;cursor:pointer}button:disabled{opacity:.5;cursor:default}#arm,#webUpdate{background:#2563eb;color:white;border-color:#2563eb}.actions{display:flex;gap:8px;flex-wrap:wrap}#message{white-space:pre-wrap;color:#9a3412}#state{font-weight:600}small{color:#58677a}input[type=file]{display:block;width:100%;padding:12px 0}progress{width:100%;height:16px;margin:10px 0}#webMessage{white-space:pre-wrap}
@media(prefers-color-scheme:dark){body{background:#111827;color:#f3f4f6}section.card{background:#1f2937;color:#f3f4f6;border-color:#374151}a{color:#93c5fd}dt,small{color:#9ca3af}.notice{background:#422d12;color:#fcd68b;border-color:#765725}input{color:#e5e7eb}}
</style></head><body><main><a href="/settings">&larr; Controller details</a><h1>Firmware / OTA</h1>
<div class="notice">Trusted local network only. OTA requires authentication but does not encrypt transfers or verify firmware signatures. Do not expose this page to the Internet. No automatic rollback. Keep power connected during upload.</div>
<section class="card"><h2>Flash diagnostics</h2><dl>
<dt>Firmware</dt><dd id="firmware">—</dd><dt>Physical flash</dt><dd id="flash_real">—</dd><dt>Configured flash</dt><dd id="flash_configured">—</dd><dt>Running partition</dt><dd id="running_partition">—</dd><dt>Next OTA partition</dt><dd id="next_partition">—</dd><dt>Running sketch</dt><dd id="sketch_size">—</dd><dt>Free OTA space</dt><dd id="ota_free">—</dd><dt>Free heap</dt><dd id="free_heap">—</dd><dt>Largest heap block</dt><dd id="max_block">—</dd><dt>OTA space check</dt><dd id="flash_ready">—</dd></dl></section>
<section class="card"><h2>Update status</h2><p id="state" role="status">Loading...</p><p id="remaining"></p>
<p>Build <b>esp32c3_stable</b> in PlatformIO, then select the application BIN below. MQTT and IR control are unavailable while the window is open.</p>
<p><small>Only firmware; never upload a filesystem image. The window closes after 180 seconds if no transfer starts. The running firmware is restarted on a successful transfer.</small></p>
<div class="actions"><button id="cancel" disabled>Cancel</button><button id="refresh">Refresh status</button></div><p id="message" role="alert"></p></section>
<section class="card"><h2>Browser firmware update</h2>
<p>Select the <b>firmware.bin</b> built for this controller (<b>esp32c3_stable</b>). Never select a bootloader, partitions, merged image or filesystem image.</p>
<input id="file" type="file" accept=".bin,application/octet-stream"><p id="fileInfo"></p>
<button id="webUpdate" disabled>Upload firmware</button>
<progress id="progress" max="100" value="0" hidden></progress>
<p id="webMessage" role="status"></p>
<small>MQTT and IR control pause during the update. After validation the controller reboots automatically. Keep stable power and do not close this page during transfer.</small></section>
</main><script>
const el=id=>document.getElementById(id);
const names={remote_ota_busy:'Remote MQTT OTA in progress',idle:'Closed',password_not_configured:'OTA password not configured',preparing:'Preparing',waiting_upload:'Ready for upload',waiting_web_upload:'Ready for browser upload',invalid_image:'Invalid firmware or checksum',upload_interrupted:'Upload interrupted',uploading:'Uploading',complete:'Complete; rebooting',expired:'Window expired',cancelled:'Cancelled',wifi_lost:'Wi-Fi disconnected',mqtt_busy:'MQTT busy',insufficient_heap:'Not enough free heap',filesystem_rejected:'Filesystem update rejected',upload_error:'Upload failed'};
let busy=false, timer, status;
const bytes=n=>n.toLocaleString()+' B';
function render(s){status=s;el('firmware').textContent=s.firmware;el('running_partition').textContent=s.running_partition;el('next_partition').textContent=s.next_partition;
for(const k of ['flash_real','flash_configured','sketch_size','ota_free','free_heap','max_block'])el(k).textContent=bytes(s[k]);
el('flash_ready').textContent=s.flash_ready?'Pass (current size)':'Insufficient or incompatible';
el('state').textContent=names[s.state]||s.state;
el('remaining').textContent=s.active?'Time to start: '+s.remaining_s+' s':'';
controls();}
function controls(){el('cancel').disabled=busy||!status||!status.active||status.state==='remote_ota_busy';el('refresh').disabled=busy;el('file').disabled=busy;
const f=el('file').files[0];el('webUpdate').disabled=busy||!status||!status.flash_ready||status.active||!f||!f.name.endsWith('.bin')||f.size<4096||f.size>status.ota_free;}
async function run(action){if(busy)return;busy=true;clearTimeout(timer);controls();try{
if(action){const r=await fetch('/api/settings/ota/'+action,{method:'POST',headers:{'Content-Type':'application/json','X-Settings-Request':'1'},body:'{}'});if(!r.ok)throw Error(await r.text());}
const abort=new AbortController();const timeout=setTimeout(()=>abort.abort(),5000);
try{const r=await fetch('/api/settings/ota',{cache:'no-store',signal:abort.signal});if(!r.ok)throw Error('Status: '+r.status);render(await r.json());el('message').textContent='';}finally{clearTimeout(timeout);}
}catch(e){status=null;el('message').textContent='Unable to confirm status: '+e.message+'. If uploading, wait for the controller to return.';}finally{busy=false;controls();if(!document.hidden && status && status.active)timer=setTimeout(()=>run(),2500);}}
async function request(url,options={}){
const abort=new AbortController(), t=setTimeout(()=>abort.abort(),10000);
try{const r=await fetch(url,{...options,signal:abort.signal,cache:'no-store'});if(!r.ok)throw Error(await r.text());return await r.json();}finally{clearTimeout(t);}}
function crc32(buffer){let crc=0xffffffff;for(const byte of new Uint8Array(buffer)){crc^=byte;for(let i=0;i<8;i++)crc=(crc>>>1)^(0xedb88320&-(crc&1));}return ((crc^0xffffffff)>>>0).toString(16).padStart(8,'0');}
function upload(file,crc){return new Promise((resolve,reject)=>{
const xhr=new XMLHttpRequest();xhr.open('POST','/api/settings/ota/web/upload');
xhr.timeout=320000;xhr.setRequestHeader('X-Settings-Request','1');xhr.setRequestHeader('X-Firmware-Size',String(file.size));xhr.setRequestHeader('X-Firmware-CRC32',crc);
xhr.upload.onprogress=e=>{if(e.lengthComputable){el('progress').value=Math.floor(e.loaded*100/e.total);el('webMessage').textContent='Uploading '+el('progress').value+'%';}};
xhr.upload.onload=()=>{el('webMessage').textContent='Transfer sent; waiting for controller validation...';};
xhr.onload=()=>{if(xhr.status===200){try{if(JSON.parse(xhr.responseText).success===true){resolve();return;}}catch(e){}}reject(Error('Upload rejected: '+xhr.status));};
xhr.onerror=xhr.ontimeout=xhr.onabort=()=>reject(Error('Connection lost or timed out'));
const form=new FormData();form.append('firmware',file);xhr.send(form);
});}
el('file').onchange=()=>{const f=el('file').files[0];el('fileInfo').textContent=f?bytes(f.size):'';el('webMessage').textContent='';controls();};
el('webUpdate').onclick=async()=>{
if(busy||el('webUpdate').disabled||!confirm('Pause MQTT, upload firmware and restart the controller?'))return;
const file=el('file').files[0];busy=true;clearTimeout(timer);controls();el('progress').hidden=false;el('progress').value=0;
try{
el('webMessage').textContent='Checking file...';
const buffer=await file.arrayBuffer();const b=new Uint8Array(buffer);if(b[0]!==0xe9||b[12]!==5||b[13]!==0||b[32]!==0x32||b[33]!==0x54||b[34]!==0xcd||b[35]!==0xab)throw Error('Not an ESP32-C3 application image');
const crc=crc32(buffer);
await request('/api/settings/ota/web/arm',{method:'POST',headers:{'Content-Type':'application/json','X-Settings-Request':'1'},body:'{}'});
el('webMessage').textContent='Waiting for update window...';
let ready=false;
for(let i=0;i<15;i++){await new Promise(r=>setTimeout(r,1000));const s=await request('/api/settings/ota');render(s);if(s.state==='waiting_web_upload'){ready=true;break;}if(s.state!=='preparing')throw Error(names[s.state]||s.state);}
if(!ready)throw Error('Update window did not become ready');
await upload(file,crc);
el('progress').value=100;el('webMessage').textContent='Firmware accepted; restarting. Wait for the controller to return, then refresh to confirm the new version.';
el('state').textContent='Restarting';status=null;
}catch(e){el('webMessage').textContent=e.message+'. Refresh status before retrying. If restarting, wait for the controller to return.';status=null;}
finally{busy=false;controls();}
};

el('cancel').onclick=()=>run('cancel');el('refresh').onclick=()=>run();
document.addEventListener('visibilitychange',()=>{clearTimeout(timer);if(!document.hidden)run();});run();
</script></body></html>)OTA";
