#ifndef MOTION_DETECT_H
#define MOTION_DETECT_H

#include <Arduino.h>
#include "esp_camera.h"

void motionInit();
// Feed a JPEG frame; returns true when a confirmed motion event triggers.
bool motionProcess(camera_fb_t *fb);
void motionSetEnabled(bool en);
bool motionEnabled();
int  motionLastScore();   // % cells changed last frame (for UI/debug)

#endif