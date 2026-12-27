#pragma once
#include <WebServer.h>
#include "services/restore_service.h"
#include "services/ota_service.h"
void registerC3RestoreWeb(WebServer& server, RestoreService& restore, OtaService& ota);
