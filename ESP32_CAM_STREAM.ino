// =============================================================
//  ESP32_CAM_STREAM.ino — Entry point.
//  Boot order matters:
//   1. settings  (load persisted config from NVS FIRST)
//   2. camera    (uses saved resolution/quality)
//   3. wifi+ntp
//   4. SD        (for motion captures)
//   5. metrics   (idle-counter tasks)
//   6. server    (capture task + HTTP)
// =============================================================
#include "config.h"
#include "settings.h"
#include "camera_setup.h"
#include "wifi_setup.h"
#include "sd_storage.h"
#include "metrics.h"
#include "stream_server.h"

void setup() {
    Serial.begin(115200);
    Serial.setDebugOutput(true);
    delay(1000);
    Serial.println("\n=== ESP32-CAM Motion Stream ===");

    settingsInit();                       // load persisted settings first

    if (!initCamera()) { Serial.println("FATAL: Camera"); while (1) delay(1000); }
    if (!initWiFi())   { Serial.println("FATAL: WiFi");   while (1) delay(1000); }

    if (!initSD()) Serial.println("WARN: SD unavailable — captures disabled");

    metricsInit();
    startStreamServer();

    Serial.println("Setup complete.");
}

void loop() {
    // All work runs in FreeRTOS tasks.
    delay(10000);
}