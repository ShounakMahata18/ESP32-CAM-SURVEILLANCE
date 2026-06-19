#include "stream_server.h"
#include "config.h"
#include "esp_camera.h"
#include "esp_http_server.h"
#include "camera_setup.h"
#include "motion_detect.h"
#include "sd_storage.h"
#include "metrics.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "FS.h"
#include "SD_MMC.h"

// ---------- Shared latest frame ----------
typedef struct { uint8_t *buf; size_t len; } frame_t;
static frame_t latestFrame = { NULL, 0 };
static SemaphoreHandle_t frameMutex;
static httpd_handle_t streamHttpd = NULL;

// ---------- Runtime flags ----------
static volatile bool streamEnabled = false;   // toggled from UI
static volatile bool motionPipeline = true;    // motion runs always (independent of stream)

#define PART_BOUNDARY "123456789000000000000987654321"
static const char* STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char* STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

// =========================================================
//  CAPTURE TASK (CORE 0): capture -> motion -> (save) -> publish frame
// =========================================================
static void captureTask(void *param) {
    while (true) {
        // Only grab when needed (stream on OR motion enabled)
        if (!streamEnabled && !motionEnabled()) {
            vTaskDelay(100 / portTICK_PERIOD_MS);
            continue;
        }

        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) { vTaskDelay(20 / portTICK_PERIOD_MS); continue; }

        // ---- Motion detection ----
        if (motionEnabled()) {
            if (motionProcess(fb)) {
                char name[80];
                if (saveMotionFrame(fb->buf, fb->len, name, sizeof(name)))
                    Serial.printf("MOTION saved -> %s\n", name);
            }
        }

        // ---- Publish frame for streaming (only if someone watching) ----
        if (streamEnabled) {
            if (xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {
                if (latestFrame.buf) { free(latestFrame.buf); latestFrame.buf = NULL; }
                latestFrame.buf = (uint8_t *)ps_malloc(fb->len);
                if (latestFrame.buf) {
                    memcpy(latestFrame.buf, fb->buf, fb->len);
                    latestFrame.len = fb->len;
                } else latestFrame.len = 0;
                xSemaphoreGive(frameMutex);
            }
        }

        esp_camera_fb_return(fb);
        vTaskDelay(1 / portTICK_PERIOD_MS);
    }
}

// =========================================================
//  STREAM HANDLER
// =========================================================
static esp_err_t streamHandler(httpd_req_t *req) {
    esp_err_t res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    if (res != ESP_OK) return res;
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    char partBuf[64];
    while (true) {
        if (!streamEnabled) { vTaskDelay(100 / portTICK_PERIOD_MS); continue; }

        uint8_t *jpg = NULL; size_t len = 0;
        if (xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {
            if (latestFrame.buf && latestFrame.len) {
                len = latestFrame.len;
                jpg = (uint8_t *)malloc(len);
                if (jpg) memcpy(jpg, latestFrame.buf, len);
            }
            xSemaphoreGive(frameMutex);
        }
        if (!jpg) { vTaskDelay(20 / portTICK_PERIOD_MS); continue; }

        res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
        if (res == ESP_OK) {
            size_t hl = snprintf(partBuf, sizeof(partBuf), STREAM_PART, len);
            res = httpd_resp_send_chunk(req, partBuf, hl);
        }
        if (res == ESP_OK)
            res = httpd_resp_send_chunk(req, (const char*)jpg, len);

        free(jpg);
        if (res != ESP_OK) { Serial.println("Client disconnected"); break; }
        vTaskDelay(1 / portTICK_PERIOD_MS);
    }
    return res;
}

// =========================================================
//  API: control endpoints
// =========================================================
static esp_err_t sendJson(httpd_req_t *req, const char *json) {
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_send(req, json, strlen(json));
}

// GET /api/stream?on=1
static esp_err_t apiStreamToggle(httpd_req_t *req) {
    char q[32]; char v[8] = "";
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK)
        httpd_query_key_value(q, "on", v, sizeof(v));
    streamEnabled = (v[0] == '1');
    if (!streamEnabled) {  // free buffer when stopping
        if (xSemaphoreTake(frameMutex, portMAX_DELAY) == pdTRUE) {
            if (latestFrame.buf) { free(latestFrame.buf); latestFrame.buf = NULL; latestFrame.len = 0; }
            xSemaphoreGive(frameMutex);
        }
    }
    char out[48];
    snprintf(out, sizeof(out), "{\"stream\":%d}", streamEnabled ? 1 : 0);
    return sendJson(req, out);
}

// GET /api/motion?on=1
static esp_err_t apiMotionToggle(httpd_req_t *req) {
    char q[32]; char v[8] = "";
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK)
        httpd_query_key_value(q, "on", v, sizeof(v));
    motionSetEnabled(v[0] == '1');
    char out[48];
    snprintf(out, sizeof(out), "{\"motion\":%d}", motionEnabled() ? 1 : 0);
    return sendJson(req, out);
}

// GET /api/resolution?size=VGA
static esp_err_t apiResolution(httpd_req_t *req) {
    char q[40]; char v[12] = "";
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK)
        httpd_query_key_value(q, "size", v, sizeof(v));

    framesize_t fs = getCameraResolution();
    if      (!strcmp(v, "QVGA")) fs = FRAMESIZE_QVGA;
    else if (!strcmp(v, "CIF"))  fs = FRAMESIZE_CIF;
    else if (!strcmp(v, "VGA"))  fs = FRAMESIZE_VGA;
    else if (!strcmp(v, "SVGA")) fs = FRAMESIZE_SVGA;
    else if (!strcmp(v, "XGA"))  fs = FRAMESIZE_XGA;
    else if (!strcmp(v, "SXGA")) fs = FRAMESIZE_SXGA;
    else if (!strcmp(v, "UXGA")) fs = FRAMESIZE_UXGA;

    bool ok = setCameraResolution(fs);
    char out[64];
    snprintf(out, sizeof(out), "{\"ok\":%d,\"size\":\"%s\"}", ok ? 1 : 0, frameSizeName(getCameraResolution()));
    return sendJson(req, out);
}

// GET /api/metrics
static esp_err_t apiMetrics(httpd_req_t *req) {
    int c0, c1; cpuLoad(&c0, &c1);
    float t = cpuTempC();
    char out[160];
    snprintf(out, sizeof(out),
        "{\"temp\":%.1f,\"core0\":%d,\"core1\":%d,\"stream\":%d,\"motion\":%d,"
        "\"res\":\"%s\",\"score\":%d,\"sd\":%d}",
        t, c0, c1, streamEnabled ? 1 : 0, motionEnabled() ? 1 : 0,
        frameSizeName(getCameraResolution()), motionLastScore(), sdAvailable() ? 1 : 0);
    return sendJson(req, out);
}

// =========================================================
//  GALLERY API: paginated list (lazy loading)
//  GET /api/list?offset=0&count=12   (newest first)
// =========================================================
static esp_err_t apiList(httpd_req_t *req) {
    int offset = 0, count = 12;
    char q[48], v[12];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        if (httpd_query_key_value(q, "offset", v, sizeof(v)) == ESP_OK) offset = atoi(v);
        if (httpd_query_key_value(q, "count",  v, sizeof(v)) == ESP_OK) count  = atoi(v);
    }
    if (count > 24) count = 24;

    if (!sdAvailable()) return sendJson(req, "{\"files\":[],\"total\":0}");

    // Collect filenames (filenames are timestamp-sortable; reverse-iterate for newest-first).
    // To keep RAM low, we only buffer names we need.
    File dir = SD_MMC.open(CAPTURE_DIR);
    if (!dir) return sendJson(req, "{\"files\":[],\"total\":0}");

    // First count total
    int total = 0;
    File f = dir.openNextFile();
    // Gather all names into a small dynamic list (filenames are short).
    // For very large dirs consider an index file; OK for typical use.
    static const int MAXFILES = 500;
    char (*names)[40] = (char(*)[40]) ps_malloc(MAXFILES * 40);
    if (!names) { dir.close(); return sendJson(req, "{\"files\":[],\"total\":0}"); }

    while (f && total < MAXFILES) {
        if (!f.isDirectory()) {
            const char *n = f.name();
            const char *base = strrchr(n, '/'); base = base ? base + 1 : n;
            strncpy(names[total], base, 39); names[total][39] = 0;
            total++;
        }
        f = dir.openNextFile();
    }
    dir.close();

    // Sort ascending (lexicographic == chronological due to naming), then read in reverse.
    // simple insertion sort (small N)
    for (int i = 1; i < total; i++) {
        char key[40]; strcpy(key, names[i]);
        int j = i - 1;
        while (j >= 0 && strcmp(names[j], key) > 0) { strcpy(names[j+1], names[j]); j--; }
        strcpy(names[j+1], key);
    }

    // Build JSON for the requested newest-first window
    String json = "{\"total\":" + String(total) + ",\"files\":[";
    int added = 0;
    for (int i = total - 1 - offset; i >= 0 && added < count; i--, added++) {
        if (added) json += ",";
        json += "\"";
        json += names[i];
        json += "\"";
    }
    json += "]}";
    free(names);

    return sendJson(req, json.c_str());
}

// GET /api/img?f=M_xxx.jpg  -> serves one image
static esp_err_t apiImg(httpd_req_t *req) {
    char q[64], fn[48] = "";
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK)
        httpd_query_key_value(q, "f", fn, sizeof(fn));
    if (!fn[0] || strstr(fn, "..")) { httpd_resp_send_404(req); return ESP_FAIL; }

    char path[80];
    snprintf(path, sizeof(path), "%s/%s", CAPTURE_DIR, fn);
    File f = SD_MMC.open(path);
    if (!f) { httpd_resp_send_404(req); return ESP_FAIL; }

    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "max-age=86400");
    char buf[1024];
    size_t n;
    while ((n = f.read((uint8_t*)buf, sizeof(buf))) > 0) {
        if (httpd_resp_send_chunk(req, buf, n) != ESP_OK) { f.close(); return ESP_FAIL; }
    }
    f.close();
    httpd_resp_send_chunk(req, NULL, 0);
    return ESP_OK;
}

// =========================================================
//  INDEX PAGE  (UI in PROGMEM)
// =========================================================
static const char INDEX_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32-CAM</title>
<style>
:root{--bg:#0f1115;--card:#1a1d24;--accent:#4f8cff;--txt:#e6e9ef;--mut:#8b93a7;--ok:#39d98a;--warn:#ff5c5c}
*{box-sizing:border-box;margin:0;font-family:system-ui,Segoe UI,Roboto,sans-serif}
body{background:var(--bg);color:var(--txt)}
header{position:sticky;top:0;background:#13161c;border-bottom:1px solid #232732;padding:10px 16px;z-index:5}
.metrics{display:flex;gap:14px;flex-wrap:wrap;align-items:center;font-size:13px}
.metric{background:var(--card);padding:6px 12px;border-radius:8px;display:flex;gap:6px;align-items:center}
.metric b{color:var(--accent)}
.tabs{display:flex;gap:8px;margin-top:10px}
.tab{background:var(--card);border:1px solid #232732;color:var(--mut);padding:8px 16px;border-radius:8px;cursor:pointer;font-size:14px}
.tab.active{color:#fff;border-color:var(--accent);background:#1f2733}
main{padding:16px;max-width:1100px;margin:0 auto}
.controls{display:flex;gap:10px;flex-wrap:wrap;margin-bottom:14px;align-items:center}
button{background:var(--accent);border:0;color:#fff;padding:9px 16px;border-radius:8px;cursor:pointer;font-size:14px}
button.off{background:#2a2f3a}
select{background:var(--card);color:var(--txt);border:1px solid #2a2f3a;padding:8px;border-radius:8px}
#stage{background:#000;border-radius:12px;overflow:hidden;display:flex;justify-content:center;align-items:center;min-height:300px}
#stage img{max-width:100%;display:block}
.placeholder{color:var(--mut);padding:60px;text-align:center}
.gallery{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:12px}
.shot{background:var(--card);border-radius:10px;overflow:hidden;border:1px solid #232732}
.shot img{width:100%;height:120px;object-fit:cover;display:block;background:#000}
.shot .cap{padding:6px 8px;font-size:12px;color:var(--mut)}
.hidden{display:none}
.dot{width:8px;height:8px;border-radius:50%;background:var(--warn)}
.dot.on{background:var(--ok)}
#loadMore{margin:18px auto;display:block}
.bar{width:60px;height:6px;background:#2a2f3a;border-radius:3px;overflow:hidden}
.bar i{display:block;height:100%;background:var(--accent)}
</style></head><body>
<header>
  <div class="metrics">
    <div class="metric">🌡 <b id="temp">--</b>°C</div>
    <div class="metric">CPU0 <div class="bar"><i id="b0"></i></div><b id="c0">--</b>%</div>
    <div class="metric">CPU1 <div class="bar"><i id="b1"></i></div><b id="c1">--</b>%</div>
    <div class="metric">Res <b id="res">--</b></div>
    <div class="metric">SD <div class="dot" id="sd"></div></div>
    <div class="metric">Motion <div class="dot" id="md"></div> <span id="score">0</span>%</div>
  </div>
  <div class="tabs">
    <div class="tab active" data-t="live">Live Stream</div>
    <div class="tab" data-t="gallery">Motion Gallery</div>
  </div>
</header>
<main>
  <section id="live">
    <div class="controls">
      <button id="streamBtn" class="off">▶ Start Stream</button>
      <button id="motionBtn">Motion: ON</button>
      <select id="resSel">
        <option>QVGA</option><option>CIF</option>
        <option selected>VGA</option><option>SVGA</option>
        <option>XGA</option><option>SXGA</option><option>UXGA</option>
      </select>
    </div>
    <div id="stage"><div class="placeholder">Stream is stopped. Press Start.</div></div>
  </section>

  <section id="gallery" class="hidden">
    <div class="controls"><button id="refresh">↻ Refresh</button>
      <span class="metric"><b id="gcount">0</b> captures</span></div>
    <div class="gallery" id="grid"></div>
    <button id="loadMore" class="hidden">Load more</button>
  </section>
</main>
<script>
const $=id=>document.getElementById(id);
let streamOn=false, motionOn=true;

// ----- Tabs -----
document.querySelectorAll('.tab').forEach(t=>t.onclick=()=>{
  document.querySelectorAll('.tab').forEach(x=>x.classList.remove('active'));
  t.classList.add('active');
  const v=t.dataset.t;
  $('live').classList.toggle('hidden',v!=='gallery'?false:true);
  $('gallery').classList.toggle('hidden',v==='gallery'?false:true);
  if(v==='gallery') resetGallery();
});

// ----- Stream toggle -----
$('streamBtn').onclick=async()=>{
  streamOn=!streamOn;
  await fetch('/api/stream?on='+(streamOn?1:0));
  if(streamOn){
    $('stage').innerHTML='<img id="liveImg" src="/stream?t='+Date.now()+'">';
    $('streamBtn').textContent='⏹ Stop Stream';
    $('streamBtn').classList.remove('off');
  }else{
    $('stage').innerHTML='<div class="placeholder">Stream is stopped. Press Start.</div>';
    $('streamBtn').textContent='▶ Start Stream';
    $('streamBtn').classList.add('off');
  }
};

// ----- Motion toggle -----
$('motionBtn').onclick=async()=>{
  motionOn=!motionOn;
  await fetch('/api/motion?on='+(motionOn?1:0));
  $('motionBtn').textContent='Motion: '+(motionOn?'ON':'OFF');
  $('motionBtn').classList.toggle('off',!motionOn);
};

// ----- Resolution -----
$('resSel').onchange=async e=>{
  await fetch('/api/resolution?size='+e.target.value);
};

// ----- Metrics polling -----
async function poll(){
  try{
    const r=await fetch('/api/metrics'); const m=await r.json();
    $('temp').textContent=m.temp.toFixed(1);
    $('c0').textContent=m.core0; $('b0').style.width=m.core0+'%';
    $('c1').textContent=m.core1; $('b1').style.width=m.core1+'%';
    $('res').textContent=m.res;
    $('score').textContent=m.score;
    $('sd').classList.toggle('on',m.sd===1);
    $('md').classList.toggle('on',m.motion===1);
  }catch(e){}
}
setInterval(poll,2000); poll();

// ----- Gallery lazy load -----
let offset=0, total=0, loading=false;
const PAGE=12;
function fmt(name){
  // M_20240607_153012.jpg -> 2024-06-07 15:30:12
  const m=name.match(/M_(\d{4})(\d{2})(\d{2})_(\d{2})(\d{2})(\d{2})/);
  if(!m) return name;
  return `${m[1]}-${m[2]}-${m[3]} ${m[4]}:${m[5]}:${m[6]}`;
}
function resetGallery(){ offset=0; total=0; $('grid').innerHTML=''; loadPage(); }
async function loadPage(){
  if(loading) return; loading=true;
  try{
    const r=await fetch(`/api/list?offset=${offset}&count=${PAGE}`);
    const d=await r.json();
    total=d.total; $('gcount').textContent=total;
    d.files.forEach(f=>{
      const div=document.createElement('div'); div.className='shot';
      div.innerHTML=`<img loading="lazy" src="/api/img?f=${f}">
        <div class="cap">${fmt(f)}</div>`;
      $('grid').appendChild(div);
    });
    offset+=d.files.length;
    $('loadMore').classList.toggle('hidden', offset>=total);
  }catch(e){}
  loading=false;
}
$('loadMore').onclick=loadPage;
$('refresh').onclick=resetGallery;
// infinite scroll
window.addEventListener('scroll',()=>{
  if(!$('gallery').classList.contains('hidden') &&
     window.innerHeight+window.scrollY>=document.body.offsetHeight-200 &&
     offset<total) loadPage();
});
</script></body></html>
)HTML";

static esp_err_t indexHandler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, INDEX_HTML, strlen(INDEX_HTML));
}

// =========================================================
//  START SERVER
// =========================================================
static void reg(httpd_handle_t s, const char* uri, esp_err_t(*h)(httpd_req_t*)) {
    httpd_uri_t u = { .uri = uri, .method = HTTP_GET, .handler = h, .user_ctx = NULL };
    httpd_register_uri_handler(s, &u);
}

void startStreamServer() {
    frameMutex = xSemaphoreCreateMutex();
    motionInit();

    xTaskCreatePinnedToCore(captureTask, "captureTask", 8192, NULL, 2, NULL, 0);

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = STREAM_PORT;
    config.core_id     = 1;
    config.stack_size  = 10240;
    config.max_uri_handlers = 12;
    config.lru_purge_enable = true;

    if (httpd_start(&streamHttpd, &config) == ESP_OK) {
        reg(streamHttpd, "/",               indexHandler);
        reg(streamHttpd, "/stream",         streamHandler);
        reg(streamHttpd, "/api/stream",     apiStreamToggle);
        reg(streamHttpd, "/api/motion",     apiMotionToggle);
        reg(streamHttpd, "/api/resolution", apiResolution);
        reg(streamHttpd, "/api/metrics",    apiMetrics);
        reg(streamHttpd, "/api/list",       apiList);
        reg(streamHttpd, "/api/img",        apiImg);
        Serial.println("HTTP server started (full UI)");
    } else {
        Serial.println("Failed to start HTTP server");
    }
}