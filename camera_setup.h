// =============================================================
//  camera_setup.h — Camera init and live runtime adjustments.
// =============================================================
#ifndef CAMERA_SETUP_H
#define CAMERA_SETUP_H

#include <Arduino.h>
#include "esp_camera.h"

bool        initCamera();                       // call once at boot
bool        setCameraResolution(framesize_t s); // change frame size live
bool        setCameraQuality(int q);            // change JPEG quality live
framesize_t getCameraResolution();
const char* frameSizeName(framesize_t fs);

#endif