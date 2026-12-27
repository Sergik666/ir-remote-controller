#pragma once
#include <Arduino.h>
const char RESTORE_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="light"><title>Restore on boot</title><style>
*{box-sizing:border-box}body{margin:0;background:#f1f5f9;color:#172033;font:15px system-ui,sans-serif}main{max-width:680px;margin:auto;padding:24px 16px}a{color:#2563eb}h1{margin:16px 0}h2{font-size:17px;margin:0 0 12px}.card{background:white;border:1px solid #dce4ed;border-radius:14px;padding:18px;margin:14px 0}p{line-height:1.5}.muted{color:#64748b;font-size:13px}label{display:block;font-weight:600;font-size:13px;margin:10px 0}input:not([type=checkbox]){width:100%;padding:10px;border:1px solid #cbd5e1;border-radius:8px;font:inherit;display:block;margin-top:5px}input[type=checkbox]{margin-right:8px}button{font:600 14px system-ui;border:1px solid #cbd5e1;background:#fff;border-radius:8px;padding:10px 14px;color:#334155;cursor:pointer}button:disabled{opacity:.5;cursor:default}#save{background:#2563eb;color:white;border-color:#2563eb}#steps{display:grid;gap:8px}.step{display:grid;grid-template-columns:1fr 1fr auto;gap:8px;align-items:end;border-top:1px solid #e2e8f0;padding-top:8px}.step button{margin-bottom:10px}.actions{display:flex;gap:8px;flex-wrap:wrap;justify-content:flex-end}.notice{border:1px solid #f4d49b;background:#fff7e6;color:#805510;padding:12px;border-radius:8px}.status{padding:12px;background:#e2e8f0;border-radius:8px;white-space:pre-wrap;overflow-wrap:anywhere}.status:empty{display:none}#result[data-kind=error]{color:#991b1b;background:#fee2e2}#result[data-kind=ok]{color:#166534;background:#dcfce7}.step input{min-width:0}@media(max-width:380px){.step{grid-template-columns:1fr 1fr}.step button{grid-column:span 2}}
)HTML"
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
R"HTML(
:root{color-scheme:dark}body{background:#121827;color:#eef2f7}.card{background:#1c2836;border-color:#334155}.muted{color:#a4b2c5}a{color:#93c5fd}input:not([type=checkbox]),button{background:#263447;border-color:#46566b;color:#eef2f7}.step{border-top-color:#334155}.notice{background:#3b3222;border-color:#735a30;color:#fcd89a}.status{background:#121827;color:#e2e8f0}#result[data-kind=error]{background:#492c35;color:#fecdd3}#result[data-kind=ok]{background:#193e34;color:#86efac}
)HTML"
#endif
R"HTML(</style></head><body><main>
<a href="/settings">&larr; )HTML"
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
R"HTML(Controller details)HTML"
#else
R"HTML(MQTT settings)HTML"
#endif
R"HTML(</a><h1>Restore on boot</h1>
<p class="notice">The cloud user remote synchronizes its last successful action here. Enable restore here or in server diagnostics to replay the plan after power-up even without Wi-Fi. Diagnostic and local web IR commands do not change this plan. Refresh the page to load the latest saved steps.</p>
<section class="card"><h2>Last boot</h2><p id="boot" class="status">Loading…</p><button type="button" id="refresh">Refresh status</button></section>
<form id="form">
<section class="card"><h2>Boot plan</h2>
<label><input id="enabled" type="checkbox">Enable restore on boot</label>
<label>Boot wait (ms)<input id="bootDelay" type="number" required min="1000" max="30000" step="1" value="5000"></label>
<p class="muted">Wait before starting. Up to 8 NEC 32-bit steps, each with a delay before sending (0–5000 ms, up to 8000 ms across all steps). Save does not send IR.</p>
<div id="steps"></div><div class="actions"><button type="button" id="example">Load lights example</button><button type="button" id="add">Add step</button></div>
</section><div class="actions"><button id="save" type="submit" disabled>Save boot plan</button></div>
</form><p id="result" class="status" role="status"></p>
</main><script>
const el=id=>document.getElementById(id);
let loaded=false,busy=false,restoring=false;
function state(data){restoring=data.busy===true;el('boot').textContent='Boot: '+data.boot_status+'\nIR sent: '+data.steps_sent+'/'+data.boot_steps+'\nStorage: '+data.file_status;el('save').disabled=!loaded||busy||restoring||!data.storage_ready;}
function add(code='',delay=500){if(el('steps').children.length>=8)return;const row=document.createElement('div');row.className='step';row.innerHTML='<label>NEC HEX<input class="code" maxlength="8" required pattern="[0-9a-fA-F]{1,8}" placeholder="FFA25D"></label><label>Wait before (ms)<input class="delay" type="number" required min="0" max="5000" step="1"></label><button type="button">Remove</button>';row.querySelector('.code').value=code;row.querySelector('.delay').value=delay;row.querySelector('button').onclick=()=>{row.remove();updateAdd();};el('steps').append(row);updateAdd();}
function updateAdd(){el('add').disabled=el('steps').children.length>=8||busy;}
function show(message,kind){el('result').textContent=message;el('result').dataset.kind=kind;}
async function get(){const r=await fetch('/api/settings/restore',{cache:'no-store'});if(!r.ok)throw Error('HTTP '+r.status);return r.json();}
async function load(){try{const c=await get();el('enabled').checked=c.enabled;el('bootDelay').value=c.boot_delay_ms;el('steps').replaceChildren();for(const s of c.steps)add(s.code,s.delay_ms);loaded=true;state(c);}catch(e){show(e.message,'error');}}
el('add').onclick=()=>add('',el('steps').children.length?500:0);
el('example').onclick=()=>{el('steps').replaceChildren();add('FFA25D',0);add('FF7A85',500);add('FF10EF',500);add('FF10EF',500);el('bootDelay').value=5000;show('Example loaded. Enable restore and save when ready.','ok');};
el('refresh').onclick=async()=>{try{state(await get());}catch(e){show(e.message,'error');}};
el('form').onsubmit=async e=>{e.preventDefault();if(busy||restoring||!loaded)return;const steps=Array.from(el('steps').children,s=>({code:s.querySelector('.code').value,delay_ms:Number(s.querySelector('.delay').value)}));if((el('enabled').checked&&!steps.length)||steps.reduce((n,s)=>n+s.delay_ms,0)>8000){show('Enabled plans need at least one step; total step delay must not exceed 8000 ms.','error');return;}busy=true;el('save').disabled=true;updateAdd();try{const r=await fetch('/api/settings/restore',{method:'POST',headers:{'Content-Type':'application/json','X-Settings-Request':'1'},body:JSON.stringify({enabled:el('enabled').checked,boot_delay_ms:Number(el('bootDelay').value),steps})});if(!r.ok)throw Error(await r.text());show('Saved. Plan applies on the next reboot.','ok');}catch(e){show(e.message,'error');}finally{busy=false;updateAdd();try{state(await get());}catch(e){show('Could not refresh status: '+e.message,'error');}}};
load();
</script></body></html>)HTML";
