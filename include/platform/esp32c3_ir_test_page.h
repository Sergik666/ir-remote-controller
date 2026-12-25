#pragma once
#include <Arduino.h>

// Standalone diagnostic page; does not require uploading LittleFS.
static const char C3_IR_TEST_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-C3 IR test</title>
<link rel="icon" href="data:,">
<style>
body{margin:0;background:#eef2f6;font:16px system-ui,sans-serif;color:#173047}
main{max-width:480px;margin:24px auto;padding:24px;background:#fff;border-radius:16px;box-sizing:border-box}
h1{font-size:25px;margin:0 0 8px}h2{font-size:16px;margin:24px 0 10px}
p{line-height:1.5}.muted{color:#546574;font-size:14px}
#buttons{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
button{min-height:48px;border:0;border-radius:8px;background:#2457b9;color:#fff;font:inherit;cursor:pointer}
button[data-command=on]{background:#21844f}button[data-command=off]{background:#b83c43}
button:disabled{opacity:.5;cursor:wait}#status{padding:12px;background:#f0f4f8;border-radius:8px}
a{color:#2457b9} @media(max-width:520px){main{margin:12px}}
</style></head>
<body><main>
<h1>ESP32-C3 IR test</h1>
<p class="muted">Stage 23.3 &middot; GPIO4 &middot; NEC 32-bit</p>
<p id="status" role="status" aria-live="polite">Loading commands...</p>
<div id="buttons"></div>
<p class="muted">A successful request confirms transmission was requested, not the appliance state. MQTT and OTA are disabled.</p>
<a href="/api/status">Controller diagnostics</a>
</main><script>
const statusNode=document.getElementById('status');
const buttons=document.getElementById('buttons');
async function send(command){
  const all=buttons.querySelectorAll('button');
  all.forEach(b=>b.disabled=true);
  statusNode.textContent='Sending: '+command;
  try{
    const response=await fetch('/api/send/'+encodeURIComponent(command),{
      method:'POST',headers:{'X-IR-Test-Request':'1'}});
    if(!response.ok)throw Error('HTTP '+response.status);
    const data=await response.json();
    if(data.success!==true)throw Error('Unexpected response');
    statusNode.textContent='Sent: '+command;
  }catch(e){statusNode.textContent='Send failed: '+e.message;}
  finally{all.forEach(b=>b.disabled=false);}
}
(async()=>{
  try{
    const response=await fetch('/api/commands',{cache:'no-store'});
    if(!response.ok)throw Error('HTTP '+response.status);
    const commands=await response.json();
    if(!Array.isArray(commands))throw Error('Invalid command list');
    for(const command of commands){
      const button=document.createElement('button');
      button.dataset.command=command;
      button.textContent=command.replace(/_/g,' ');
      button.addEventListener('click',()=>send(command));
      buttons.append(button);
    }
    statusNode.textContent='Ready - select a command';
  }catch(e){statusNode.textContent='Cannot load commands: '+e.message;}
})();
</script></body></html>)HTML";
