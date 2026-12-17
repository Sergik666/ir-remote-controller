#include "services/wifi_service.h"
#include "wifi_config.h"

void WiFiService::begin() {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);

    const auto previousSleepMode = WiFi.getSleepMode();
    const bool sleepConfigured = WiFi.setSleepMode(WIFI_NONE_SLEEP);

    Serial.printf(
        "WiFi sleep: previous=%d current=%d result=%s\n",
        static_cast<int>(previousSleepMode),
        static_cast<int>(WiFi.getSleepMode()),
        sleepConfigured ? "OK" : "FAIL"
    );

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
    const unsigned long now = millis();

    if (isConnected()) {
        lastReconnectAttempt = now;
        return;
    }

    if (now - lastReconnectAttempt >= RECONNECT_INTERVAL) {
        lastReconnectAttempt = now;

        Serial.printf(
            "WiFi recovery: forcing reconnect, status=%d\n",
            static_cast<int>(WiFi.status())
        );

        WiFi.reconnect();
    }
}

bool WiFiService::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}
