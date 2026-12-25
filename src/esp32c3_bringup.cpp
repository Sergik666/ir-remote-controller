#if defined(IR_REMOTE_ESP32C3_BRINGUP)
#include <Arduino.h>
#include <esp_ota_ops.h>

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error This diagnostic is only intended for ESP32-C3.
#endif

static void printPartition(const char* name, const esp_partition_t* partition) {
    if (partition) {
        Serial.printf("%s: %s, address=0x%08lx, size=%lu B\n",
                      name, partition->label,
                      (unsigned long)partition->address,
                      (unsigned long)partition->size);
    } else {
        Serial.printf("%s: none\n", name);
    }
}

static void printInfo() {
    Serial.println("\nIR Remote Controller - ESP32-C3 bring-up");
    Serial.printf("Chip: %s, revision=%u, cores=%u\n",
                  ESP.getChipModel(), (unsigned)ESP.getChipRevision(),
                  (unsigned)ESP.getChipCores());
    Serial.printf("CPU: %u MHz; SDK: %s\n",
                  (unsigned)ESP.getCpuFreqMHz(), ESP.getSdkVersion());
    Serial.printf("Flash: %lu B\n", (unsigned long)ESP.getFlashChipSize());
    printPartition("Running", esp_ota_get_running_partition());
    printPartition("Next OTA", esp_ota_get_next_update_partition(nullptr));
}

void setup() {
    Serial.begin(115200);
    delay(2000);
    printInfo();
}

void loop() {
    static unsigned long cycles = 0;
    if (++cycles % 3 == 0) printInfo();
    Serial.printf("uptime=%lu s heap=%lu min_heap=%lu max_block=%lu\n",
                  (unsigned long)(millis() / 1000),
                  (unsigned long)ESP.getFreeHeap(),
                  (unsigned long)ESP.getMinFreeHeap(),
                  (unsigned long)ESP.getMaxAllocHeap());
    delay(5000);
}

#endif
