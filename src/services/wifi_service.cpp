#include "services/wifi_service.h"
#include "wifi_config.h"

void WiFiService::begin() {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    connectedHandler = WiFi.onStationModeGotIP(
        [](const WiFiEventStationModeGotIP& event) {
            Serial.println("WiFi connected!");
            Serial.print("IP address: ");
            Serial.println(event.ip);
        }
    );

    disconnectedHandler = WiFi.onStationModeDisconnected(
        [](const WiFiEventStationModeDisconnected& event) {
            Serial.printf(
                "WiFi disconnected. Reason: %u\n",
                static_cast<unsigned>(event.reason)
            );
        }
    );

    Serial.printf("Connecting to WiFi: %s\n", WIFI_SSID);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    lastReconnectAttempt = millis();
}

void WiFiService::loop() {
    if (isConnected()) {
        return;
    }

    unsigned long now = millis();

    if (now - lastReconnectAttempt >= RECONNECT_INTERVAL) {
        lastReconnectAttempt = now;

        Serial.println("Reconnecting to WiFi...");
        WiFi.reconnect();
    }
}

bool WiFiService::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}
