// =============================================================
//  motion_detect.cpp
//  Noise-resistant motion detection:
//   1. Decode JPEG, downsample to a small grayscale grid.
//   2. Compare to a slowly-learned background (handles light drift).
//   3. Flag a frame only if enough cells changed (ignores noise).
//   4. Require several consecutive flagged frames (ignores flicker
//      / brief leaf movement) + a cooldown between saved events.
// =============================================================
#include "motion_detect.h"
#include "config.h"
#include "settings.h"
#include "img_converters.h"

static float    bgModel[MD_GRID_W * MD_GRID_H];   // learned background
static uint8_t  curGray[MD_GRID_W * MD_GRID_H];   // current frame grid
static bool     bgReady = false;
static int      confirmCount = 0;
static uint32_t lastTrigger  = 0;
static int      lastScore    = 0;

void motionInit() {
    bgReady = false;
    confirmCount = 0;
    lastTrigger = 0;
    // Initial enabled state comes from persistent settings.
    // (set in stream_server after settingsInit)
}

void motionSetEnabled(bool en) {
    settingsSetMotionOn(en);     // persist
    if (!en) bgReady = false;    // reset background when disabling
}
bool motionEnabled()  { return settingsMotionOn(); }
int  motionLastScore() { return lastScore; }

// Build a downsampled grayscale grid from a JPEG frame.
static bool buildGrayGrid(camera_fb_t *fb) {
    size_t rgbLen = fb->width * fb->height * 3;
    uint8_t *rgb = (uint8_t *)ps_malloc(rgbLen);   // needs PSRAM
    if (!rgb) return false;

    if (!fmt2rgb888(fb->buf, fb->len, fb->format, rgb)) { free(rgb); return false; }

    int W = fb->width, H = fb->height;
    int cellW = W / MD_GRID_W, cellH = H / MD_GRID_H;
    if (cellW < 1 || cellH < 1) { free(rgb); return false; }

    for (int gy = 0; gy < MD_GRID_H; gy++) {
        for (int gx = 0; gx < MD_GRID_W; gx++) {
            uint32_t sum = 0; int n = 0;
            int x0 = gx * cellW, y0 = gy * cellH;
            for (int yy = 0; yy < cellH; yy += 4)        // sparse sampling = fast
                for (int xx = 0; xx < cellW; xx += 4) {
                    int idx = ((y0 + yy) * W + (x0 + xx)) * 3;
                    uint8_t r = rgb[idx], g = rgb[idx+1], b = rgb[idx+2];
                    sum += (r + (g << 1) + b) >> 2;      // luma approx
                    n++;
                }
            curGray[gy * MD_GRID_W + gx] = n ? (sum / n) : 0;
        }
    }
    free(rgb);
    return true;
}

bool motionProcess(camera_fb_t *fb) {
    if (!motionEnabled() || fb->format != PIXFORMAT_JPEG) return false;
    if (!buildGrayGrid(fb)) return false;

    const int total = MD_GRID_W * MD_GRID_H;

    if (!bgReady) {                                  // first frame seeds background
        for (int i = 0; i < total; i++) bgModel[i] = curGray[i];
        bgReady = true;
        return false;
    }

    int changed = 0;
    for (int i = 0; i < total; i++) {
        if (abs((int)curGray[i] - (int)bgModel[i]) > MD_PIXEL_THRESHOLD) changed++;
        bgModel[i] += MD_BG_ALPHA * (curGray[i] - bgModel[i]);   // learn slowly
    }

    lastScore = (changed * 100) / total;
    bool flagged = ((float)changed / total) >= MD_CELL_RATIO;

    confirmCount = flagged ? confirmCount + 1 : 0;

    if (confirmCount >= MD_CONFIRM_FRAMES) {
        uint32_t now = millis();
        if (now - lastTrigger >= MD_COOLDOWN_MS) {
            lastTrigger = now;
            confirmCount = 0;
            return true;                              // CONFIRMED
        }
    }
    return false;
}