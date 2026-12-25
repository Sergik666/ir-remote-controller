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

const commandStatus = document.getElementById("status");
const buttons = document.querySelectorAll("[data-command]");

async function sendCommand(command) {
    try {
        const response = await fetch(`/api/send/${command}`, {
            method: "POST",
            headers: { "X-IR-Test-Request": "1" }
        });

        if (!response.ok) {
            throw new Error("Request failed");
        }

        commandStatus.textContent = `Sent: ${command}`;
        commandStatus.style.color = "#22c55e";
    } catch (error) {
        commandStatus.textContent = "Connection error";
        commandStatus.style.color = "#ef4444";
    }
}

buttons.forEach(button => {
    button.addEventListener("click", async () => {
        button.disabled = true;

        try {
            await sendCommand(button.dataset.command);
        } finally {
            button.disabled = false;
        }
    });
});

async function init() {
    try {
        const response = await fetch("/api/commands");

        if (!response.ok) {
            throw new Error("Request failed");
        }

        commandStatus.textContent = "Connected";
        commandStatus.style.color = "#22c55e";
    } catch (error) {
        commandStatus.textContent = "Disconnected";
        commandStatus.style.color = "#ef4444";
    }
}

init().then(() => startMqttStatus(data => showMqttStatus(document.getElementById("mqtt-status"), data), () => Array.from(buttons).some(button => button.disabled)));
