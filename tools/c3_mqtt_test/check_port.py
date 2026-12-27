"""Check compile-time feature isolation; not a firmware or TLS test."""
from pathlib import Path
import argparse
import re
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[2]

def preprocess(source, c3=False, remote=False, restore=False, stage=False):
    source = re.sub(r'^\s*#\s*(include|pragma)\b.*$', '', source, flags=re.M)
    args = ['cpp', '-P', '-x', 'c++']
    if c3:
        args.append('-DIR_REMOTE_C3_MQTT_ENABLED=1')
    if remote:
        args.append('-DIR_REMOTE_C3_REMOTE_OTA=1')
    if restore:
        args.append('-DIR_REMOTE_C3_RESTORE_ENABLED=1')
    if stage:
        args.extend(['-DIR_REMOTE_C3_STAGE=1','-DIR_REMOTE_C3_IR_ENABLED=1',
                     '-DIR_REMOTE_C3_LOCAL_OTA=1','-DCONFIG_IDF_TARGET_ESP32C3=1'])
    return subprocess.check_output(args, input=source.encode()).decode()

parser = argparse.ArgumentParser()
parser.add_argument('--baseline', help='Original 1.8.2 source ZIP, optional')
args = parser.parse_args()
files = ('include/services/mqtt_service.h', 'src/services/mqtt_service.cpp')
for file in files:
    source = (ROOT / file).read_text()
    c3 = preprocess(source, True)
    for forbidden in ('BearSSL', 'probe_.', 'RestoreService', 'restorePending_', 'Update.begin', 'os_random', 'getLastSSLError'):
        assert forbidden not in c3, (file, forbidden)
    if args.baseline:
        with zipfile.ZipFile(args.baseline) as z:
            old = preprocess(z.read(file).decode())
        assert old.split() == preprocess(source).split(), file
header = preprocess((ROOT / files[0]).read_text(), True)
cpp = preprocess((ROOT / files[1]).read_text(), True)
assert 'WiFiClientSecure transport_' in header
assert 'transport_.setCACert(MQTT_ROOT_CA)' in cpp and 'setInsecure' not in cpp
assert 'configTime(0, 0,' in cpp
for capability in ('restore_plan', 'restore_admin', 'remote_ota_mqtt_probe',
                   'remote_ota_mqtt_group', 'remote_ota_mqtt_install'):
    assert f'capabilities["{capability}"] = false' in cpp
assert 'ir_.sendNec(cmd.code)' in cpp and 'MQTTClient mqtt_{1024}' in header
config = (ROOT / 'src/services/config_service.cpp').read_text()
assert '/config-c3.json' in preprocess(config, True)
assert '/config-c3.json' not in preprocess(config)
print('MQTT port compile-time isolation and TLS/capability checks passed')
if args.baseline:
    print('Original ESP8266 MQTT service/header branches unchanged after preprocessing')

remote_header = preprocess((ROOT / files[0]).read_text(), True, True)
remote_cpp = preprocess((ROOT / files[1]).read_text(), True, True)
for forbidden in ('BearSSL', 'RestoreService', 'restorePending_', 'os_random', 'getLastSSLError'):
    assert forbidden not in remote_header + remote_cpp, forbidden
for capability in ('remote_ota_mqtt_probe', 'remote_ota_mqtt_group', 'remote_ota_mqtt_install'):
    assert f'capabilities["{capability}"] = true' in remote_cpp
assert 'capabilities["restore_admin"] = false' in remote_cpp
assert 'C3MqttOtaWriter writer_' in remote_header
assert '!remoteOtaBusy()' in remote_header
assert 'probe_.receive' in remote_cpp and 'probe_.rebootRequested()' in remote_cpp
assert 'probe_.reset()' in remote_cpp
print('C3 remote OTA compile-time isolation and capabilities passed')

# Stage 23.9: existing C3 23.8, stage 23.5 and ESP8266 branches still
# exist. Only the explicit new C3 feature flag adds restore support.
restore_header = preprocess((ROOT / files[0]).read_text(), True, True, True)
restore_cpp = preprocess((ROOT / files[1]).read_text(), True, True, True)
for forbidden in ('BearSSL', 'os_random', 'getLastSSLError', 'FlashWriter::'):
    assert forbidden not in restore_header + restore_cpp, forbidden
for capability in ('restore_plan', 'restore_admin', 'remote_ota_mqtt_fast_v1'):
    assert f'capabilities["{capability}"] = true' in restore_cpp
for action in ('get_restore', 'save_restore', 'configure_restore', 'clear_restore'):
    assert f'"{action}"' in restore_cpp
assert 'restore_.saveSteps(plan)' in restore_cpp
assert 'restore_.configure' in restore_cpp
assert 'restore_.clear()' in restore_cpp
assert '!restorePending_ && !restore_.busy() && !remoteOtaBusy()' in restore_header
assert '!restorePending_ && !restore_.busy() && !pausedForOta_' in restore_cpp
assert 'restorePending_ = false;' in restore_cpp
stage_cpp = preprocess((ROOT / 'src/platform/esp32c3_stage.cpp').read_text(), True, True, True, True)
setup = stage_cpp.split('void setup() {', 1)[1].split('void loop() {', 1)[0]
tokens = ('ir.begin();', 'config.begin();', 'restore.begin(fsReady);',
          'while (restore.busy())', 'restore.loop();', 'delay(1);',
          'wifi.begin();', 'registerC3RestoreWeb(server, restore, ota);', 'mqtt.begin();')
positions = [setup.index(t) for t in tokens]
assert positions == sorted(positions), positions
assert 'restore.loop()' not in stage_cpp.split('void loop() {', 1)[1]
web = (ROOT / 'src/platform/esp32c3_restore_web.cpp').read_text()
assert web.count('if (!authorize(server)) return;') == 3
assert 'if (ota.blocksControl())' in web
assert 'server.header("X-Settings-Request") != "1"' in web
assert 'RestoreService::valid(plan)' in web
print('C3 restore: capability gates, MQTT lifecycle, offline boot order and HTTP guards checked')
