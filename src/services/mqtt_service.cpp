#include "services/mqtt_service.h"
#include "mqtt_root_ca.h"
#include "firmware_version.h"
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
    transport_.setTimeout(MQTT_TRANSPORT_TIMEOUT_MS);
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
    restorePending_ = false;
    probePending_ = probeReady_ = false;
    probe_ = OtaProbeRequest{};
    logQueueStats();
    logHeap("after stop");
}

bool MqttService::publishOnline() {
    JsonDocument doc;
    doc["hardware"] = "Wemos D1 R1";
    doc["platform"] = "ESP8266";
    doc["firmware_version"] = FIRMWARE_VERSION;
    doc["ip_address"] = WiFi.localIP().toString();
    doc["wifi_rssi"] = WiFi.RSSI();
    doc["free_heap"] = ESP.getFreeHeap();
    JsonObject capabilities = doc["capabilities"].to<JsonObject>();
    capabilities["ir_send"] = true;
    capabilities["ir_receive"] = false;
    capabilities["restore_plan"] = true;
    capabilities["restore_admin"] = true;
    capabilities["remote_ota_probe"] = otaProbeConfigured();
    if (lastProbeId_[0]) {
        doc["ota_probe_id"] = lastProbeId_;
        doc["ota_probe_result"] = lastProbeResult_;
        doc["ota_probe_bytes"] = lastProbeBytes_;
    }
    String payload;
    if (doc.overflowed() || !serializeJson(doc, payload)) return false;
    if (!mqtt_.publish(active_.topic_prefix + "info", payload, true, 1)) return false;
    if (!mqtt_.publish(active_.topic_prefix + "availability", "online", true, 1)) return false;
    Serial.println("MQTT device info and availability published");
    return true;
}

static bool probeHex(JsonString v, size_t len) {
    if (v.isNull() || v.size()!=len || strlen(v.c_str())!=len) return false;
    for (size_t i=0;i<len;++i) {
        char c=v.c_str()[i];
        if (!((c>='0'&&c<='9')||(c>='a'&&c<='f'))) return false;
    }
    return true;
}

void MqttService::handleMessage(String& topic, String& payload) {
    if (!topic.startsWith(active_.topic_prefix) ||
        topic.length() != active_.topic_prefix.length() + 7 ||
        !topic.endsWith("command")) return;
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
    const char* action = doc["action"].as<const char*>();
    if (!action) { cmd.reply = Reply::InvalidAction; return; }
    if (strcmp(action,"ota_probe")==0) {
        if (!otaProbeConfigured() || doc.size()!=5 || !probeHex(id,32) ||
            !probeHex(doc["token"].as<JsonString>(),32) ||
            !probeHex(doc["sha256"].as<JsonString>(),64) || !doc["size"].is<uint32_t>() ||
            doc["size"].as<uint32_t>()<4096 || doc["size"].as<uint32_t>()>1044464UL) {
            cmd.reply=Reply::InvalidProbe; return;
        }
        if (probePending_ || strcmp(lastProbeId_,cmd.id)==0 || restore_.busy()) {
            cmd.reply=Reply::ProbeBusy; return;
        }
        memcpy(probe_.id,cmd.id,33);
        memcpy(probe_.token,doc["token"].as<const char*>(),33);
        memcpy(probe_.sha256,doc["sha256"].as<const char*>(),65);
        probe_.size=doc["size"].as<uint32_t>();
        probePending_=true;
        cmd.reply=Reply::OtaProbe;
        return;
    }
    if (strcmp(action, "ping") == 0) { cmd.reply = Reply::Pong; return; }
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
    char encoded[RESTORE_MAX_STEPS * 12 + 1] = {};
    Serial.printf("MQTT processing id=%s wait=%lu ms depth=%u\n", cmd.id,
        millis() - cmd.queuedAt, static_cast<unsigned>(count_));
    JsonDocument doc;
    doc["request_id"] = cmd.id;
    doc["success"] = reply == Reply::Pong;
    if (reply == Reply::Pong) {
        doc["action"] = "pong";
        doc["uptime"] = millis() / 1000UL;
        doc["free_heap"] = ESP.getFreeHeap();
        doc["wifi_rssi"] = WiFi.RSSI();
    } else if (reply == Reply::OtaProbe) {
        if (probePending_ && strcmp(probe_.id,cmd.id)==0 && canPauseForOta()) {
            doc["success"]=true;
            doc["action"]="ota_probe";
            probeReady_=true;
        } else {
            doc["action"]="error";
            doc["error"]="ota_busy";
            probePending_=false;
            probe_=OtaProbeRequest{};
        }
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
        }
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
    } else {
        doc["action"] = "error";
        switch (reply) {
            case Reply::InvalidProbe: doc["error"]="invalid_ota_probe"; break;
            case Reply::ProbeBusy: doc["error"]="ota_busy"; break;
            case Reply::InvalidProtocol: doc["error"] = "unsupported_protocol"; break;
            case Reply::InvalidBits: doc["error"] = "invalid_bits"; break;
            case Reply::InvalidRestore: doc["error"] = "invalid_restore"; break;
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

void MqttService::executeProbe() {
    // Called only after the MQTT acknowledgement was published successfully.
    OtaProbeRequest request=probe_;
    probePending_=probeReady_=false;
    probe_=OtaProbeRequest{};
    memcpy(lastProbeId_,request.id,33);
    lastProbeBytes_=0;
    if (!pauseForOta()) {
        lastProbeResult_="busy";
        // Other local commands may have arrived during the acknowledgement.
        // Report failure without dropping them or opening HTTPS.
        publishOnline();
        return;
    }
    Serial.printf("OTA probe started id=%s heap=%u max_block=%u\n",request.id,ESP.getFreeHeap(),ESP.getMaxFreeBlockSize());
    lastProbeResult_=runOtaProbe(transport_,request,lastProbeBytes_);
    transport_.stop();
    Serial.printf("OTA probe result=%s bytes=%lu\n",lastProbeResult_,static_cast<unsigned long>(lastProbeBytes_));
    resumeAfterOta();
}

void MqttService::loop() {
    if (pausedForOta_) return;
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
        const bool replyOk = loopOk && publishReply();
        PERF_REPORT(replyStarted, "mqtt.publishReply", false);
        if (!loopOk || !replyOk) {
            const int mqttError = static_cast<int>(mqtt_.lastError());
            const int returnCode = static_cast<int>(mqtt_.returnCode());
            char tlsMessage[128] = {};
            const int tlsError = transport_.getLastSSLError(tlsMessage, sizeof(tlsMessage));
            Serial.printf("MQTT failure stage=%s error=%d return_code=%d tls=%d rssi=%ld wifi_status=%d\n",
                loopOk ? "publishReply" : "client.loop", mqttError, returnCode, tlsError,
                static_cast<long>(WiFi.RSSI()), static_cast<int>(WiFi.status()));
            logHeap("before failure disconnect");
            disconnect();
            Serial.println("MQTT connection lost");
            scheduleRetry();
        } else if (probeReady_) {
            executeProbe();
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
        char error[128] = {};
        int tlsError = transport_.getLastSSLError(error, sizeof(error));
        Serial.printf("MQTT failed; error: %d; return code: %d; TLS: %d; free heap: %u\n",
            static_cast<int>(mqtt_.lastError()), static_cast<int>(mqtt_.returnCode()),
            tlsError, static_cast<unsigned>(ESP.getFreeHeap()));
        disconnect();
        scheduleRetry();
    }
}
