"""Hotfix-only guard: verify the command path matches the tested 1.8.9 sources."""
from hashlib import sha256
from pathlib import Path

root = Path(__file__).resolve().parents[2]
expected = {
    "src/services/mqtt_service.cpp": "b34f16d5839d977491697683557884b14c019102ad99ba0824dbdc1d7e38e5f9",
    "src/platform/esp32c3_local_web.cpp": "423659445042a7c5dcbd930c0d82a6412cad25e7247951deb5c419055ea651f2",
    "include/services/mqtt_service.h": "05ec2d47039f5788ad89775460fe7bd060f93ea54bacfc4bb8f9b50f11331a84",
}
for filename, digest in expected.items():
    source = (root / filename).read_text(encoding="utf-8")
    if filename == "src/services/mqtt_service.cpp":
        source = source[source.index("void MqttService::handleMessage"):]
    assert sha256(source.encode()).hexdigest() == digest, filename
print("1.8.9 command path, MQTT header and local IR web source match")
