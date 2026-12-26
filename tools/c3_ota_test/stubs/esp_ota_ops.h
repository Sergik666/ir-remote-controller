#pragma once
#include <cstdint>
struct esp_partition_t { const char* label; unsigned size; };
extern esp_partition_t runningPartition, nextPartition;
extern bool hasNext;
inline const esp_partition_t* esp_ota_get_running_partition() { return &runningPartition; }
inline const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { return hasNext ? &nextPartition : nullptr; }
