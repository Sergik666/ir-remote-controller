#pragma once
#include <Arduino.h>
#include <WiFiClientSecureBearSSL.h>

struct OtaProbeRequest {
    char id[33] = {};
    char token[33] = {};
    char sha256[65] = {};
    uint32_t size = 0;
};

bool otaProbeConfigured();
const char* runOtaProbe(BearSSL::WiFiClientSecure& transport, const OtaProbeRequest& request, uint32_t& received);
