// =============================================================
//  camera_setup.cpp
//  NOTE: include order matters — esp_camera.h first so the
//        framesize_t type exists before config.h uses it.
// =============================================================
#include "esp_camera.h"
#include "camera_setup.h"
#include "config.h"
#include "settings.h"

static framesize_t currentSize = DEFAULT_RESOLUTION;

bool initCamera() {
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer   = LEDC_TIMER_0;
    config.pin_d0 = Y2_GPIO_NUM;  config.pin_d1 = Y3_GPIO_NUM;
    config.pin_d2 = Y4_GPIO_NUM;  config.pin_d3 = Y5_GPIO_NUM;
    config.pin_d4 = Y6_GPIO_NUM;  config.pin_d5 = Y7_GPIO_NUM;
    config.pin_d6 = Y8_GPIO_NUM;  config.pin_d7 = Y9_GPIO_NUM;
    config.pin_xclk = XCLK_GPIO_NUM;   config.pin_pclk = PCLK_GPIO_NUM;
    config.pin_vsync = VSYNC_GPIO_NUM; config.pin_href = HREF_GPIO_NUM;
    config.pin_sccb_sda = SIOD_GPIO_NUM; config.pin_sccb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn = PWDN_GPIO_NUM;   config.pin_reset = RESET_GPIO_NUM;
    config.xclk_freq_hz = 20000000;
    config.pixel_format = PIXFORMAT_JPEG;

    // Pull saved values from NVS so the camera boots to the last config.
    framesize_t wantRes = settingsResolution();
    int         wantQual = settingsJpegQuality();

    if (psramFound()) {
        config.frame_size   = wantRes;
        config.jpeg_quality = wantQual;
        config.fb_count     = 2;
        config.fb_location  = CAMERA_FB_IN_PSRAM;
        config.grab_mode    = CAMERA_GRAB_LATEST;
        Serial.println("PSRAM found: high-quality settings");
    } else {
        config.frame_size   = FRAMESIZE_SVGA;
        config.jpeg_quality = 15;
        config.fb_count     = 1;
        config.fb_location  = CAMERA_FB_IN_DRAM;
        config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
        Serial.println("No PSRAM: low-resource settings");
    }

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x\n", err);
        return false;
    }
    currentSize = config.frame_size;
    Serial.println("Camera initialized");
    return true;
}

bool setCameraResolution(framesize_t size) {
    sensor_t *s = esp_camera_sensor_get();
    if (!s) return false;
    if (s->set_framesize(s, size) == 0) {
        currentSize = size;
        Serial.printf("Resolution -> %s\n", frameSizeName(size));
        return true;
    }
    return false;
}

bool setCameraQuality(int q) {
    sensor_t *s = esp_camera_sensor_get();
    if (!s) return false;
    if (q < 0)  q = 0;
    if (q > 63) q = 63;
    return s->set_quality(s, q) == 0;
}

framesize_t getCameraResolution() { return currentSize; }

const char* frameSizeName(framesize_t fs) {
    switch (fs) {
        case FRAMESIZE_QVGA: return "QVGA";
        case FRAMESIZE_CIF:  return "CIF";
        case FRAMESIZE_VGA:  return "VGA";
        case FRAMESIZE_SVGA: return "SVGA";
        case FRAMESIZE_XGA:  return "XGA";
        case FRAMESIZE_SXGA: return "SXGA";
        case FRAMESIZE_UXGA: return "UXGA";
        default:             return "?";
    }
}