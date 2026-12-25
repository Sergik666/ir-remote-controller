#pragma once
#include <Arduino.h>

// Standalone diagnostic page; does not require uploading LittleFS.
static const char C3_IR_TEST_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-C3 IR test</title>
<link rel="icon" href="data:,">
<link rel="stylesheet" href="/style.css">
<style>
:root{color-scheme:dark}
.ir-test{max-width:480px;text-align:left}
.ir-test h1{margin:16px 0 8px}
.ir-test p{line-height:1.5}
.ir-test .muted{color:#9ca3af;font-size:14px}
#buttons{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.ir-test button{min-height:48px;font-size:16px}
.ir-test button[data-command=on]{background:#16a34a}
.ir-test button[data-command=off]{background:#dc2626}
.ir-test button[data-command=timer]{background:#2563eb}
.ir-test #status{padding:12px;background:#111827;color:#e5e7eb;border-radius:12px;margin:16px 0}
.ir-test a{color:#93c5fd}
.ir-test nav{display:flex;flex-wrap:wrap;gap:12px 20px;font-size:14px}
.ir-test a:focus-visible{outline:2px solid #93c5fd;outline-offset:3px}
</style></head>
<body><main class="remote ir-test">
<nav aria-label="Navigation"><a href="/">Back to remote</a><a href="/settings">Controller details</a></nav>
<h1>ESP32-C3 IR test</h1>
<p class="muted">GPIO4 &middot; NEC 32-bit</p>
<p id="status" role="status" aria-live="polite">Loading commands...</p>
<div id="buttons"></div>
<p class="muted">A successful request confirms transmission was requested, not the appliance state. This test uses local HTTP, not MQTT.</p>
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
