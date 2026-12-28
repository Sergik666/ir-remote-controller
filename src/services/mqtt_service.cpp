#include "services/mqtt_service.h"
#include "mqtt_root_ca.h"
#include "firmware_version.h"
#include <time.h>
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#include <esp_system.h>
#else
#include <Updater.h>
extern "C" {
#include <osapi.h>
}
#endif
#include <ArduinoJson.h>
#include "perf_diagnostics.h"

namespace {
constexpr time_t MIN_VALID_TIME = 1704067200; // 2024-01-01 UTC
constexpr unsigned long MAX_RETRY_MS = 60000;
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
void logHeap(const char* stage) {
    Serial.printf("MQTT heap [%s]: free=%u, max_block=%u, min_heap=%u\n",
        stage, static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(ESP.getMaxAllocHeap()),
        static_cast<unsigned>(ESP.getMinFreeHeap()));
}
#else
BearSSL::X509List trustAnchor(MQTT_ROOT_CA);
void logHeap(const char* stage) {
    Serial.printf("MQTT heap [%s]: free=%u, max_block=%u, fragmentation=%u%%\n",
        stage, static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(ESP.getMaxFreeBlockSize()),
        static_cast<unsigned>(ESP.getHeapFragmentation()));
}
#endif
}

#if !defined(IR_REMOTE_C3_MQTT_ENABLED)
bool MqttService::FlashWriter::begin(uint32_t size) {
    if (owned_ || Update.isRunning() || size > ESP.getFreeSketchSpace() ||
        ESP.getFlashChipRealSize() < ESP.getFlashChipSize() ||
        ESP.getFreeHeap() < 3800 || ESP.getMaxFreeBlockSize() < 3000) {
        Serial.println("MQTT OTA install refused: flash, heap or busy");
        return false;
    }
    owned_ = Update.begin(size, U_FLASH);
    if (!owned_) { Serial.printf("MQTT OTA begin failed: %u\n", Update.getError()); return false; }
    if (ESP.getFreeHeap() < 3200) { cancel(); return false; }
    Serial.printf("MQTT OTA flash staging started: heap=%u\n", ESP.getFreeHeap());
    return true;
}
bool MqttService::FlashWriter::write(uint8_t* data, size_t size) {
    if (!owned_) return false;
    if (Update.write(data, size) != size || Update.hasError()) {
        Serial.printf("MQTT OTA write failed: %u\n", Update.getError());
        return false;
    }
    return true;
}
void MqttService::FlashWriter::cancel() {
    if (!owned_) return;
    // The protocol has not provided the final byte before commit.
    if (Update.isRunning()) Update.end(false);
    owned_ = false;
    Serial.println("MQTT OTA staging cancelled");
}
bool MqttService::FlashWriter::finish() {
    if (!owned_) return false;
    const bool ok = Update.end(false);
    owned_ = false;
    Serial.printf("MQTT OTA activation %s; error=%u\n", ok ? "scheduled" : "failed", Update.getError());
    return ok;
}

#endif

void MqttService::begin() {
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
    snprintf(bootId_, sizeof(bootId_), "%08lx%08lx",
        static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()));
    transport_.setCACert(MQTT_ROOT_CA);
    // Arduino ESP32 2.x secure-client timeout arguments are in seconds.
    transport_.setTimeout((MQTT_TRANSPORT_TIMEOUT_MS + 999UL) / 1000UL);
    transport_.setHandshakeTimeout(10);
#else
    snprintf(bootId_, sizeof(bootId_), "%08lx%08lx",
        static_cast<unsigned long>(os_random()), static_cast<unsigned long>(os_random()));
    transport_.setTrustAnchors(&trustAnchor);
    transport_.setTimeout(MQTT_TRANSPORT_TIMEOUT_MS);
#endif
    mqtt_.setOptions(30, true, MQTT_COMMAND_TIMEOUT_MS);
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
    if (count_) {
        dropped_ += count_;
        Serial.printf("MQTT queued commands discarded on disconnect: %u\n", static_cast<unsigned>(count_));
        head_ = count_ = 0;
        logQueueStats();
    }
    if (graceful && mqtt_.connected() && WiFi.status() == WL_CONNECTED) {
        if (mqtt_.publish(active_.topic_prefix + "availability", "offline", true, 1)) {
            mqtt_.disconnect();
        }
    }
    // On network or publish failure, close transport without MQTT DISCONNECT
    // so the broker can publish the Last Will.
    transport_.stop();
    // Graceful publication can itself receive commands. Discard them too.
    dropped_ += count_;
    head_ = count_ = 0;
    lostErrorReplies_ += errorCount_;
    errorHead_ = errorCount_ = 0;
    preferError_ = false;
#if !defined(IR_REMOTE_C3_MQTT_ENABLED)
    restorePending_ = false;
    probe_.reset();
#elif defined(IR_REMOTE_C3_REMOTE_OTA)
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    restorePending_ = false;
#endif
    probe_.reset();
#endif
    logQueueStats();
    logHeap("after stop");
}

bool MqttService::publishOnline() {
    JsonDocument doc;
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
    doc["hardware"] = "ESP32-C3 SuperMini";
    doc["platform"] = "ESP32-C3";
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    doc["stage"] = "23.11.1";
#elif defined(IR_REMOTE_C3_REMOTE_OTA)
    doc["stage"] = "23.8";
#elif defined(IR_REMOTE_C3_LOCAL_OTA)
    doc["stage"] = "23.6";
#else
    doc["stage"] = "23.5";
#endif
#else
    doc["hardware"] = "Wemos D1 R1";
    doc["platform"] = "ESP8266";
#endif
    doc["firmware_version"] = FIRMWARE_VERSION;
    doc["boot_id"] = bootId_;
    doc["ip_address"] = WiFi.localIP().toString();
    doc["wifi_rssi"] = WiFi.RSSI();
    doc["free_heap"] = ESP.getFreeHeap();
    JsonObject capabilities = doc["capabilities"].to<JsonObject>();
    capabilities["ir_send"] = true;
    capabilities["ir_receive"] = false;
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    capabilities["restore_plan"] = true;
    capabilities["restore_admin"] = true;
#else
    capabilities["restore_plan"] = false;
    capabilities["restore_admin"] = false;
#endif
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    capabilities["remote_ota_mqtt_probe"] = true;
    capabilities["remote_ota_mqtt_group"] = true;
    capabilities["remote_ota_mqtt_install"] = true;
    capabilities["remote_ota_mqtt_fast_v1"] = true;
#else
    capabilities["remote_ota_mqtt_probe"] = false;
    capabilities["remote_ota_mqtt_group"] = false;
    capabilities["remote_ota_mqtt_install"] = false;
#endif
#else
    capabilities["restore_plan"] = true;
    capabilities["restore_admin"] = true;
    capabilities["remote_ota_mqtt_probe"] = true;
    capabilities["remote_ota_mqtt_group"] = true;
    capabilities["remote_ota_mqtt_install"] = true;
#endif
#if !defined(IR_REMOTE_C3_MQTT_ENABLED) || defined(IR_REMOTE_C3_RESTORE_ENABLED)
    // Immutable boot outcome, not the currently editable saved restore plan.
    JsonObject bootRestore = doc["boot_restore"].to<JsonObject>();
    bootRestore["status"] = restore_.bootStatus();
    bootRestore["sent"] = restore_.sent();
    bootRestore["total"] = restore_.bootCount();
    if (restore_.bootPowerCode() == 0x00FFA25DUL) bootRestore["power"] = "on";
    else if (restore_.bootPowerCode() == 0x00FFE21DUL) bootRestore["power"] = "off";
#endif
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
    if (payload.length() && payload[0] == '!') {
#if defined(IR_REMOTE_C3_MQTT_ENABLED) && !defined(IR_REMOTE_C3_REMOTE_OTA)
        // Stage 23.5 does not receive or stage firmware.
        Serial.println("MQTT OTA request ignored: unsupported on this stage");
#else
        const bool wasActive = probe_.active();
        const uint32_t before = probe_.received();
        probe_.receive(payload.c_str(), payload.length(), millis(),
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
            !count_ && !errorCount_ && !restorePending_ && !restore_.busy() && !pausedForOta_);
#elif defined(IR_REMOTE_C3_REMOTE_OTA)
            !count_ && !errorCount_ && !pausedForOta_);
#else
            !count_ && !errorCount_ && !restorePending_ && !pausedForOta_);
#endif
        if (!wasActive && probe_.active()) {
            Serial.printf("MQTT OTA %s started; heap=%u\n", probe_.installing() ? "install" : "test", ESP.getFreeHeap());
        } else if (wasActive && !probe_.active()) {
            Serial.printf("MQTT OTA %s transfer ended: %s, bytes=%lu, heap=%u\n",
                probe_.installing() ? "install" : "test", probe_.verified() ? "verified" : "failed",
                static_cast<unsigned long>(probe_.received()), ESP.getFreeHeap());
        } else if (probe_.active() && before/32768 != probe_.received()/32768) {
#if defined(IR_REMOTE_C3_REMOTE_OTA)
            Serial.printf("MQTT OTA %s bytes=%lu heap=%u\n", probe_.installing() ? "install" : "test",
#else
            Serial.printf("MQTT OTA test bytes=%lu heap=%u\n",
#endif
                static_cast<unsigned long>(probe_.received()), ESP.getFreeHeap());
        }

#endif
        return;
    }
    if (payload.length() > 256) {
        ++dropped_;
        Serial.println("MQTT command dropped: oversized");
        logQueueStats();
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, payload, DeserializationOption::NestingLimit(3))) {
        ++dropped_;
        Serial.println("MQTT invalid JSON");
        return;
    }
    JsonString id = doc["request_id"].as<JsonString>();
    if (id.isNull() || id.size() == 0 || id.size() >= sizeof(Command::id) ||
        strlen(id.c_str()) != id.size()) {
        ++dropped_;
        Serial.println("MQTT invalid request_id");
        return;
    }
    for (size_t i = 0; i < id.size(); ++i) {
        const char ch = id.c_str()[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) {
            ++dropped_;
        Serial.println("MQTT invalid request_id characters");
            return;
        }
    }
    if (count_ == MQTT_COMMAND_QUEUE_SIZE) {
        ++dropped_;
        ++rejected_;
        if (errorCount_ < MQTT_ERROR_QUEUE_SIZE) {
            auto& entry = errors_[(errorHead_ + errorCount_) % MQTT_ERROR_QUEUE_SIZE];
            memcpy(entry.id, id.c_str(), id.size() + 1);
            ++errorCount_;
        } else {
            ++lostErrorReplies_;
        }
        Serial.printf("MQTT queue full; dropped id=%s\n", id.c_str());
        logQueueStats();
        return;
    }
    Command& cmd = queue_[(head_ + count_) % MQTT_COMMAND_QUEUE_SIZE];
    cmd = Command{};
    memcpy(cmd.id, id.c_str(), id.size() + 1);
    cmd.queuedAt = millis();
    ++count_;
    ++accepted_;
    Serial.printf("MQTT queued id=%s depth=%u\n", cmd.id, static_cast<unsigned>(count_));
#if !defined(IR_REMOTE_C3_MQTT_ENABLED) || defined(IR_REMOTE_C3_REMOTE_OTA)
    if (probe_.busy()) { cmd.reply = Reply::ProbeBusy; return; }
#endif
    const char* action = doc["action"].as<const char*>();
    if (!action) { cmd.reply = Reply::InvalidAction; return; }
    if (strcmp(action, "ping") == 0) { cmd.reply = Reply::Pong; return; }
#if !defined(IR_REMOTE_C3_MQTT_ENABLED) || defined(IR_REMOTE_C3_RESTORE_ENABLED)
    if (strcmp(action, "get_restore") == 0 || strcmp(action, "clear_restore") == 0) {
        if (doc.size() != 2) { cmd.reply = Reply::InvalidRestore; return; }
        cmd.reply = strcmp(action, "get_restore") == 0 ? Reply::GetRestore : Reply::ClearRestore;
        return;
    }
    if (strcmp(action, "configure_restore") == 0) {
        if (doc.size() != 4 || !doc["enabled"].is<bool>() || !doc["boot_delay_ms"].is<int>()) {
            cmd.reply = Reply::InvalidRestore; return;
        }
        const int delay = doc["boot_delay_ms"].as<int>();
        if (delay < 1000 || delay > 30000) { cmd.reply = Reply::InvalidRestore; return; }
        // Reuse the existing queue code field; no per-command plan allocation.
        cmd.code = static_cast<uint32_t>(delay) | (doc["enabled"].as<bool>() ? 0x10000UL : 0);
        cmd.reply = Reply::ConfigureRestore;
        return;
    }
    if (strcmp(action, "save_restore") == 0) {
        if (restorePending_) { cmd.reply = Reply::RestoreBusy; return; }
        JsonString steps = doc["steps"].as<JsonString>();
        if (steps.isNull() || !RestoreService::decodeSteps(steps.c_str(), steps.size(), pendingRestore_)) {
            cmd.reply = Reply::InvalidRestore; return;
        }
        restorePending_ = true;
        cmd.reply = Reply::SaveRestore;
        return;
    }
#endif
    if (strcmp(action, "send_ir") != 0) { cmd.reply = Reply::UnknownAction; return; }
    JsonString protocol = doc["protocol"].as<JsonString>();
    if (protocol.isNull() || protocol.size() != 3 || memcmp(protocol.c_str(), "NEC", 3) != 0) {
        cmd.reply = Reply::InvalidProtocol; return;
    }
    if (!doc["bits"].is<int>() || doc["bits"].as<int>() != 32) {
        cmd.reply = Reply::InvalidBits; return;
    }
    JsonString code = doc["code"].as<JsonString>();
    if (code.isNull() || code.size() == 0 || code.size() > 8) {
        cmd.reply = Reply::InvalidCode; return;
    }
    uint32_t value = 0;
    for (size_t i = 0; i < code.size(); ++i) {
        char ch = code.c_str()[i];
        uint32_t digit;
        if (ch >= '0' && ch <= '9') digit = ch - '0';
        else if (ch >= 'A' && ch <= 'F') digit = ch - 'A' + 10;
        else if (ch >= 'a' && ch <= 'f') digit = ch - 'a' + 10;
        else { cmd.reply = Reply::InvalidCode; return; }
        value = (value << 4) | digit;
    }
    cmd.code = value;
    cmd.reply = Reply::SendIr;
}

bool MqttService::publishReply() {
    // Alternate when both queues have work; never publish inside the callback.
    if (errorCount_ && (!count_ || preferError_)) {
        preferError_ = false;
        return publishQueueFull();
    }
    if (!count_) return true;
    preferError_ = true;
    // Copy before publishing: QoS 1 publish may invoke the receive callback.
    const Command cmd = queue_[head_];
    head_ = (head_ + 1) % MQTT_COMMAND_QUEUE_SIZE;
    --count_;
    const Reply reply = cmd.reply;
#if !defined(IR_REMOTE_C3_MQTT_ENABLED) || defined(IR_REMOTE_C3_RESTORE_ENABLED)
    char encoded[RESTORE_MAX_STEPS * 12 + 1] = {};
#endif
    Serial.printf("MQTT processing id=%s wait=%lu ms depth=%u\n", cmd.id,
        millis() - cmd.queuedAt, static_cast<unsigned>(count_));
    JsonDocument doc;
    doc["request_id"] = cmd.id;
    doc["success"] = reply == Reply::Pong;
    if (reply == Reply::Pong) {
        doc["action"] = "pong";
        doc["boot_id"] = bootId_;
        doc["uptime"] = millis() / 1000UL;
        doc["free_heap"] = ESP.getFreeHeap();
        doc["wifi_rssi"] = WiFi.RSSI();
    } else if (reply == Reply::SendIr) {
        bool duplicate = false;
        bool conflict = false;
        for (const auto& entry : sent_) {
            if (strcmp(entry.id, cmd.id) == 0) {
                duplicate = true;
                conflict = entry.restore || entry.code != cmd.code;
                break;
            }
        }
        if (conflict) {
            doc["action"] = "error";
            doc["error"] = "request_id_conflict";
        } else {
            if (!duplicate) {
                ir_.sendNec(cmd.code);
                ++executed_;
                memcpy(sent_[nextSent_].id, cmd.id, strlen(cmd.id) + 1);
                sent_[nextSent_].code = cmd.code;
                sent_[nextSent_].restore = false;
                nextSent_ = (nextSent_ + 1) % CACHE_SIZE;
                Serial.printf("MQTT IR sent: NEC %08lX\n", static_cast<unsigned long>(cmd.code));
            } else {
                ++duplicates_;
                Serial.println("MQTT duplicate IR command; transmission skipped");
            }
            doc["success"] = true;
            doc["action"] = "send_ir";
            doc["duplicate"] = duplicate;
            // Include command identity in the ACK so another authorized
            // backend observing the same broker can build its own history.
            char codeHex[9];
            snprintf(codeHex, sizeof(codeHex), "%08lX", static_cast<unsigned long>(cmd.code));
            doc["protocol"] = "NEC";
            doc["bits"] = 32;
            doc["code"] = codeHex;
        }
#if !defined(IR_REMOTE_C3_MQTT_ENABLED) || defined(IR_REMOTE_C3_RESTORE_ENABLED)
    } else if (reply == Reply::SaveRestore) {
        const RestorePlan plan = pendingRestore_;
        restorePending_ = false;
        bool duplicate = false;
        for (const auto& entry : sent_) {
            if (strcmp(entry.id, cmd.id) == 0) { duplicate = true; break; }
        }
        if (duplicate) {
            doc["action"] = "error";
            doc["error"] = "request_id_conflict";
        } else if (!restore_.saveSteps(plan)) {
            doc["action"] = "error";
            doc["error"] = "restore_storage_error";
        } else {
            memcpy(sent_[nextSent_].id, cmd.id, strlen(cmd.id) + 1);
            sent_[nextSent_].restore = true;
            sent_[nextSent_].code = 0;
            nextSent_ = (nextSent_ + 1) % CACHE_SIZE;
            doc["success"] = true;
            doc["action"] = "save_restore";
            doc["enabled"] = restore_.plan().enabled;
            Serial.println("MQTT restore plan synchronized");
        }
    } else if (reply == Reply::GetRestore || reply == Reply::ConfigureRestore || reply == Reply::ClearRestore) {
        const bool write = reply != Reply::GetRestore;
        bool duplicate = false;
        if (write) {
            for (const auto& entry : sent_) {
                if (strcmp(entry.id, cmd.id) == 0) { duplicate = true; break; }
            }
        }
        const char* error = nullptr;
        if (duplicate) error = "request_id_conflict";
        else if (write && restore_.busy()) error = "restore_busy";
        else if (write && !restore_.storageReady()) error = "restore_storage_error";
        else if (reply == Reply::ConfigureRestore && (cmd.code & 0x10000UL) && !restore_.plan().count)
            error = "restore_no_plan";
        else if (reply == Reply::ConfigureRestore &&
                 !restore_.configure((cmd.code & 0x10000UL) != 0, static_cast<uint16_t>(cmd.code)))
            error = "restore_storage_error";
        else if (reply == Reply::ClearRestore && !restore_.clear())
            error = "restore_storage_error";

        if (error) {
            doc["action"] = "error";
            doc["error"] = error;
        } else {
            if (write) {
                memcpy(sent_[nextSent_].id, cmd.id, strlen(cmd.id) + 1);
                sent_[nextSent_].restore = true;
                sent_[nextSent_].code = 0;
                nextSent_ = (nextSent_ + 1) % CACHE_SIZE;
            }
            const auto& plan = restore_.plan();
            if (!RestoreService::encodeSteps(plan, encoded, sizeof(encoded))) return false;
            doc["success"] = true;
            doc["action"] = reply == Reply::GetRestore ? "get_restore" :
                reply == Reply::ConfigureRestore ? "configure_restore" : "clear_restore";
            doc["enabled"] = plan.enabled;
            doc["boot_delay_ms"] = plan.boot_delay_ms;
            doc["steps"] = encoded;
            doc["storage_ready"] = restore_.storageReady();
            doc["file_status"] = restore_.fileStatus();
            doc["boot_status"] = restore_.bootStatus();
            doc["steps_sent"] = restore_.sent();
            doc["boot_steps"] = restore_.bootCount();
            if (write) Serial.println("MQTT restore settings saved");
        }
#endif
    } else {
        doc["action"] = "error";
        switch (reply) {
            case Reply::InvalidProtocol: doc["error"] = "unsupported_protocol"; break;
            case Reply::InvalidBits: doc["error"] = "invalid_bits"; break;
            case Reply::InvalidRestore: doc["error"] = "invalid_restore"; break;
            case Reply::ProbeBusy: doc["error"] = "ota_probe_busy"; break;
            case Reply::RestoreBusy: doc["error"] = "restore_busy"; break;
            case Reply::InvalidCode: doc["error"] = "invalid_code"; break;
            case Reply::UnknownAction: doc["error"] = "unknown_action"; break;
            default: doc["error"] = "invalid_action"; break;
        }
    }
    // Full restore snapshot (8 compact steps) plus 64-byte request ID fits.
    char payload[416];
    if (doc.overflowed() || measureJson(doc) >= sizeof(payload)) return false;
    serializeJson(doc, payload, sizeof(payload));
    if (!mqtt_.publish(active_.topic_prefix + "response", payload, false, 1)) return false;
    Serial.printf("MQTT response published id=%s\n", cmd.id);
    logQueueStats();
    return true;
}

bool MqttService::publishQueueFull() {
    const Rejected entry = errors_[errorHead_];
    errorHead_ = (errorHead_ + 1) % MQTT_ERROR_QUEUE_SIZE;
    --errorCount_;
    // IDs are validated ASCII alphanumeric, hyphen or underscore.
    char payload[160];
    const int n = snprintf(payload, sizeof(payload),
        "{\"request_id\":\"%s\",\"success\":false,\"action\":\"error\",\"error\":\"queue_full\"}", entry.id);
    if (n < 0 || static_cast<size_t>(n) >= sizeof(payload) ||
        !mqtt_.publish(active_.topic_prefix + "response", payload, false, 1)) {
        ++lostErrorReplies_;
        return false;
    }
    ++errorReplies_;
    Serial.printf("MQTT queue_full response published id=%s\n", entry.id);
    logQueueStats();
    return true;
}

void MqttService::logQueueStats() {
    Serial.printf("MQTT queue stats: accepted=%lu executed_ir=%lu duplicates=%lu dropped=%lu depth=%u rejected=%lu error_replies=%lu error_lost=%lu error_depth=%u\n",
        static_cast<unsigned long>(accepted_), static_cast<unsigned long>(executed_),
        static_cast<unsigned long>(duplicates_), static_cast<unsigned long>(dropped_),
        static_cast<unsigned>(count_), static_cast<unsigned long>(rejected_),
        static_cast<unsigned long>(errorReplies_), static_cast<unsigned long>(lostErrorReplies_),
        static_cast<unsigned>(errorCount_));
}

void MqttService::scheduleRetry() {
    nextAttempt_ = millis() + retryMs_;
    retryMs_ = min(retryMs_ * 2UL, MAX_RETRY_MS);
}

const char* MqttService::status() {
    if (pausedForOta_) return "paused_ota";
    const auto& c = config_.mqtt();
    if (!c.enabled || !c.tls) return "disabled";
    if (WiFi.status() != WL_CONNECTED) return "waiting_wifi";
    if (time(nullptr) < MIN_VALID_TIME) return "waiting_time";
    if (configChanged(c)) return "connecting";
    if (mqtt_.connected()) return "connected";
    return attempted_ ? "reconnecting" : "connecting";
}

bool MqttService::pauseForOta() {
    if (!canPauseForOta()) return false;
    if (pausedForOta_) return true;
    pausedForOta_ = true;
    if (configured_) disconnect(true);
    Serial.println("MQTT paused for OTA");
    return true;
}

void MqttService::resumeAfterOta() {
    if (!pausedForOta_) return;
    pausedForOta_ = false;
    attempted_ = false;
    retryMs_ = 5000;
    nextAttempt_ = millis();
    Serial.println("MQTT resumed after OTA");
}


void MqttService::loop() {
    if (pausedForOta_) return;
#if !defined(IR_REMOTE_C3_MQTT_ENABLED) || defined(IR_REMOTE_C3_REMOTE_OTA)
    probe_.expire(millis());
#endif
    const auto& c = config_.mqtt();
    if (configChanged(c)) {
        if (configured_) disconnect(true);
        if (configured_ && (c.host != active_.host || c.port != active_.port ||
            c.client_id != active_.client_id || c.topic_prefix != active_.topic_prefix)) {
            memset(sent_, 0, sizeof(sent_));
            nextSent_ = 0;
        }
        active_ = c;
        configured_ = true;
        attempted_ = false;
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
        bool replyOk = loopOk;
#if defined(IR_REMOTE_C3_MQTT_ENABLED) && !defined(IR_REMOTE_C3_REMOTE_OTA)
        if (loopOk) replyOk = publishReply();
        PERF_REPORT(replyStarted, "mqtt.publishReply", false);
#else
        if (loopOk && probe_.pending()) {
            char response[176];
            replyOk = probe_.reply(response, sizeof(response)) &&
                mqtt_.publish(active_.topic_prefix + "response", response, false, 1);
        } else if (loopOk) {
            replyOk = publishReply();
        }
        PERF_REPORT(replyStarted, "mqtt.publishReply", false);
        if (probe_.rebootRequested()) {
            // The commit may arrive inside the previous QoS 1 publish.
            // Attempt its still-pending receipt before reboot if possible.
            if (replyOk && probe_.pending()) {
                char response[176];
                if (probe_.reply(response, sizeof(response)))
                    mqtt_.publish(active_.topic_prefix + "response", response, false, 1);
            }
            // Commit is irreversible at this point. Even a lost ACK must
            // not prevent reboot; server verifies a new boot ID and version.
            Serial.println("MQTT OTA restarting into verified firmware");
            Serial.flush();
            delay(200);
            ESP.restart();
            return;
        }
#endif
        if (!loopOk || !replyOk) {
            const int mqttError = static_cast<int>(mqtt_.lastError());
            const int returnCode = static_cast<int>(mqtt_.returnCode());
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
            Serial.printf("MQTT failure stage=%s error=%d return_code=%d rssi=%ld wifi_status=%d\n",
                loopOk ? "publishReply" : "client.loop", mqttError, returnCode,
                static_cast<long>(WiFi.RSSI()), static_cast<int>(WiFi.status()));
#else
            char tlsMessage[128] = {};
            const int tlsError = transport_.getLastSSLError(tlsMessage, sizeof(tlsMessage));
            Serial.printf("MQTT failure stage=%s error=%d return_code=%d tls=%d rssi=%ld wifi_status=%d\n",
                loopOk ? "publishReply" : "client.loop", mqttError, returnCode, tlsError,
                static_cast<long>(WiFi.RSSI()), static_cast<int>(WiFi.status()));
#endif
            logHeap("before failure disconnect");
            disconnect();
            Serial.println("MQTT connection lost");
            scheduleRetry();
        }
        return;
    }
    if (static_cast<int32_t>(millis() - nextAttempt_) < 0) return;
    attempted_ = true;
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
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
        Serial.printf("MQTT connect failed; error: %d; return code: %d; free heap: %u\n",
            static_cast<int>(mqtt_.lastError()), static_cast<int>(mqtt_.returnCode()),
            static_cast<unsigned>(ESP.getFreeHeap()));
#else
        char error[128] = {};
        int tlsError = transport_.getLastSSLError(error, sizeof(error));
        Serial.printf("MQTT failed; error: %d; return code: %d; TLS: %d; free heap: %u\n",
            static_cast<int>(mqtt_.lastError()), static_cast<int>(mqtt_.returnCode()),
            tlsError, static_cast<unsigned>(ESP.getFreeHeap()));
       
#endif
        disconnect();
        scheduleRetry();
    }
}
