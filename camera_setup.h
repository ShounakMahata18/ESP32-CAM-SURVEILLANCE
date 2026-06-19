#ifndef CAMERA_SETUP_H
#define CAMERA_SETUP_H

#include <Arduino.h>
#include "esp_camera.h"

// Initializes the camera. Returns true on success.
bool initCamera();
bool setCameraResolution(framesize_t size);  // dynamic change
framesize_t getCameraResolution();
const char* frameSizeName(framesize_t fs);

#endif