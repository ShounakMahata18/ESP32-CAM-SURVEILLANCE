// =============================================================
//  config.h  — Hardware pins & compile-time constants
//  Edit only this file to adapt to your board / preferences.
// =============================================================
#ifndef CONFIG_H
#define CONFIG_H

#include "esp_camera.h"   // needed for framesize_t default below

// ---- WiFi ----
#define WIFI_SSID     "John Doe"
#define WIFI_PASSWORD "doejohn@1234"

// ---- Camera model: AI-Thinker pin map ----
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// ---- Server ----
#define STREAM_PORT  80

// ---- DEFAULT settings (used only on first boot / NVS empty) ----
// After first boot these live in NVS and survive reboots/UI logout.
#define DEFAULT_RESOLUTION   FRAMESIZE_VGA  // live frame size
#define DEFAULT_JPEG_QUALITY 12             // 0(best)..63(worst)
#define DEFAULT_MOTION_ON    false          // motion OFF by default (requirement)

// ---- Motion detection tuning ----
#define MD_GRID_W            32     // detection grid columns
#define MD_GRID_H            24     // detection grid rows
#define MD_PIXEL_THRESHOLD   18     // brightness delta per cell to count "changed"
#define MD_CELL_RATIO        0.04f  // fraction of changed cells to flag a frame
#define MD_CONFIRM_FRAMES    3      // consecutive flagged frames => real motion
#define MD_COOLDOWN_MS       4000   // min gap between saved events
#define MD_BG_ALPHA          0.05f  // background learning rate (0..1)
#define MD_PROCESS_EVERY     2      // run heavy detection every Nth frame (perf)

// ---- SD storage ----
#define SD_MOUNT_RETRY 3
#define CAPTURE_DIR    "/motion"

// ---- NTP (timestamps on captures) ----
#define NTP_SERVER          "pool.ntp.org"
#define GMT_OFFSET_SEC      19800   // IST +5:30  (change for your zone)
#define DAYLIGHT_OFFSET_SEC 0

#endif