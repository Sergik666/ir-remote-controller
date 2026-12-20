#pragma once
#include <Arduino.h>
const char SETTINGS_PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head>
<link rel="icon" href="data:,"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Controller settings</title><style>*{box-sizing:border-box}body{margin:0;background:#f1f5f9;color:#172033;font:15px system-ui,sans-serif}main{max-width:720px;margin:auto;padding:28px 18px 40px}a{color:#2563eb;text-decoration:none;font-weight:600}h1{font-size:30px;margin:18px 0 6px}h2{font-size:17px;margin:0 0 16px}.muted,small{color:#64748b}.notice{background:#fff7e6;border:1px solid #f4d49b;border-radius:10px;padding:12px 14px;color:#805510;font-size:13px;margin:20px 0}.card{background:white;border:1px solid #dce4ed;border-radius:14px;padding:20px;margin:14px 0;box-shadow:0 2px 8px #17203308}.grid{display:grid;grid-template-columns:1fr 120px;gap:14px}label{display:block;font-weight:600;font-size:13px;margin:0 0 14px}input:not([type=checkbox]),textarea{display:block;width:100%;border:1px solid #cbd5e1;border-radius:8px;padding:11px 12px;margin-top:6px;background:#f8fafc;color:#172033;font:inherit}input:focus,textarea:focus{outline:2px solid #93c5fd;border-color:#2563eb}textarea{resize:vertical;font-family:monospace}.toggle{display:flex;align-items:center;justify-content:space-between;gap:12px;margin:0}.toggle input{appearance:none;width:44px;height:25px;border-radius:20px;background:#94a3b8;position:relative;cursor:pointer;flex:none}.toggle input:before{content:'';position:absolute;left:3px;top:3px;width:19px;height:19px;background:white;border-radius:50%}.toggle input:checked{background:#2563eb}.toggle input:checked:before{left:22px}.tls{color:#166534;font-size:13px;margin:0}button{font:600 14px system-ui;border:1px solid #cbd5e1;border-radius:9px;padding:12px 18px;background:white;color:#334155;cursor:pointer}#save{background:#2563eb;color:white;border-color:#2563eb}button:disabled{opacity:.5;cursor:default}.actions{display:flex;justify-content:flex-end}#status{white-space:pre-wrap;overflow-wrap:anywhere;padding:12px;border-radius:8px;background:#e2e8f0}#status:empty{display:none}#status[data-kind=success]{background:#dcfce7;color:#166534}#status[data-kind=error]{background:#fee2e2;color:#991b1b}@media(max-width:480px){main{padding:18px 12px}.card{padding:16px}.grid{grid-template-columns:1fr}.actions button{width:100%}}.diag{display:grid;grid-template-columns:1fr 1fr;gap:8px 16px;margin:12px 0 0}.diag dt{color:#64748b}.diag dd{margin:0;text-align:right;overflow-wrap:anywhere}#mqtt-status[data-state=connected]{color:#166534}#mqtt-status[data-state=unreachable]{color:#991b1b}#mqtt-status[data-state=connecting],#mqtt-status[data-state=reconnecting],#mqtt-status[data-state=waiting_wifi],#mqtt-status[data-state=waiting_time]{color:#92400e}</style></head><body><main><a href="/">&larr; Back to remote</a><h1>MQTT settings</h1><div class="muted">IR Remote Controller / Configuration</div><p><a href="/settings/restore">Restore on boot &rarr;</a></p><p><a href="/settings/ota">Firmware / OTA &rarr;</a></p><div class="notice">Use only on a trusted local network. HTTP is not encrypted.</div><section class="card"><h2>Live diagnostics</h2><p id="mqtt-status" role="status">MQTT: Checking...</p><dl class="diag"><dt>Wi-Fi</dt><dd id="diag-wifi">—</dd><dt>RSSI</dt><dd id="diag-rssi">—</dd><dt>TLS configuration</dt><dd id="diag-tls">—</dd><dt>Free heap</dt><dd id="diag-heap">—</dd><dt>Uptime</dt><dd id="diag-uptime">—</dd></dl></section><form id="form"><section class="card"><label class="toggle"><span>Enable MQTT<br><small>Allow cloud connectivity</small></span><input id="enabled" type="checkbox"></label></section><section class="card"><h2>Broker connection</h2><div class="grid"><label>Host<input id="host" required></label><label>Port<input id="port" type="number" min="1" max="65535" required></label></div><p class="tls"><input type="checkbox" checked disabled> TLS required</p></section><section class="card"><h2>Device credentials</h2><label>Username<input id="username"></label><label>Password<input id="password" type="password" autocomplete="new-password" placeholder="Leave blank to keep existing password for same device"></label><label>Client ID<input id="client_id"></label><label>Topic prefix<input id="topic_prefix"></label></section><section class="card"><h2>Import configuration</h2><label>Import server JSON<textarea id="import" rows="4" autocomplete="off" placeholder="Paste JSON from IR Remote Server"></textarea></label><button type="button" id="importBtn">Import JSON</button></section><div class="actions"><button type="submit" id="save" disabled>Save settings</button></div></form><p id="status" role="status"></p></main><script>
// Poll only while visible; schedule after completion, never overlap polls.
function startMqttStatus(render, busy = () => false) {
    let timer, running = false;
    async function poll() {
        clearTimeout(timer);
        if (document.hidden || running) return;
        if (busy()) { timer = setTimeout(poll, 5000); return; }
        running = true;
        const controller = new AbortController();
        const timeout = setTimeout(() => controller.abort(), 10000);
        try {
            const r = await fetch('/api/mqtt/status', {cache: 'no-store', signal: controller.signal});
            if (!r.ok) throw Error('HTTP ' + r.status);
            const data = await r.json();
            if (typeof data.status !== 'string') throw Error('Invalid status');
            render(data);
        } catch (e) { render(null); }
        finally {
            clearTimeout(timeout);
            running = false;
            if (!document.hidden) timer = setTimeout(poll, 5000);
        }
    }
    document.addEventListener('visibilitychange', () => {
        clearTimeout(timer);
        if (!document.hidden) poll();
    });
    poll();
    return poll;
}
const mqttLabels = {connected:'Connected', connecting:'Connecting', reconnecting:'Reconnecting', waiting_wifi:'Waiting for Wi-Fi', waiting_time:'Waiting for NTP', disabled:'Disabled'};
function showMqttStatus(node, data) {
    const state = data ? data.status : 'unreachable';
    node.textContent = 'MQTT: ' + (mqttLabels[state] || (data ? 'Unknown' : 'Controller unreachable'));
    node.dataset.state = state;
}
const el=id=>document.getElementById(id), fields=['host','port','username','client_id','topic_prefix'];
function fill(c){for(const k of fields)el(k).value=c[k]??'';el('enabled').checked=c.enabled===true;el('password').value='';}
async function load(){const r=await fetch('/api/settings/mqtt',{cache:'no-store'});if(!r.ok)throw Error('Load failed: '+r.status);fill(await r.json());el('save').disabled=false;}
el('importBtn').onclick=()=>{try{const c=JSON.parse(el('import').value);if(c.tls!==true||!fields.every(k=>Object.hasOwn(c,k))||typeof c.password!=='string')throw Error('Invalid server JSON');fill({...c,enabled:true});el('password').value=c.password;el('import').value='';el('status').dataset.kind='success';el('status').textContent='Imported. Save to apply.';}catch(e){el('status').dataset.kind='error';el('status').textContent=e.message;}};
let saving = false;
el('form').onsubmit=async e=>{e.preventDefault();saving=true;el('save').disabled=true;try{const c={enabled:el('enabled').checked,tls:true,password:el('password').value};for(const k of fields)c[k]=el(k).value;c.port=Number(c.port);const r=await fetch('/api/settings/mqtt',{method:'POST',headers:{'Content-Type':'application/json','X-Settings-Request':'1'},body:JSON.stringify(c)});if(!r.ok)throw Error(await r.text());await load();el('status').dataset.kind='success';el('status').textContent='Settings saved.';}catch(e){el('status').dataset.kind='error';el('status').textContent=e.message;}finally{saving=false;el('save').disabled=false;}};
function renderDiagnostics(data) {
    showMqttStatus(el('mqtt-status'), data);
    el('diag-wifi').textContent = data ? (data.wifi_connected ? 'Connected' : 'Disconnected') : '—';
    el('diag-rssi').textContent = data && data.wifi_connected ? data.wifi_rssi + ' dBm' : '—';
    el('diag-tls').textContent = data ? (data.tls ? 'Enabled' : 'Disabled') : '—';
    el('diag-heap').textContent = data ? data.free_heap + ' B' : '—';
    el('diag-uptime').textContent = data ? Math.floor(data.uptime / 3600) + 'h ' + Math.floor(data.uptime % 3600 / 60) + 'm ' + data.uptime % 60 + 's' : '—';
}
load().catch(e=>{el('status').dataset.kind='error';el('status').textContent=e.message;}).finally(() => startMqttStatus(renderDiagnostics, () => saving));
</script></body></html>)HTML";
