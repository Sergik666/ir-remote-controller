"""Check compile-time feature isolation; not a firmware or TLS test."""
from pathlib import Path
import argparse
import re
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[2]

def preprocess(source, c3=False):
    source = re.sub(r'^\s*#\s*(include|pragma)\b.*$', '', source, flags=re.M)
    args = ['cpp', '-P', '-x', 'c++']
    if c3:
        args.append('-DIR_REMOTE_C3_MQTT_ENABLED=1')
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
