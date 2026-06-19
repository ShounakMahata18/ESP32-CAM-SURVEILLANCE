// =============================================================
//  settings.cpp
//  Uses the Arduino Preferences (NVS) library. Each setter
//  writes through to flash so values persist across reboots
//  and independent of any web client being connected.
// =============================================================
#include "settings.h"
#include "config.h"
#include <Preferences.h>

static Preferences prefs;

// Cached copies in RAM so getters are cheap (no flash read each call).
static framesize_t resCache;
static int         qualCache;
static bool        motionCache;

#define NVS_NAMESPACE "camcfg"

void settingsInit() {
    prefs.begin(NVS_NAMESPACE, false);   // read/write

    // getUShort/getInt/getBool return the default if the key is missing.
    resCache    = (framesize_t)prefs.getUShort("res", DEFAULT_RESOLUTION);
    qualCache   = prefs.getInt("qual", DEFAULT_JPEG_QUALITY);
    motionCache = prefs.getBool("motion", DEFAULT_MOTION_ON);

    Serial.printf("Settings loaded: res=%d qual=%d motion=%d\n",
                  resCache, qualCache, motionCache);
}

framesize_t settingsResolution()  { return resCache; }
int         settingsJpegQuality() { return qualCache; }
bool        settingsMotionOn()    { return motionCache; }

void settingsSetResolution(framesize_t fs) {
    resCache = fs;
    prefs.putUShort("res", (uint16_t)fs);
}

void settingsSetJpegQuality(int q) {
    qualCache = q;
    prefs.putInt("qual", q);
}

void settingsSetMotionOn(bool on) {
    motionCache = on;
    prefs.putBool("motion", on);
}