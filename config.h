#ifndef CONFIG_H
#define CONFIG_H

// Wifi Credentials
#define WIFI_SSID     "John Doe"
#define WIFI_PASSWORD "doejohn@1234"

// Camera Model
#define CAMERA_MODEL_AI_THINKER

// Camera Pin definitions 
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

// Stream settings
#define STREAM_PORT  80
#define JPEG_QUALITY 12 // Range 0(best) - 63(worst)
#define FRAME_SIZE   FRAMESIZE_VGA
#define FB_COUNT     2

// ---- Motion detection tuning ----
// Detection runs on a downscaled grayscale grid (GRID_W x GRID_H cells)
#define MD_GRID_W            32   // horizontal cells
#define MD_GRID_H            24   // vertical cells
#define MD_PIXEL_THRESHOLD   18   // per-cell brightness delta to count as "changed"
#define MD_CELL_RATIO        0.04 // fraction of cells changed to flag a frame
#define MD_CONFIRM_FRAMES    3    // consecutive flagged frames before triggering
#define MD_COOLDOWN_MS       4000 // min gap between saved events
#define MD_BG_ALPHA          0.05 // background model learning rate (0..1)

// ---- SD card ----
#define SD_MOUNT_RETRY 3
#define CAPTURE_DIR    "/motion"

// ---- NTP ----
#define NTP_SERVER  "pool.ntp.org"
#define GMT_OFFSET_SEC      19800   // IST = +5:30
#define DAYLIGHT_OFFSET_SEC 0

#endif