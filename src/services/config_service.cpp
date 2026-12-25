#include "services/config_service.h"
#include <LittleFS.h>
#include <ArduinoJson.h>

namespace {
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
// Do not import a copied ESP8266 config accidentally.
constexpr char PATH[] = "/config-c3.json";
constexpr char TEMP[] = "/config-c3.tmp";
#else
constexpr char PATH[] = "/config.json";
constexpr char TEMP[] = "/config.tmp";
#endif
constexpr size_t MAX_SIZE = 4096;
}

bool ConfigService::valid(const MqttConfig& c) {
    return c.tls && c.port != 0 && c.host.length() > 0 &&
        c.host.length() <= 253 && c.username.length() <= 128 &&
        c.password.length() <= 256 && c.client_id.length() <= 128 &&
        c.topic_prefix.length() <= 256 &&
        (!c.enabled || (c.username.length() && c.password.length() &&
        c.client_id.length() && c.topic_prefix.startsWith("ir/devices/") &&
        c.topic_prefix.endsWith("/") && c.topic_prefix.indexOf('#') < 0 &&
        c.topic_prefix.indexOf('+') < 0));
}

bool ConfigService::begin() {
    mqtt_ = MqttConfig{};
#if defined(ARDUINO_ARCH_ESP32)
    // The default ESP32 partition table labels the filesystem "spiffs".
    // LittleFS uses that partition without automatically erasing it.
    mounted_ = LittleFS.begin(false);
#else
    LittleFSConfig fsConfig;
    fsConfig.setAutoFormat(false);
    LittleFS.setConfig(fsConfig);
    mounted_ = LittleFS.begin();
#endif
    if (!mounted_) {
        Serial.println("LittleFS mount failed");
        return false;
    }
    Serial.println("LittleFS mounted");
    if (!LittleFS.exists(PATH)) {
        Serial.println("Config missing; MQTT disabled by default");
        return true;
    }
    auto file = LittleFS.open(PATH, "r");
    if (!file || file.size() > MAX_SIZE) {
        Serial.println("Config read failed; using defaults");
        return true;
    }
    JsonDocument doc;
    auto error = deserializeJson(doc, file, DeserializationOption::NestingLimit(4));
    file.close();
    JsonObjectConst m = doc["mqtt"].as<JsonObjectConst>();
    if (error || doc["version"].as<int>() != 1 || m.isNull() ||
        !m["enabled"].is<bool>() || !m["tls"].is<bool>() ||
        !m["port"].is<uint16_t>() || !m["host"].is<const char*>() ||
        !m["username"].is<const char*>() || !m["password"].is<const char*>() ||
        !m["client_id"].is<const char*>() || !m["topic_prefix"].is<const char*>()) {
        Serial.println("Invalid config; using defaults");
        return true;
    }
    MqttConfig c;
    c.enabled = m["enabled"].as<bool>();
    c.tls = m["tls"].as<bool>();
    c.port = m["port"].as<uint16_t>();
    c.host = m["host"].as<String>();
    c.username = m["username"].as<String>();
    c.password = m["password"].as<String>();
    c.client_id = m["client_id"].as<String>();
    c.topic_prefix = m["topic_prefix"].as<String>();
    if (!valid(c)) {
        Serial.println("Invalid MQTT settings; using defaults");
        return true;
    }
    mqtt_ = c;
    Serial.println("Config loaded");
    return true;
}

bool ConfigService::save(const MqttConfig& c) {
    if (!mounted_ || !valid(c)) return false;
    JsonDocument doc;
    doc["version"] = 1;
    JsonObject m = doc["mqtt"].to<JsonObject>();
    m["enabled"] = c.enabled;
    m["host"] = c.host;
    m["port"] = c.port;
    m["tls"] = c.tls;
    m["username"] = c.username;
    m["password"] = c.password;
    m["client_id"] = c.client_id;
    m["topic_prefix"] = c.topic_prefix;
    size_t size = measureJson(doc);
    if (doc.overflowed() || size > MAX_SIZE) return false;
    auto file = LittleFS.open(TEMP, "w");
    if (!file) return false;
    size_t written = serializeJson(doc, file);
    file.close();
    if (written != size || !LittleFS.rename(TEMP, PATH)) {
        LittleFS.remove(TEMP);
        return false;
    }
    mqtt_ = c;
    return true;
}
