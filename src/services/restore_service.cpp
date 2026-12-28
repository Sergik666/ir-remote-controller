#include "services/restore_service.h"
#include <LittleFS.h>
#include <string.h>

namespace {
constexpr char PATH[] = "/restore.bin";
constexpr char TEMP[] = "/restore.tmp";
// Fixed-size, explicitly encoded format. No struct padding or architecture
// dependencies. CRC detects incomplete or corrupted records.
constexpr size_t BODY_SIZE = 10 + RESTORE_MAX_STEPS * 6;
constexpr size_t RECORD_SIZE = BODY_SIZE + 4;
void put16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
}
void put32(uint8_t* p, uint32_t v) {
    for (uint8_t i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
}
uint16_t get16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}
uint32_t get32(const uint8_t* p) {
    uint32_t v = 0;
    for (uint8_t i = 0; i < 4; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
    return v;
}
uint32_t crc32(const uint8_t* p, size_t size) {
    uint32_t crc = 0xFFFFFFFFUL;
    while (size--) {
        crc ^= *p++;
        for (uint8_t i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320UL : 0);
    }
    return ~crc;
}
void encode(const RestorePlan& plan, uint8_t* buf) {
    memset(buf, 0, RECORD_SIZE);
    memcpy(buf, "IRRS", 4);
    buf[4] = 1; // Version.
    buf[5] = plan.enabled ? 1 : 0;
    buf[6] = plan.count;
    put16(buf + 8, plan.boot_delay_ms);
    for (uint8_t i = 0; i < plan.count; ++i) {
        put32(buf + 10 + i * 6, plan.steps[i].code);
        put16(buf + 14 + i * 6, plan.steps[i].delay_ms);
    }
    put32(buf + BODY_SIZE, crc32(buf, BODY_SIZE));
}
bool decode(const uint8_t* buf, RestorePlan& plan) {
    if (memcmp(buf, "IRRS", 4) != 0 || buf[4] != 1 ||
        buf[5] > 1 || buf[6] > RESTORE_MAX_STEPS || buf[7] != 0 ||
        get32(buf + BODY_SIZE) != crc32(buf, BODY_SIZE)) return false;
    RestorePlan candidate;
    candidate.enabled = buf[5] == 1;
    candidate.count = buf[6];
    candidate.boot_delay_ms = get16(buf + 8);
    for (uint8_t i = 0; i < candidate.count; ++i) {
        candidate.steps[i].code = get32(buf + 10 + i * 6);
        candidate.steps[i].delay_ms = get16(buf + 14 + i * 6);
    }
    if (!RestoreService::valid(candidate)) return false;
    plan = candidate;
    return true;
}
} // namespace

bool RestoreService::valid(const RestorePlan& plan) {
    if (plan.count > RESTORE_MAX_STEPS || (plan.enabled && !plan.count) ||
        plan.boot_delay_ms < 1000 || plan.boot_delay_ms > 30000) return false;
    uint32_t total = 0;
    for (uint8_t i = 0; i < plan.count; ++i) {
        if (plan.steps[i].delay_ms > 5000) return false;
        total += plan.steps[i].delay_ms;
    }
    return total <= 8000;
}

void RestoreService::begin(bool storageReady) {
    storageReady_ = storageReady;
    plan_ = RestorePlan{};
    sent_ = bootCount_ = 0;
    bootPowerCode_ = 0;
    busy_ = false;
    fileStatus_ = "unavailable";
    bootStatus_ = "storage_unavailable";
    if (!storageReady_) return;
    // A leftover temporary file is never a committed plan.
    if (!LittleFS.exists(PATH)) {
        fileStatus_ = "missing";
        bootStatus_ = "no_plan";
        Serial.println("RESTORE no saved plan");
        return;
    }
    File file = LittleFS.open(PATH, "r");
    uint8_t buf[RECORD_SIZE];
    const bool readOk = file && file.size() == RECORD_SIZE &&
        file.read(buf, sizeof(buf)) == sizeof(buf);
    if (file) file.close();
    if (!readOk || !decode(buf, plan_)) {
        fileStatus_ = "invalid";
        bootStatus_ = "invalid_plan";
        Serial.println("RESTORE invalid plan; skipped");
        return;
    }
    fileStatus_ = "valid";
    if (!plan_.enabled) {
        bootStatus_ = "disabled";
        Serial.println("RESTORE disabled");
        return;
    }
    bootCount_ = plan_.count;
    due_ = static_cast<uint32_t>(millis()) + plan_.boot_delay_ms + plan_.steps[0].delay_ms;
    busy_ = true;
    bootStatus_ = "waiting";
    Serial.printf("RESTORE scheduled: %u steps, boot wait=%u ms\n",
                  static_cast<unsigned>(bootCount_), static_cast<unsigned>(plan_.boot_delay_ms));
}

void RestoreService::loop() {
    if (!busy_ || static_cast<int32_t>(static_cast<uint32_t>(millis()) - due_) < 0) return;
    bootStatus_ = "running";
    const RestoreStep& step = plan_.steps[sent_];
    ir_.sendNec(step.code);
    if (step.code == 0x00FFA25DUL || step.code == 0x00FFE21DUL) bootPowerCode_ = step.code;
    ++sent_;
    Serial.printf("RESTORE IR sent %u/%u: NEC %08lX\n",
                  static_cast<unsigned>(sent_), static_cast<unsigned>(bootCount_),
                  static_cast<unsigned long>(step.code));
    if (sent_ == bootCount_) {
        busy_ = false;
        bootStatus_ = "transmitted";
        Serial.println("RESTORE complete");
    } else {
        // Delay from the end of the preceding transmission, never busy-wait.
        due_ = static_cast<uint32_t>(millis()) + plan_.steps[sent_].delay_ms;
    }
}

bool RestoreService::save(const RestorePlan& plan) {
    if (!storageReady_ || busy_ || !valid(plan)) return false;
    uint8_t next[RECORD_SIZE];
    encode(plan, next);
    if (strcmp(fileStatus_, "valid") == 0) {
        uint8_t old[RECORD_SIZE];
        encode(plan_, old);
        if (memcmp(old, next, RECORD_SIZE) == 0) return true; // No flash write.
    }
    File file = LittleFS.open(TEMP, "w");
    if (!file) return false;
    const size_t written = file.write(next, sizeof(next));
    file.close();
    // Read back before atomic LittleFS rename. Never remove the previous
    // committed record first, including when the new record disables restore.
    File verify = LittleFS.open(TEMP, "r");
    uint8_t check[RECORD_SIZE];
    const bool ok = written == sizeof(next) && verify &&
        verify.size() == sizeof(check) && verify.read(check, sizeof(check)) == sizeof(check) &&
        memcmp(next, check, sizeof(next)) == 0;
    if (verify) verify.close();
    if (!ok || !LittleFS.rename(TEMP, PATH)) {
        LittleFS.remove(TEMP);
        return false;
    }
    plan_ = plan;
    fileStatus_ = "valid";
    Serial.println("RESTORE plan saved; applies on next boot");
    return true;
}

// Compact MQTT encoding: each step is 8 hex code digits + 4 hex delay
// digits. At most 96 characters, no nested JSON or extra MQTT buffer needed.
bool RestoreService::decodeSteps(const char* encoded, size_t length, RestorePlan& plan) {
    if (!encoded || !length || length % 12 || length > RESTORE_MAX_STEPS * 12) return false;
    RestorePlan candidate;
    candidate.count = static_cast<uint8_t>(length / 12);
    candidate.enabled = true;
    for (uint8_t i = 0; i < candidate.count; ++i) {
        uint32_t code = 0;
        uint16_t delay = 0;
        for (uint8_t j = 0; j < 12; ++j) {
            const char ch = encoded[i * 12 + j];
            uint8_t digit;
            if (ch >= '0' && ch <= '9') digit = ch - '0';
            else if (ch >= 'A' && ch <= 'F') digit = ch - 'A' + 10;
            else if (ch >= 'a' && ch <= 'f') digit = ch - 'a' + 10;
            else return false;
            if (j < 8) code = (code << 4) | digit;
            else delay = static_cast<uint16_t>((delay << 4) | digit);
        }
        candidate.steps[i].code = code;
        candidate.steps[i].delay_ms = delay;
    }
    if (!valid(candidate)) return false;
    plan = candidate;
    return true;
}

bool RestoreService::saveSteps(const RestorePlan& steps) {
    RestorePlan next = steps;
    // Only the local setting controls whether restore actually runs and the
    // boot wait. Cloud sync can populate a disabled plan, never enable it.
    next.enabled = plan_.enabled;
    next.boot_delay_ms = plan_.boot_delay_ms;
    if (!next.count) return false;
    return save(next);
}

// Settings changes never replay IR or replace the current stored steps.
bool RestoreService::configure(bool enabled, uint16_t bootDelayMs) {
    RestorePlan next = plan_;
    next.enabled = enabled;
    next.boot_delay_ms = bootDelayMs;
    return save(next);
}

bool RestoreService::clear() {
    RestorePlan next;
    next.boot_delay_ms = plan_.boot_delay_ms;
    return save(next);
}

bool RestoreService::encodeSteps(const RestorePlan& plan, char* encoded, size_t capacity) {
    if (!encoded || !valid(plan) || capacity < static_cast<size_t>(plan.count) * 12 + 1) return false;
    constexpr char hex[] = "0123456789ABCDEF";
    size_t at = 0;
    for (uint8_t i = 0; i < plan.count; ++i) {
        for (int shift = 28; shift >= 0; shift -= 4)
            encoded[at++] = hex[(plan.steps[i].code >> shift) & 0xF];
        for (int shift = 12; shift >= 0; shift -= 4)
            encoded[at++] = hex[(plan.steps[i].delay_ms >> shift) & 0xF];
    }
    encoded[at] = '\0';
    return true;
}
