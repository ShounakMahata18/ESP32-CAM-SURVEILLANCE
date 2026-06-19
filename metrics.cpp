// =============================================================
//  metrics.cpp
//  CPU load is estimated with low-priority "idle counter" tasks
//  pinned to each core: they only increment when that core is
//  otherwise free. Comparing against the observed peak rate
//  gives an approximate load percentage. Temperature uses the
//  ESP32 internal sensor (relative accuracy only).
// =============================================================
#include "metrics.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern "C" { uint8_t temprature_sens_read(); }  // SDK typo is intentional

static volatile uint32_t idle0 = 0, idle1 = 0;
static uint32_t lastIdle0 = 0, lastIdle1 = 0, lastTime = 0;

static void idleCounter0(void *p) { for (;;) idle0++; }
static void idleCounter1(void *p) { for (;;) idle1++; }

void metricsInit() {
    xTaskCreatePinnedToCore(idleCounter0, "idle0", 1024, NULL, 0, NULL, 0);
    xTaskCreatePinnedToCore(idleCounter1, "idle1", 1024, NULL, 0, NULL, 1);
    delay(600);                                   // let counters spin up
    lastIdle0 = idle0; lastIdle1 = idle1; lastTime = millis();
}

float cpuTempC() {
    return (temprature_sens_read() - 32.0f) / 1.8f;
}

void cpuLoad(int *c0, int *c1) {
    uint32_t now = millis();
    uint32_t dt = now - lastTime;
    if (dt < 100) { *c0 = *c1 = 0; return; }

    uint32_t d0 = idle0 - lastIdle0, d1 = idle1 - lastIdle1;
    lastIdle0 = idle0; lastIdle1 = idle1; lastTime = now;

    static uint32_t peak0 = 1, peak1 = 1;          // 0% reference
    if (d0 > peak0) peak0 = d0;
    if (d1 > peak1) peak1 = d1;

    *c0 = constrain(100 - (int)((d0 * 100) / peak0), 0, 100);
    *c1 = constrain(100 - (int)((d1 * 100) / peak1), 0, 100);
}