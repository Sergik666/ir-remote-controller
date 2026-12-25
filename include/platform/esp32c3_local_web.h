#pragma once
#include <WebServer.h>
#include "services/ir_service.h"

// Register the shared remote and C3-only read-only settings.
// Server and IRService must outlive the handlers.
void registerC3LocalWeb(WebServer& server, IRService& ir);
