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

#endif