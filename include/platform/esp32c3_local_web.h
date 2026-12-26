#pragma once
#include <WebServer.h>
#include "services/ir_service.h"

// Register the shared remote and C3-only read-only settings.
// Server and IRService must outlive the handlers.
#if defined(IR_REMOTE_C3_LOCAL_OTA)
#include "services/ota_service.h"
void registerC3LocalWeb(WebServer& server, IRService& ir, OtaService& ota);
#else
void registerC3LocalWeb(WebServer& server, IRService& ir);
#endif
