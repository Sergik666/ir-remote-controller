#include "services/mqtt_service.h"
#include "mqtt_root_ca.h"
#include <time.h>

namespace {
constexpr time_t MIN_VALID_TIME = 1704067200; // 2024-01-01 UTC
constexpr unsigned long MAX_RETRY_MS = 60000;
BearSSL::X509List trustAnchor(MQTT_ROOT_CA);
}

void MqttService::begin() {
    transport_.setTrustAnchors(&trustAnchor);
    transport_.setTimeout(5000);
    mqtt_.setOptions(30, true, 3000);
    Serial.println("MQTT service ready");
}

bool MqttService::configChanged(const MqttConfig& c) const {
    return !configured_ || c.enabled != active_.enabled ||
        c.host != active_.host || c.port != active_.port ||
        c.tls != active_.tls || c.username != active_.username ||
        c.password != active_.password || c.client_id != active_.client_id ||
        c.topic_prefix != active_.topic_prefix;
}

void MqttService::disconnect() {
    if (mqtt_.connected()) mqtt_.disconnect();
    transport_.stop();
}

void MqttService::scheduleRetry() {
    nextAttempt_ = millis() + retryMs_;
    retryMs_ = min(retryMs_ * 2UL, MAX_RETRY_MS);
}

void MqttService::loop() {
    const auto& c = config_.mqtt();
    if (configChanged(c)) {
        disconnect();
        active_ = c;
        configured_ = true;
        retryMs_ = 5000;
        nextAttempt_ = millis();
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
        if (!mqtt_.loop()) {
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
    if (mqtt_.connect(active_.client_id.c_str(), active_.username.c_str(),
                      active_.password.c_str())) {
        retryMs_ = 5000;
        Serial.printf("MQTT connected; free heap: %u\n",
            static_cast<unsigned>(ESP.getFreeHeap()));
    } else {
        char error[128] = {};
        int tlsError = transport_.getLastSSLError(error, sizeof(error));
        Serial.printf("MQTT failed; error: %d; return code: %d; TLS: %d; free heap: %u\n",
            static_cast<int>(mqtt_.lastError()), static_cast<int>(mqtt_.returnCode()),
            tlsError, static_cast<unsigned>(ESP.getFreeHeap()));
        disconnect();
        scheduleRetry();
    }
}
