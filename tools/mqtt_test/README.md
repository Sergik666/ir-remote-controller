# MQTT controller tests

Python 3.12, MQTT over TLS with system CA verification. Use the backend account, not the provisioning administrator. Disconnect other test publishers before running. Functional and burst modes transmit real brightness IR commands. Ping mode does not transmit IR.

```powershell
cd tools/mqtt_test
py -3.12 -m venv .venv
.venv\Scripts\python.exe -m pip install -r requirements.txt
Copy-Item .env.example .env
# Edit .env and enter the backend MQTT password.
.venv\Scripts\python.exe mqtt_test.py
.venv\Scripts\python.exe mqtt_test.py --mode functional --report functional-report.json
.venv\Scripts\python.exe mqtt_test.py --mode burst --count 4 --report burst4-report.json
.venv\Scripts\python.exe mqtt_test.py --mode burst --count 8 --report burst8-report.json
.venv\Scripts\python.exe mqtt_test.py --mode burst --count 16 --report burst16-report.json
```

Burst requests are scheduled concurrently without waiting for application replies; `--interval` optionally spaces them in milliseconds. MQTT transport scheduling may still serialize publishes. Check controller serial logs for queue depth and dropped count. A 16-command burst may legitimately overload the eight-slot queue; missing replies are reported as failures, not silently retried. Do not retry timed-out physical commands automatically. Latency is measured from publish initiation to correlated response, including transport time. P95 uses nearest rank across received responses (including pings). Heap readings are sampled via ping, not continuous monitoring. Exit codes: 0 all checks passed, 1 failed checks, 2 setup/transport failure. Reports do not contain credentials. The script validates responses, not physical IR reception; inspect the device and serial log separately.
