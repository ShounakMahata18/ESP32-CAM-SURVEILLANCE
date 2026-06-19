#include "sd_storage.h"
#include "config.h"
#include "FS.h"
#include "SD_MMC.h"
#include "time.h"

static bool sdReady = false;

bool initSD() {
    // 1-bit mode frees GPIO and is more reliable on AI-Thinker
    for (int i = 0; i < SD_MOUNT_RETRY; i++) {
        if (SD_MMC.begin("/sdcard", true)) {  // true = 1-bit mode
            uint8_t type = SD_MMC.cardType();
            if (type == CARD_NONE) {
                Serial.println("No SD card");
                return false;
            }
            if (!SD_MMC.exists(CAPTURE_DIR)) SD_MMC.mkdir(CAPTURE_DIR);
            sdReady = true;
            Serial.printf("SD mounted. Size: %lluMB\n", SD_MMC.cardSize() / (1024 * 1024));
            return true;
        }
        Serial.println("SD mount retry...");
        delay(300);
    }
    Serial.println("SD mount FAILED");
    return false;
}

bool sdAvailable() {
    return sdReady;
}

bool saveMotionFrame(const uint8_t *buf, size_t len, char *outName, size_t outSz) {
    if (!sdReady) return false;

    struct tm ti;
    char fname[64];
    if (getLocalTime(&ti)) {
        // motion_YYYYMMDD_HHMMSS.jpg  -> sortable + human readable
        snprintf(fname, sizeof(fname), "%s/M_%04d%02d%02d_%02d%02d%02d.jpg",
                 CAPTURE_DIR,
                 ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday,
                 ti.tm_hour, ti.tm_min, ti.tm_sec);
    } else {
        snprintf(fname, sizeof(fname), "%s/M_%lu.jpg", CAPTURE_DIR, millis());
    }

    File f = SD_MMC.open(fname, FILE_WRITE);
    if (!f) {
        Serial.println("SD open failed");
        return false;
    }
    size_t written = f.write(buf, len);
    f.close();

    if (written != len) {
        Serial.println("SD write incomplete");
        return false;
    }
    if (outName) strncpy(outName, fname, outSz);
    Serial.printf("Saved: %s (%u bytes)\n", fname, len);
    return true;
}