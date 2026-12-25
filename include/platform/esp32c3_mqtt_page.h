#pragma once
#include <Arduino.h>
static const char C3_MQTT_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-C3 MQTT settings</title><link rel="icon" href="data:,">
<link rel="stylesheet" href="/style.css">
<style>
:root{color-scheme:dark}.remote{max-width:560px;text-align:left}
a{color:#93c5fd}h1{margin:16px 0}label{display:block;margin:14px 0;color:#d1d5db;font-size:14px}
input:not([type=checkbox]),textarea{display:block;width:100%;margin-top:6px;padding:10px;background:#111827;color:white;border:1px solid #4b5563;border-radius:8px;font:inherit}
textarea{resize:vertical;min-height:96px}
input:focus,textarea:focus{outline:2px solid #93c5fd}
.note{color:#9ca3af;font-size:14px;line-height:1.5}
#status{white-space:pre-wrap;overflow-wrap:anywhere;min-height:1em}
#save{background:#2563eb;margin-top:16px}
#message{overflow-wrap:anywhere}
</style></head><body><main class="remote">
<a href="/settings">Back to controller details</a>
<h1>MQTT settings</h1>
<p class="mqtt-status" id="mqtt-status" role="status">MQTT: Checking...</p>
<p class="note">Provision a NEW device in IR Remote Server. Never import the ESP8266 device credentials here. Use only on a trusted LAN: HTTP is not encrypted. TLS is required for MQTT.</p>
<form id="form">
<section><label>Import server JSON<textarea id="import" autocomplete="off" spellcheck="false" placeholder="Paste the new device configuration"></textarea></label>
<button type="button" id="importBtn" disabled>Import JSON</button></section>
<label><input id="enabled" type="checkbox"> Enable MQTT</label>
<label>Host<input id="host" required maxlength="253"></label>
<label>Port<input id="port" type="number" min="1" max="65535" required></label>
<label>Username<input id="username" maxlength="128" autocomplete="off"></label>
<label>Password<input id="password" type="password" maxlength="256" autocomplete="new-password" placeholder="Leave blank to keep password for the same device"></label>
<label>Client ID<input id="client_id" maxlength="128"></label>
<label>Topic prefix<input id="topic_prefix" maxlength="256"></label>
<button type="submit" id="save" disabled>Save settings</button>
</form><p id="message" role="status"></p></main>
<script>
const el=id=>document.getElementById(id);
const fields=['host','port','username','client_id','topic_prefix'];
let saving=false, loaded=false;
function message(text,ok){el('message').textContent=text;el('message').style.color=ok?'#4ade80':'#fca5a5';}
function fill(c){for(const k of fields)el(k).value=c[k]??'';el('enabled').checked=c.enabled===true;el('password').value='';}
async function load(){
 const r=await fetch('/api/settings/mqtt',{cache:'no-store'});
 if(!r.ok)throw Error('Load failed: '+r.status);
 fill(await r.json());loaded=true;el('save').disabled=false;el('importBtn').disabled=false;
}
el('importBtn').onclick=()=>{
 try{
  const c=JSON.parse(el('import').value);
  if(c.tls!==true||!fields.every(k=>Object.hasOwn(c,k))||typeof c.password!=='string'||!c.password)throw Error('Invalid server JSON');
  fill({...c,enabled:true});el('password').value=c.password;el('import').value='';message('Imported. Save to apply.',true);
 }catch(e){message(e.message,false);}
};
el('form').onsubmit=async e=>{
 e.preventDefault();if(!loaded||saving)return;saving=true;el('save').disabled=true;el('importBtn').disabled=true;
 try{
  const c={enabled:el('enabled').checked,tls:true,password:el('password').value};
  for(const k of fields)c[k]=el(k).value;c.port=Number(c.port);
  const r=await fetch('/api/settings/mqtt',{method:'POST',headers:{'Content-Type':'application/json','X-Settings-Request':'1'},body:JSON.stringify(c)});
  if(!r.ok)throw Error(await r.text());
  await load();message('Settings saved.',true);
 }catch(e){message(e.message,false);}
 finally{saving=false;el('save').disabled=!loaded;el('importBtn').disabled=!loaded;}
};
async function poll(){
 try{
  if(!document.hidden&&!saving){
   const response=await fetch('/api/mqtt/status',{cache:'no-store'});
   if(!response.ok)throw Error('HTTP '+response.status);
   const data=await response.json();el('mqtt-status').dataset.state=data.status;el('mqtt-status').textContent='MQTT: '+data.status.replace(/_/g,' ');
  }
 }catch(e){el('mqtt-status').dataset.state='unreachable';el('mqtt-status').textContent='MQTT: Controller unreachable';}
 finally{setTimeout(poll,5000);}
}
load().catch(e=>message(e.message,false)).finally(poll);
</script></body></html>)HTML";
