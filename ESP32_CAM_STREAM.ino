#include "config.h"
#include "camera_setup.h"
#include "wifi_setup.h"
#include "stream_server.h"
#include "sd_storage.h"
#include "metrics.h"

void setup() {
    Serial.begin(115200);
    Serial.setDebugOutput(true);
    delay(1000);

    Serial.println("\n=== ESP32-CAM Modular Stream ===");

    // Step 1: Camera
    if (!initCamera()) {
        Serial.println("FATAL: Camera failed. Halting.");
        while (true) delay(1000);
    }

    // Step 2: WiFi
    if (!initWiFi()) {
        Serial.println("FATAL: WiFi failed. Halting.");
        while (true) delay(1000);
    }

    // Step 3: Init SD card
    if (!initSD()) Serial.println("WARN: SD unavailable - captures disabled");

    // Step 4: start metrics
    metricsInit();

    // Step 5: Start dual-core streaming server
    startStreamServer();

    Serial.println("Setup complete. Open the IP in your browser.");
}

void loop() {
    // Nothing here! All work happens in FreeRTOS tasks.
    delay(10000);
}