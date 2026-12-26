#pragma once
#if defined(IR_REMOTE_C3_REMOTE_OTA)
#include "services/mqtt_ota_probe.h"

// An inactive application partition only. No filesystem or bootloader writes.
class C3MqttOtaWriter final : public MqttOtaWriter {
public:
    bool begin(uint32_t size) override;
    bool write(uint8_t* data, size_t size) override;
    void cancel() override;
    bool finish() override;
private:
    bool owned_ = false;
    bool headerChecked_ = false;
};
#endif
