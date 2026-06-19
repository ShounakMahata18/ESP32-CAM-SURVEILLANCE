// =============================================================
//  motion_detect.h
// =============================================================
#ifndef MOTION_DETECT_H
#define MOTION_DETECT_H

#include <Arduino.h>
#include "esp_camera.h"

void motionInit();
bool motionProcess(camera_fb_t *fb);  // true => confirmed motion event
void motionSetEnabled(bool en);
bool motionEnabled();
int  motionLastScore();               // % cells changed (for HUD)

#endif