#ifndef METRICS_H
#define METRICS_H
#include <Arduino.h>

void metricsInit();
float cpuTempC();
// Returns load 0-100 for core 0 and core 1.
void cpuLoad(int *core0, int *core1);

#endif