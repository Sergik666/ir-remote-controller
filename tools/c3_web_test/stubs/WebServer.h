#pragma once
#include <Arduino.h>
#include <functional>
#include <map>
#include <utility>
#include <vector>
#include <cassert>

#ifndef PROGMEM
#define PROGMEM
#endif

enum HTTPMethod { HTTP_GET, HTTP_POST };
class WebServer {
public:
    using Handler = std::function<void()>;
    std::map<std::pair<String, HTTPMethod>, Handler> handlers;
    std::vector<String> collected;
    Handler fallback;
    String response, type, requestHeader;
    int code = 0;
    unsigned notFound = 0;

    void collectHeaders(const char* keys[], size_t count) {
        for(size_t i=0; i<count; ++i) collected.emplace_back(keys[i]);
    }
    void on(const char* path, HTTPMethod method, Handler handler) {
        assert(handlers.emplace(std::make_pair(String(path), method), handler).second);
    }
    void onNotFound(Handler handler) { fallback = handler; }
    void sendHeader(const char*, const char*) {}
    void send(int status, const char* mime, const String& body) {
        code = status; type = mime; response = body;
    }
    void send_P(int status, const char* mime, const char* body) {
        send(status, mime, body);
    }
    String header(const char* key) const {
        assert(String(key) == "X-IR-Test-Request");
        return requestHeader;
    }
    int request(HTTPMethod method, const String& path, const String& headerValue = "") {
        code = 0; response.clear(); requestHeader = headerValue;
        const auto it=handlers.find(std::make_pair(path, method));
        if(it!=handlers.end()) it->second();
        else { ++notFound; fallback(); }
        assert(code!=0);
        return code;
    }
};
