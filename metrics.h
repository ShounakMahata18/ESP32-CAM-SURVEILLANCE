// =============================================================
//  metrics.h — CPU temperature & per-core load estimation.
// =============================================================
#ifndef METRICS_H
#define METRICS_H
#include <Arduino.h>

void  metricsInit();
float cpuTempC();
void  cpuLoad(int *core0, int *core1);

#endif