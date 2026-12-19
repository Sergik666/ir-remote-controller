#pragma once
struct BootConfig { bool enabled = true; };
extern bool configReady;
class ConfigService {
public:
    bool begin() { return configReady; }
    BootConfig mqtt() const { return BootConfig{}; }
};
