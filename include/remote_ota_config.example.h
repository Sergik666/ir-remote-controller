#pragma once
// Copy to remote_ota_config.h and enter the hostname of the HTTPS IR server.
// Only the hostname; no scheme, port, slash, or MQTT broker domain.
// The default disables remote OTA probing.
constexpr char REMOTE_OTA_HOST[] = "";
