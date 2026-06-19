// metrics.cpp
#include "metrics.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern "C" {
  uint8_t temprature_sens_read();  // internal sensor (note misspelling in SDK)
}

// Idle-tick based load estimation per core.
// We create idle hooks counting; compare against a baseline.
static volatile uint32_t idle0 = 0, idle1 = 0;
static uint32_t lastIdle0 = 0, lastIdle1 = 0, lastTime = 0;
static uint32_t maxTicksPerWindow = 1;

extern "C" bool vApplicationIdleHookCore0() {
    idle0++;
    return true;
}
// FreeRTOS on ESP32 supports per-core idle hooks via core affinity of IDLE task.
// Simpler robust approach: use eTaskGetState / runtime stats not always enabled,
// so we use idle counters sampled by a low-prio task per core.

static void idleCounter0(void *p) {
    for(;;){
        idle0++;
    }
}
static void idleCounter1(void *p) {
    for(;;){
        idle1++;
    }
}

void metricsInit() {
    // Lowest priority tasks pinned to each core; they only run when core is idle.
    xTaskCreatePinnedToCore(idleCounter0, "idle0", 1024, NULL, 0, NULL, 0);
    xTaskCreatePinnedToCore(idleCounter1, "idle1", 1024, NULL, 0, NULL, 1);
    lastTime = millis();
    // Calibrate idle throughput for ~500ms with cores mostly free.
    delay(600);
    lastIdle0 = idle0; lastIdle1 = idle1; lastTime = millis();
}

float cpuTempC() {
    // Raw is in Fahrenheit-ish raw units; convert.
    float f = (float)temprature_sens_read();
    return (f - 32.0f) / 1.8f;
}

void cpuLoad(int *c0, int *c1) {
    uint32_t now = millis();
    uint32_t dt = now - lastTime;
    if (dt < 100) { *c0 = 0; *c1 = 0; return; }

    uint32_t d0 = idle0 - lastIdle0;
    uint32_t d1 = idle1 - lastIdle1;
    lastIdle0 = idle0; lastIdle1 = idle1; lastTime = now;

    // Track peak idle rate => represents 0% load reference.
    static uint32_t peak0 = 1, peak1 = 1;
    if (d0 > peak0) peak0 = d0;
    if (d1 > peak1) peak1 = d1;

    int l0 = 100 - (int)((d0 * 100) / peak0);
    int l1 = 100 - (int)((d1 * 100) / peak1);
    *c0 = constrain(l0, 0, 100);
    *c1 = constrain(l1, 0, 100);
}