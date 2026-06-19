// =============================================================
//  settings.h — Persistent runtime settings (saved in NVS).
//  These survive reboot and browser logout (requirement).
// =============================================================
#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>
#include "esp_camera.h"

// Loads settings from NVS (or defaults from config.h on first boot).
void settingsInit();

// Getters
framesize_t settingsResolution();
int         settingsJpegQuality();
bool        settingsMotionOn();

// Setters (each persists immediately to NVS).
void settingsSetResolution(framesize_t fs);
void settingsSetJpegQuality(int q);
void settingsSetMotionOn(bool on);

#endif