// =============================================================
//  stream_server.cpp
//  Responsibilities:
//   * captureTask (Core 0): grab frames -> motion detect ->
//     save on event -> publish latest frame for streaming.
//   * HTTP server (Core 1): serves UI + REST API + MJPEG stream.
//  All persistent state goes through settings.* so it survives
//  reboots and browser logout.
// =============================================================
#include "stream_server.h"
#include "config.h"
#include "settings.h"
#include "camera_setup.h"
#include "motion_detect.h"
#include "sd_storage.h"
#include "metrics.h"
#include "web_ui.h"
#include "esp_camera.h"
#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "FS.h"
#include "SD_MMC.h"

// ---- Shared "latest frame" between capture task and stream ----
typedef struct { uint8_t *buf; size_t len; } frame_t;
static frame_t           latestFrame = { nullptr, 0 };
static SemaphoreHandle_t frameMutex;
static httpd_handle_t    server = nullptr;

// Stream is only active while a client toggled it ON in the UI.
// (Motion runs independently based on persisted setting.)
static volatile bool streamEnabled = false;

// ---- MJPEG boundary constants ----
#define BOUNDARY "frameboundary"
static const char* STREAM_TYPE  = "multipart/x-mixed-replace;boundary=" BOUNDARY;
static const char* STREAM_BOUND = "\r\n--" BOUNDARY "\r\n";
static const char* STREAM_PART  = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

// -------------------------------------------------------------
//  CAPTURE TASK (Core 0)
// -------------------------------------------------------------
static void captureTask(void *param) {
    uint8_t frameCounter = 0;

    while (true) {
        // Idle if nothing needs frames (saves CPU & camera bandwidth).
        if (!streamEnabled && !motionEnabled()) {
            vTaskDelay(100 / portTICK_PERIOD_MS);
            continue;
        }

        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) { vTaskDelay(20 / portTICK_PERIOD_MS); continue; }

        // --- Motion detection (heavy: only every Nth frame) ---
        if (motionEnabled() && (++frameCounter % MD_PROCESS_EVERY == 0)) {
            if (motionProcess(fb)) {
                char name[64];
                saveMotionFrame(fb->buf, fb->len, name, sizeof(name));
            }
        }

        // --- Publish latest frame for the live stream ---
        if (streamEnabled && xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {
            if (latestFrame.buf) { free(latestFrame.buf); latestFrame.buf = nullptr; }
            latestFrame.buf = (uint8_t *)ps_malloc(fb->len);
            if (latestFrame.buf) {
                memcpy(latestFrame.buf, fb->buf, fb->len);
                latestFrame.len = fb->len;
            } else latestFrame.len = 0;
            xSemaphoreGive(frameMutex);
        }

        esp_camera_fb_return(fb);
        vTaskDelay(1 / portTICK_PERIOD_MS);
    }
}

// -------------------------------------------------------------
//  Small JSON helper
// -------------------------------------------------------------
static esp_err_t sendJson(httpd_req_t *req, const char *json) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_send(req, json, strlen(json));
}

// Read a single query param into out. Returns true if present.
static bool getParam(httpd_req_t *req, const char *key, char *out, size_t sz) {
    char q[64];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK) return false;
    return httpd_query_key_value(q, key, out, sz) == ESP_OK;
}

// -------------------------------------------------------------
//  ROUTE: index page
// -------------------------------------------------------------
static esp_err_t hIndex(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, INDEX_HTML, strlen(INDEX_HTML));
}

// -------------------------------------------------------------
//  ROUTE: MJPEG stream
// -------------------------------------------------------------
static esp_err_t hStream(httpd_req_t *req) {
    if (httpd_resp_set_type(req, STREAM_TYPE) != ESP_OK) return ESP_FAIL;
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    char part[64];
    while (streamEnabled) {
        uint8_t *jpg = nullptr; size_t len = 0;

        if (xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {
            if (latestFrame.buf && latestFrame.len) {
                len = latestFrame.len;
                jpg = (uint8_t *)malloc(len);
                if (jpg) memcpy(jpg, latestFrame.buf, len);
            }
            xSemaphoreGive(frameMutex);
        }
        if (!jpg) { vTaskDelay(20 / portTICK_PERIOD_MS); continue; }

        esp_err_t res = httpd_resp_send_chunk(req, STREAM_BOUND, strlen(STREAM_BOUND));
        if (res == ESP_OK) {
            size_t hl = snprintf(part, sizeof(part), STREAM_PART, len);
            res = httpd_resp_send_chunk(req, part, hl);
        }
        if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)jpg, len);
        free(jpg);

        if (res != ESP_OK) break;          // client disconnected
        vTaskDelay(1 / portTICK_PERIOD_MS);
    }
    return ESP_OK;
}

// -------------------------------------------------------------
//  ROUTE: /api/stream?on=0|1
// -------------------------------------------------------------
static esp_err_t hApiStream(httpd_req_t *req) {
    char v[4] = "";
    getParam(req, "on", v, sizeof(v));
    streamEnabled = (v[0] == '1');

    if (!streamEnabled && xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {
        if (latestFrame.buf) { free(latestFrame.buf); latestFrame.buf = nullptr; latestFrame.len = 0; }
        xSemaphoreGive(frameMutex);
    }
    char out[32];
    snprintf(out, sizeof(out), "{\"stream\":%d}", streamEnabled);
    return sendJson(req, out);
}

// -------------------------------------------------------------
//  ROUTE: /api/motion?on=0|1   (persisted)
// -------------------------------------------------------------
static esp_err_t hApiMotion(httpd_req_t *req) {
    char v[4] = "";
    getParam(req, "on", v, sizeof(v));
    motionSetEnabled(v[0] == '1');
    char out[32];
    snprintf(out, sizeof(out), "{\"motion\":%d}", motionEnabled());
    return sendJson(req, out);
}

// -------------------------------------------------------------
//  ROUTE: /api/resolution?size=VGA   (persisted)
// -------------------------------------------------------------
static esp_err_t hApiResolution(httpd_req_t *req) {
    char v[12] = "";
    getParam(req, "size", v, sizeof(v));

    framesize_t fs = getCameraResolution();
    if      (!strcmp(v, "QVGA")) fs = FRAMESIZE_QVGA;
    else if (!strcmp(v, "CIF"))  fs = FRAMESIZE_CIF;
    else if (!strcmp(v, "VGA"))  fs = FRAMESIZE_VGA;
    else if (!strcmp(v, "SVGA")) fs = FRAMESIZE_SVGA;
    else if (!strcmp(v, "XGA"))  fs = FRAMESIZE_XGA;
    else if (!strcmp(v, "SXGA")) fs = FRAMESIZE_SXGA;
    else if (!strcmp(v, "UXGA")) fs = FRAMESIZE_UXGA;

    bool ok = setCameraResolution(fs);
    if (ok) settingsSetResolution(fs);             // persist

    char out[64];
    snprintf(out, sizeof(out), "{\"ok\":%d,\"size\":\"%s\"}",
             ok, frameSizeName(getCameraResolution()));
    return sendJson(req, out);
}

// -------------------------------------------------------------
//  ROUTE: /api/quality?q=12   (persisted)
// -------------------------------------------------------------
static esp_err_t hApiQuality(httpd_req_t *req) {
    char v[6] = "";
    getParam(req, "q", v, sizeof(v));
    int q = atoi(v);
    bool ok = setCameraQuality(q);
    if (ok) settingsSetJpegQuality(q);             // persist
    char out[40];
    snprintf(out, sizeof(out), "{\"ok\":%d,\"quality\":%d}", ok, q);
    return sendJson(req, out);
}

// -------------------------------------------------------------
//  ROUTE: /api/metrics  (full device state for HUD + UI sync)
// -------------------------------------------------------------
static esp_err_t hApiMetrics(httpd_req_t *req) {
    int c0, c1; cpuLoad(&c0, &c1);
    char out[200];
    snprintf(out, sizeof(out),
        "{\"temp\":%.1f,\"core0\":%d,\"core1\":%d,\"stream\":%d,\"motion\":%d,"
        "\"res\":\"%s\",\"quality\":%d,\"score\":%d,\"sd\":%d}",
        cpuTempC(), c0, c1, streamEnabled, motionEnabled(),
        frameSizeName(getCameraResolution()), settingsJpegQuality(),
        motionLastScore(), sdAvailable());
    return sendJson(req, out);
}

// -------------------------------------------------------------
//  ROUTE: /api/list?offset=&count=   (newest first, paginated)
// -------------------------------------------------------------
static esp_err_t hApiList(httpd_req_t *req) {
    int offset = 0, count = 9;
    char v[12];
    if (getParam(req, "offset", v, sizeof(v))) offset = atoi(v);
    if (getParam(req, "count",  v, sizeof(v))) count  = atoi(v);
    if (count > 24) count = 24;

    if (!sdAvailable()) return sendJson(req, "{\"total\":0,\"files\":[]}");

    File dir = SD_MMC.open(CAPTURE_DIR);
    if (!dir) return sendJson(req, "{\"total\":0,\"files\":[]}");

    // Collect bare filenames (short, fixed-width) into a PSRAM buffer.
    const int MAXFILES = 500;
    char (*names)[40] = (char(*)[40]) ps_malloc(MAXFILES * 40);
    if (!names) { dir.close(); return sendJson(req, "{\"total\":0,\"files\":[]}"); }

    int total = 0;
    for (File f = dir.openNextFile(); f && total < MAXFILES; f = dir.openNextFile()) {
        if (!f.isDirectory()) {
            const char *n = f.name();
            const char *base = strrchr(n, '/'); base = base ? base + 1 : n;
            strncpy(names[total], base, 39); names[total][39] = 0;
            total++;
        }
    }
    dir.close();

    // Sort ascending (== chronological due to naming); we read it in reverse.
    for (int i = 1; i < total; i++) {
        char key[40]; strcpy(key, names[i]);
        int j = i - 1;
        while (j >= 0 && strcmp(names[j], key) > 0) { strcpy(names[j+1], names[j]); j--; }
        strcpy(names[j+1], key);
    }

    String json = "{\"total\":" + String(total) + ",\"files\":[";
    int added = 0;
    for (int i = total - 1 - offset; i >= 0 && added < count; i--, added++) {
        if (added) json += ",";
        json += "\""; json += names[i]; json += "\"";
    }
    json += "]}";
    free(names);
    return sendJson(req, json.c_str());
}

// -------------------------------------------------------------
//  ROUTE: /api/img?f=NAME  (serve one capture)
// -------------------------------------------------------------
static esp_err_t hApiImg(httpd_req_t *req) {
    char fn[48] = "";
    getParam(req, "f", fn, sizeof(fn));
    if (!fn[0] || strstr(fn, "..")) { httpd_resp_send_404(req); return ESP_FAIL; }

    char path[80];
    snprintf(path, sizeof(path), "%s/%s", CAPTURE_DIR, fn);
    File f = SD_MMC.open(path);
    if (!f) { httpd_resp_send_404(req); return ESP_FAIL; }

    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    char buf[1024]; size_t n;
    while ((n = f.read((uint8_t *)buf, sizeof(buf))) > 0)
        if (httpd_resp_send_chunk(req, buf, n) != ESP_OK) { f.close(); return ESP_FAIL; }
    f.close();
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

// -------------------------------------------------------------
//  ROUTE: /api/delete?f=NAME
// -------------------------------------------------------------
static esp_err_t hApiDelete(httpd_req_t *req) {
    char fn[48] = "";
    getParam(req, "f", fn, sizeof(fn));
    bool ok = deleteCapture(fn);
    char out[32];
    snprintf(out, sizeof(out), "{\"ok\":%d}", ok);
    return sendJson(req, out);
}

// -------------------------------------------------------------
//  Register helper + server startup
// -------------------------------------------------------------
static void route(const char *uri, esp_err_t (*fn)(httpd_req_t *)) {
    httpd_uri_t u = { .uri = uri, .method = HTTP_GET, .handler = fn, .user_ctx = NULL };
    httpd_register_uri_handler(server, &u);
}

void startStreamServer() {
    frameMutex = xSemaphoreCreateMutex();
    motionInit();

    xTaskCreatePinnedToCore(captureTask, "capture", 8192, NULL, 2, NULL, 0);

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port      = STREAM_PORT;
    cfg.core_id          = 1;
    cfg.stack_size       = 10240;
    cfg.max_uri_handlers = 14;
    cfg.lru_purge_enable = true;

    if (httpd_start(&server, &cfg) == ESP_OK) {
        route("/",               hIndex);
        route("/stream",         hStream);
        route("/api/stream",     hApiStream);
        route("/api/motion",     hApiMotion);
        route("/api/resolution", hApiResolution);
        route("/api/quality",    hApiQuality);
        route("/api/metrics",    hApiMetrics);
        route("/api/list",       hApiList);
        route("/api/img",        hApiImg);
        route("/api/delete",     hApiDelete);
        Serial.println("HTTP server started");
    } else {
        Serial.println("HTTP server FAILED");
    }
}