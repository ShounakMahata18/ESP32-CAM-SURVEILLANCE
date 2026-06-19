#include "motion_detect.h"
#include "config.h"
#include "img_converters.h"

static float    bgModel[MD_GRID_W * MD_GRID_H];   // background (float for smooth learning)
static uint8_t  curGray[MD_GRID_W * MD_GRID_H];
static bool     bgInit = false;
static bool     enabled = true;
static int      confirmCount = 0;
static uint32_t lastTrigger = 0;
static int      lastScore = 0;

// scratch buffer for decoded RGB (downscaled by sampling)
void motionInit() {
    bgInit = false;
    confirmCount = 0;
    lastTrigger = 0;
}

void motionSetEnabled(bool en) {
    enabled = en;
    if (!en) bgInit = false;
}

bool motionEnabled() {
    return enabled;
}

int  motionLastScore() {
    return lastScore;
}

// Decode JPEG to a tiny grayscale grid by sampling.
// We use fmt2rgb888 then box-sample into the grid.
static bool buildGrayGrid(camera_fb_t *fb) {
    // Allocate full RGB888 in PSRAM (decode), then sample down.
    size_t rgbLen = fb->width * fb->height * 3;
    uint8_t *rgb = (uint8_t *)ps_malloc(rgbLen);
    if (!rgb) return false;

    bool ok = fmt2rgb888(fb->buf, fb->len, fb->format, rgb);
    if (!ok) {
        free(rgb);
        return false;
    }

    int W = fb->width, H = fb->height;
    int cellW = W / MD_GRID_W;
    int cellH = H / MD_GRID_H;
    if (cellW < 1 || cellH < 1) {
        free(rgb);
        return false;
    }

    for (int gy = 0; gy < MD_GRID_H; gy++) {
        for (int gx = 0; gx < MD_GRID_W; gx++) {
            uint32_t sum = 0; int count = 0;
            int x0 = gx * cellW, y0 = gy * cellH;
            // sample a few points per cell (sparse = fast)
            for (int yy = 0; yy < cellH; yy += 4) {
                for (int xx = 0; xx < cellW; xx += 4) {
                    int px = x0 + xx, py = y0 + yy;
                    int idx = (py * W + px) * 3;
                    // luma approx: (R+2G+B)/4
                    uint8_t r = rgb[idx], g = rgb[idx + 1], b = rgb[idx + 2];
                    sum += (r + (g << 1) + b) >> 2;
                    count++;
                }
            }
            curGray[gy * MD_GRID_W + gx] = count ? (sum / count) : 0;
        }
    }
    free(rgb);
    return true;
}

bool motionProcess(camera_fb_t *fb) {
    if (!enabled) return false;
    if (fb->format != PIXFORMAT_JPEG) return false;

    if (!buildGrayGrid(fb)) return false;

    const int total = MD_GRID_W * MD_GRID_H;

    if (!bgInit) {
        for (int i = 0; i < total; i++) bgModel[i] = curGray[i];
        bgInit = true;
        return false;
    }

    int changed = 0;
    for (int i = 0; i < total; i++) {
        int diff = abs((int)curGray[i] - (int)bgModel[i]);
        if (diff > MD_PIXEL_THRESHOLD) changed++;
        // update background slowly (exponential moving average)
        bgModel[i] += MD_BG_ALPHA * (curGray[i] - bgModel[i]);
    }

    lastScore = (changed * 100) / total;
    float ratio = (float)changed / total;

    bool flagged = ratio >= MD_CELL_RATIO;

    if (flagged) {
        confirmCount++;
    } else {
        confirmCount = 0;
    }

    // Need consecutive flagged frames + respect cooldown
    if (confirmCount >= MD_CONFIRM_FRAMES) {
        uint32_t now = millis();
        if (now - lastTrigger >= MD_COOLDOWN_MS) {
            lastTrigger = now;
            confirmCount = 0;
            return true;   // CONFIRMED MOTION
        }
    }
    return false;
}