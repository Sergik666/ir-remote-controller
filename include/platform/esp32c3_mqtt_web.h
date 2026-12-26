#pragma once
#include <WebServer.h>
#include "services/config_service.h"
#include "services/mqtt_service.h"

#if defined(IR_REMOTE_C3_LOCAL_OTA)
#include "services/ota_service.h"
void registerC3MqttWeb(WebServer& server, ConfigService& config, MqttService& mqtt, OtaService& ota);
#else
void registerC3MqttWeb(WebServer& server, ConfigService& config, MqttService& mqtt);
#endif
