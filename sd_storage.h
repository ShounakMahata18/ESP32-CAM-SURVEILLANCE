// =============================================================
//  sd_storage.h — Save, list and delete motion captures.
// =============================================================
#ifndef SD_STORAGE_H
#define SD_STORAGE_H

#include <Arduino.h>

bool initSD();
bool sdAvailable();

// Save a JPEG; outName receives the bare filename (no path).
bool saveMotionFrame(const uint8_t *buf, size_t len, char *outName, size_t outSz);

// Delete one capture by bare filename. Returns true if removed.
bool deleteCapture(const char *filename);

#endif