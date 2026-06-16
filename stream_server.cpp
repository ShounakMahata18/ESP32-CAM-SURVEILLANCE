#include "stream_server.h"
#include "config.h"
#include "esp_camera.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

// ---------- Shared Frame Buffer (between the two cores) ----------
// This struct holds one JPEG frame that the capture task fills
// and the stream task reads.
typedef struct {
    uint8_t *buf;       // pointer to JPEG data (lives in PSRAM)
    size_t   len;       // size of the data
} frame_t;

static frame_t latestFrame = { NULL, 0 };

// A semaphore (mutex) protects the shared frame so both cores
// don't read/write it at the same time (race condition).
static SemaphoreHandle_t frameMutex;

// Handle for the camera HTTP server
static httpd_handle_t streamHttpd = NULL;

// MJPEG stream boundary markers
#define PART_BOUNDARY "123456789000000000000987654321"
static const char* STREAM_CONTENT_TYPE =
    "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char* STREAM_PART =
    "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";


// =========================================================
//  CAPTURE TASK  (runs on CORE 0)
//  Continuously grabs frames and stores the latest one.
// =========================================================
static void captureTask(void *param) {
    while (true) {
        // Grab a frame from the camera
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) {
            Serial.println("Capture failed");
            vTaskDelay(10 / portTICK_PERIOD_MS);
            continue;
        }

        // Lock the shared buffer before modifying it
        if (xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {

            // Free the old frame's copied buffer if it exists
            if (latestFrame.buf) {
                free(latestFrame.buf);
                latestFrame.buf = NULL;
            }

            // Allocate space in PSRAM and copy the new frame.
            // We copy so we can immediately return fb to the driver
            // (keeping the camera pipeline flowing = smooth).
            latestFrame.buf = (uint8_t *)ps_malloc(fb->len);
            if (latestFrame.buf) {
                memcpy(latestFrame.buf, fb->buf, fb->len);
                latestFrame.len = fb->len;
            } else {
                latestFrame.len = 0;
            }

            xSemaphoreGive(frameMutex);   // unlock
        }

        // Return the frame buffer to the driver ASAP
        esp_camera_fb_return(fb);

        // Small yield so other tasks can run
        vTaskDelay(1 / portTICK_PERIOD_MS);
    }
}


// =========================================================
//  STREAM HANDLER  (runs on CORE 1, inside HTTP server task)
//  Sends the latest frame to the connected browser repeatedly.
// =========================================================
static esp_err_t streamHandler(httpd_req_t *req) {
    esp_err_t res = ESP_OK;
    char partBuf[64];

    // Tell the browser this is an MJPEG stream
    res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    if (res != ESP_OK) return res;

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    while (true) {
        uint8_t *jpgBuf = NULL;
        size_t   jpgLen = 0;

        // Lock, copy the latest frame out, unlock quickly
        if (xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {
            if (latestFrame.buf && latestFrame.len > 0) {
                jpgLen = latestFrame.len;
                jpgBuf = (uint8_t *)malloc(jpgLen);
                if (jpgBuf) memcpy(jpgBuf, latestFrame.buf, jpgLen);
            }
            xSemaphoreGive(frameMutex);
        }

        // If no frame yet, wait briefly and retry
        if (!jpgBuf) {
            vTaskDelay(10 / portTICK_PERIOD_MS);
            continue;
        }

        // 1) Send boundary
        res = httpd_resp_send_chunk(req, STREAM_BOUNDARY,
                                    strlen(STREAM_BOUNDARY));

        // 2) Send the JPEG header (with length)
        if (res == ESP_OK) {
            size_t hlen = snprintf(partBuf, sizeof(partBuf),
                                   STREAM_PART, jpgLen);
            res = httpd_resp_send_chunk(req, partBuf, hlen);
        }

        // 3) Send the actual JPEG bytes
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, (const char *)jpgBuf, jpgLen);
        }

        free(jpgBuf);  // free our temporary copy

        // If the client disconnected, stop streaming
        if (res != ESP_OK) {
            Serial.println("Client disconnected");
            break;
        }

        // Control frame rate slightly to avoid flooding
        vTaskDelay(1 / portTICK_PERIOD_MS);
    }

    return res;
}


// =========================================================
//  ROOT PAGE HANDLER  (simple HTML page showing the stream)
// =========================================================
static esp_err_t indexHandler(httpd_req_t *req) {
    const char *html =
        "<!DOCTYPE html><html><head><title>ESP32-CAM</title></head>"
        "<body style='text-align:center;background:#222;color:#fff'>"
        "<h2>ESP32-CAM Live Stream</h2>"
        "<img src='/stream' style='width:auto;max-width:100%;'>"
        "</body></html>";
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, html, strlen(html));
}


// =========================================================
//  PUBLIC FUNCTION: set everything up
// =========================================================
void startStreamServer() {

    // 1) Create the mutex
    frameMutex = xSemaphoreCreateMutex();

    // 2) Launch the CAPTURE task pinned to CORE 0
    //    Parameters: function, name, stack size, param,
    //                priority, handle, CORE number
    xTaskCreatePinnedToCore(
        captureTask,      // task function
        "captureTask",    // name
        4096,             // stack size (bytes)
        NULL,             // parameter
        1,                // priority
        NULL,             // task handle (not needed)
        0                 // CORE 0
    );

    // 3) Start the HTTP server (runs on CORE 1 by default with Arduino)
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = STREAM_PORT;
    config.core_id     = 1;          // pin server to CORE 1
    config.stack_size  = 8192;

    // Define the URL routes
    httpd_uri_t indexUri = {
        .uri      = "/",
        .method   = HTTP_GET,
        .handler  = indexHandler,
        .user_ctx = NULL
    };
    httpd_uri_t streamUri = {
        .uri      = "/stream",
        .method   = HTTP_GET,
        .handler  = streamHandler,
        .user_ctx = NULL
    };

    if (httpd_start(&streamHttpd, &config) == ESP_OK) {
        httpd_register_uri_handler(streamHttpd, &indexUri);
        httpd_register_uri_handler(streamHttpd, &streamUri);
        Serial.println("HTTP stream server started");
    } else {
        Serial.println("Failed to start HTTP server");
    }
}