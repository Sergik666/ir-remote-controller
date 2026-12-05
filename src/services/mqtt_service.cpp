#include "services/mqtt_service.h"
#include "mqtt_root_ca.h"
#include <time.h>
#include <ArduinoJson.h>
#include "perf_diagnostics.h"

namespace {
constexpr time_t MIN_VALID_TIME = 1704067200; // 2024-01-01 UTC
constexpr unsigned long MAX_RETRY_MS = 60000;
BearSSL::X509List trustAnchor(MQTT_ROOT_CA);
void logHeap(const char* stage) {
    Serial.printf("MQTT heap [%s]: free=%u, max_block=%u, fragmentation=%u%%\n",
        stage, static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(ESP.getMaxFreeBlockSize()),
        static_cast<unsigned>(ESP.getHeapFragmentation()));
}
}

void MqttService::begin() {
    transport_.setTrustAnchors(&trustAnchor);
    transport_.setTimeout(5000);
    mqtt_.setOptions(30, true, 3000);
    mqtt_.onMessage([this](String& topic, String& payload) {
        handleMessage(topic, payload);
    });
    Serial.println("MQTT service ready");
}

bool MqttService::configChanged(const MqttConfig& c) const {
    return !configured_ || c.enabled != active_.enabled ||
        c.host != active_.host || c.port != active_.port ||
        c.tls != active_.tls || c.username != active_.username ||
        c.password != active_.password || c.client_id != active_.client_id ||
        c.topic_prefix != active_.topic_prefix;
}

void MqttService::disconnect(bool graceful) {
    pendingReply_ = Reply::None;
    if (graceful && mqtt_.connected() && WiFi.status() == WL_CONNECTED) {
        if (mqtt_.publish(active_.topic_prefix + "availability", "offline", true, 1)) {
            mqtt_.disconnect();
        }
    }
    // On network or publish failure, close transport without MQTT DISCONNECT
    // so the broker can publish the Last Will.
    transport_.stop();
    logHeap("after stop");
}

bool MqttService::publishOnline() {
    JsonDocument doc;
    doc["hardware"] = "Wemos D1 R1";
    doc["platform"] = "ESP8266";
    doc["firmware_version"] = "1.1.0";
    doc["ip_address"] = WiFi.localIP().toString();
    doc["wifi_rssi"] = WiFi.RSSI();
    doc["free_heap"] = ESP.getFreeHeap();
    JsonObject capabilities = doc["capabilities"].to<JsonObject>();
    capabilities["ir_send"] = true;
    capabilities["ir_receive"] = false;
    String payload;
    if (doc.overflowed() || !serializeJson(doc, payload)) return false;
    if (!mqtt_.publish(active_.topic_prefix + "info", payload, true, 1)) return false;
    if (!mqtt_.publish(active_.topic_prefix + "availability", "online", true, 1)) return false;
    Serial.println("MQTT device info and availability published");
    return true;
}

void MqttService::handleMessage(String& topic, String& payload) {
    if (!topic.startsWith(active_.topic_prefix) ||
        topic.length() != active_.topic_prefix.length() + 7 ||
        !topic.endsWith("command")) return;
    if (payload.length() > 256 || pendingReply_ != Reply::None) {
        Serial.println("MQTT command dropped: oversized or busy");
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, payload, DeserializationOption::NestingLimit(3))) {
        Serial.println("MQTT invalid JSON");
        return;
    }
    JsonString id = doc["request_id"].as<JsonString>();
    if (id.isNull() || id.size() == 0 || id.size() >= sizeof(pendingId_) ||
        strlen(id.c_str()) != id.size()) {
        Serial.println("MQTT invalid request_id");
        return;
    }
    for (size_t i = 0; i < id.size(); ++i) {
        const char ch = id.c_str()[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) {
            Serial.println("MQTT invalid request_id characters");
            return;
        }
    }
    memcpy(pendingId_, id.c_str(), id.size() + 1);
    const char* action = doc["action"].as<const char*>();
    pendingReply_ = !action ? Reply::InvalidAction :
        (strcmp(action, "ping") == 0 ? Reply::Pong : Reply::UnknownAction);
}

bool MqttService::publishReply() {
    if (pendingReply_ == Reply::None) return true;
    const Reply reply = pendingReply_;
    pendingReply_ = Reply::None;
    JsonDocument doc;
    doc["request_id"] = pendingId_;
    doc["success"] = reply == Reply::Pong;
    if (reply == Reply::Pong) {
        doc["action"] = "pong";
        doc["uptime"] = millis() / 1000UL;
        doc["free_heap"] = ESP.getFreeHeap();
        doc["wifi_rssi"] = WiFi.RSSI();
    } else {
        doc["action"] = "error";
        doc["error"] = reply == Reply::UnknownAction ? "unknown_action" : "invalid_action";
    }
    char payload[256];
    if (doc.overflowed() || measureJson(doc) >= sizeof(payload)) return false;
    serializeJson(doc, payload, sizeof(payload));
    if (!mqtt_.publish(active_.topic_prefix + "response", payload, false, 1)) return false;
    Serial.println("MQTT response published");
    return true;
}

void MqttService::scheduleRetry() {
    nextAttempt_ = millis() + retryMs_;
    retryMs_ = min(retryMs_ * 2UL, MAX_RETRY_MS);
}

void MqttService::loop() {
    const auto& c = config_.mqtt();
    if (configChanged(c)) {
        if (configured_) disconnect(true);
        active_ = c;
        configured_ = true;
        retryMs_ = 5000;
        nextAttempt_ = millis() + 5000;
        waitingLogged_ = false;
        if (active_.enabled && active_.tls) {
            mqtt_.begin(active_.host.c_str(), active_.port, transport_);
            Serial.println("MQTT enabled; waiting for network and time");
        } else {
            Serial.println("MQTT disabled");
        }
    }
    if (!active_.enabled || !active_.tls) return;
    if (WiFi.status() != WL_CONNECTED) {
        if (transport_.connected() || mqtt_.connected()) disconnect();
        return;
    }
    if (!ntpStarted_) {
        configTime(0, 0, "pool.ntp.org", "time.google.com");
        ntpStarted_ = true;
    }
    if (time(nullptr) < MIN_VALID_TIME) {
        if (!waitingLogged_) {
            Serial.println("MQTT waiting for NTP time");
            waitingLogged_ = true;
        }
        return;
    }
    if (mqtt_.connected()) {
        IR_PERF_START(loopStarted);
        const bool loopOk = mqtt_.loop();
        PERF_REPORT(loopStarted, "mqtt.client.loop", false);
        IR_PERF_START(replyStarted);
        const bool replyOk = loopOk && publishReply();
        PERF_REPORT(replyStarted, "mqtt.publishReply", false);
        if (!loopOk || !replyOk) {
            disconnect();
            Serial.println("MQTT connection lost");
            scheduleRetry();
        }
        return;
    }
    if (static_cast<int32_t>(millis() - nextAttempt_) < 0) return;
    Serial.printf("MQTT connecting to %s:%u; free heap: %u\n",
        active_.host.c_str(), static_cast<unsigned>(active_.port),
        static_cast<unsigned>(ESP.getFreeHeap()));
    logHeap("before TLS");
    yield();
    const String willTopic = active_.topic_prefix + "availability";
    mqtt_.setWill(willTopic.c_str(), "offline", true, 1);
    if (mqtt_.connect(active_.client_id.c_str(), active_.username.c_str(),
                      active_.password.c_str())) {
        if (!mqtt_.subscribe(active_.topic_prefix + "command", 1) || !publishOnline()) {
            Serial.println("MQTT initial publication failed");
            disconnect();
            scheduleRetry();
            return;
        }
        retryMs_ = 5000;
        logHeap("connected");
        Serial.printf("MQTT connected; free heap: %u\n",
            static_cast<unsigned>(ESP.getFreeHeap()));
    } else {
        logHeap("connect failed");
        char error[128] = {};
        int tlsError = transport_.getLastSSLError(error, sizeof(error));
        Serial.printf("MQTT failed; error: %d; return code: %d; TLS: %d; free heap: %u\n",
            static_cast<int>(mqtt_.lastError()), static_cast<int>(mqtt_.returnCode()),
            tlsError, static_cast<unsigned>(ESP.getFreeHeap()));
        disconnect();
        scheduleRetry();
    }
}
