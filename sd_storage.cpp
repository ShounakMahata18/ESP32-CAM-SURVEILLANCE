// =============================================================
//  sd_storage.cpp
//  Uses SD_MMC in 1-bit mode (reliable on AI-Thinker; frees pins).
//  Filenames are timestamp-based so they sort chronologically.
// =============================================================
#include "sd_storage.h"
#include "config.h"
#include "FS.h"
#include "SD_MMC.h"
#include "time.h"

static bool sdReady = false;

bool initSD() {
    for (int i = 0; i < SD_MOUNT_RETRY; i++) {
        if (SD_MMC.begin("/sdcard", true)) {       // true => 1-bit mode
            if (SD_MMC.cardType() == CARD_NONE) {
                Serial.println("No SD card present");
                return false;
            }
            if (!SD_MMC.exists(CAPTURE_DIR)) SD_MMC.mkdir(CAPTURE_DIR);
            sdReady = true;
            Serial.printf("SD mounted (%lluMB)\n", SD_MMC.cardSize() / (1024 * 1024));
            return true;
        }
        Serial.println("SD mount retry...");
        delay(300);
    }
    Serial.println("SD mount FAILED");
    return false;
}

bool sdAvailable() { return sdReady; }

bool saveMotionFrame(const uint8_t *buf, size_t len, char *outName, size_t outSz) {
    if (!sdReady) return false;

    struct tm ti;
    char fname[64];
    if (getLocalTime(&ti)) {
        // M_YYYYMMDD_HHMMSS.jpg  — sortable + readable
        snprintf(fname, sizeof(fname), "%s/M_%04d%02d%02d_%02d%02d%02d.jpg",
                 CAPTURE_DIR, ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
                 ti.tm_hour, ti.tm_min, ti.tm_sec);
    } else {
        snprintf(fname, sizeof(fname), "%s/M_%lu.jpg", CAPTURE_DIR, millis());
    }

    File f = SD_MMC.open(fname, FILE_WRITE);
    if (!f) return false;
    size_t w = f.write(buf, len);
    f.close();
    if (w != len) return false;

    if (outName) {
        const char *base = strrchr(fname, '/');
        strncpy(outName, base ? base + 1 : fname, outSz);
    }
    Serial.printf("Saved %s\n", fname);
    return true;
}

bool deleteCapture(const char *filename) {
    if (!sdReady || !filename || strstr(filename, "..")) return false;
    char path[80];
    snprintf(path, sizeof(path), "%s/%s", CAPTURE_DIR, filename);
    if (SD_MMC.exists(path)) {
        Serial.printf("Deleted %s\n", path);
        return SD_MMC.remove(path);
    }
    return false;
}