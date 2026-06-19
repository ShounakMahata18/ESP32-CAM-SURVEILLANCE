#ifndef SD_STORAGE_H
#define SD_STORAGE_H

#include <Arduino.h>

bool initSD();
bool sdAvailable();
// Saves a JPEG. Returns true on success. Fills outName with the filename.
bool saveMotionFrame(const uint8_t *buf, size_t len, char *outName, size_t outSz);

#endif