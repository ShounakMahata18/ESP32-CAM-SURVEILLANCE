// =============================================================
//  wifi_setup.cpp — Connect to WiFi and sync clock (for
//  timestamping motion captures).
// =============================================================
#include "wifi_setup.h"
#include "config.h"
#include <WiFi.h>
#include "time.h"

bool initWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    WiFi.setSleep(false);                 // smoother streaming

    Serial.print("Connecting to WiFi");
    int retries = 0;
    while (WiFi.status() != WL_CONNECTED && retries < 20) {
        delay(500); Serial.print("."); retries++;
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("\nWiFi FAILED");
        return false;
    }
    Serial.print("\nWiFi connected. IP: ");
    Serial.println(WiFi.localIP());

    // Sync time so captures get a real date/time filename.
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
    struct tm ti; int t = 0;
    Serial.print("Syncing time");
    while (!getLocalTime(&ti) && t < 10) { delay(500); Serial.print("."); t++; }
    Serial.println(getLocalTime(&ti) ? "\nTime synced" : "\nTime sync skipped");
    return true;
}