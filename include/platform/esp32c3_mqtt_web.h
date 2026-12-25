#pragma once
#include <WebServer.h>
#include "services/config_service.h"
#include "services/mqtt_service.h"

void registerC3MqttWeb(WebServer& server, ConfigService& config, MqttService& mqtt);
