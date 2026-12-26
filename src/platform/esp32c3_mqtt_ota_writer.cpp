#if defined(IR_REMOTE_C3_REMOTE_OTA)
#include "platform/esp32c3_mqtt_ota_writer.h"
#include <Arduino.h>
#include <Update.h>
#include <esp_ota_ops.h>

bool C3MqttOtaWriter::begin(uint32_t size) {
    const auto* next = esp_ota_get_next_update_partition(nullptr);
    if (owned_ || Update.isRunning() || !next || next == esp_ota_get_running_partition() ||
        size < 4096 || size > next->size || ESP.getFreeHeap() < 24000 ||
        ESP.getMaxAllocHeap() < 8192) {
        Serial.println("C3 MQTT OTA refused: partition, heap or busy");
        return false;
    }
    headerChecked_ = false;
    owned_ = Update.begin(size, U_FLASH);
    if (!owned_) { Serial.printf("MQTT OTA begin failed: %u\n", (unsigned)Update.getError()); return false; }
    if (ESP.getFreeHeap() < 16000) { cancel(); return false; }
    Serial.printf("MQTT OTA flash staging started: target=%s heap=%u\n", next->label, (unsigned)ESP.getFreeHeap());
    return true;
}
bool C3MqttOtaWriter::write(uint8_t* data, size_t size) {
    if (!owned_) return false;
    // The protocol requires a full first 240-byte block (minimum image 4096 bytes).
    // Reject ESP8266, other ESP32 chips, and ESP32-C3 bootloader/non-app images.
    if (!headerChecked_) {
        if (size < 36 || data[0] != 0xe9 || data[12] != 5 || data[13] != 0 ||
            data[32] != 0x32 || data[33] != 0x54 || data[34] != 0xcd || data[35] != 0xab) {
            Serial.println("C3 MQTT OTA rejected: invalid application header");
            cancel(); return false;
        }
        headerChecked_ = true;
    }
    if (Update.write(data,size) != size || Update.hasError()) {
        Serial.printf("MQTT OTA write failed: %u\n", (unsigned)Update.getError());
        cancel(); return false;
    }
    return true;
}
void C3MqttOtaWriter::cancel() {
    if (!owned_) return;
    if (Update.isRunning()) Update.abort();
    owned_ = false; headerChecked_ = false;
    Serial.println("MQTT OTA staging cancelled");
}
bool C3MqttOtaWriter::finish() {
    if (!owned_ || !headerChecked_) return false;
    const bool ok = Update.end(false);
    if (!ok && Update.isRunning()) Update.abort();
    owned_ = false; headerChecked_ = false;
    Serial.printf("MQTT OTA activation %s; error=%u\n", ok ? "scheduled" : "failed", (unsigned)Update.getError());
    return ok;
}
#endif
