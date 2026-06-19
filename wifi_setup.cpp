#include "wifi_setup.h"
#include "config.h"
#include <WiFi.h>
#include "time.h"

bool initWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    WiFi.setSleep(false);

    Serial.print("Connecting to WiFi");
    int retries = 0;
    while (WiFi.status() != WL_CONNECTED && retries < 20) {
        delay(500); Serial.print("."); retries++;
    }
    
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("\nWiFi connection FAILED");
        return false;
    }
    Serial.println("\nWiFi connected!");
    Serial.print("Stream at: http://");
    Serial.println(WiFi.localIP());

    // NTP for timestamping motion captures
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
    Serial.print("Syncing time");
    struct tm ti;
    int t = 0;
    while (!getLocalTime(&ti) && t < 10) {
        delay(500); Serial.print("."); t++;
    }
    Serial.println(getLocalTime(&ti) ? "\nTime synced" : "\nTime sync failed");
    return true;
}