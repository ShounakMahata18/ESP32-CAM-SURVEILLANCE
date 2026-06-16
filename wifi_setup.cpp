#include "wifi_setup.h"
#include "config.h"
#include <WiFi.h>

bool initWiFi(){
    WiFi.mode(WIFI_STA);                    // Station mode (connect to router)
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    WiFi.setSleep(false);                   // Disable WiFi sleep = smoother stream

    Serial.print("Connecting to WiFi");
    int retries = 0;
    while(WiFi.status() != WL_CONNECTED && retries < 20){
        delay(500);
        Serial.print(".");
        retries++;
    }

    if(WiFi.status() == WL_CONNECTED){
        Serial.println("\nWiFi connected!");
        Serial.print("Stream at: http://");
        Serial.println(WiFi.localIP());
        return true;
    }

    Serial.println("\nWiFi connection FAILED");
    return false;
}