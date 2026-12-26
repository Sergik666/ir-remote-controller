#pragma once
#include <WebServer.h>
#include "services/ota_service.h"
void registerC3OtaWeb(WebServer& server, OtaService& ota);
