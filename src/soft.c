/* Software renderer (320x240) and synth shared by the desktop and Android builds. */
#include <stdint.h>
#include "platform.h"
#include "soft.h"

uint32_t fb[SCREEN_W * SCREEN_H];

/* 4x4 ordered dither down to 15-bit colour, like the PlayStation output. */
static void put(int x, int y, int r, int g, int b)
{
    static const int D[4][4] = {{-4,0,-3,1},{2,-2,3,-1},{-3,1,-4,0},{3,-1,2,-2}};
    int d = D[y & 3][x & 3];
    r += d; g += d; b += d;
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    r = (r & 0xF8) | (r >> 5); g = (g & 0xF8) | (g >> 5); b = (b & 0xF8) | (b >> 5);
    fb[y * SCREEN_W + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
}

/* gfx_rect: fills a rectangle, clipped to the screen */
void gfx_rect(int x, int y, int w, int h, int r, int g, int b)
{
    int i, j;
    for (j = y < 0 ? 0 : y; j < y + h && j < SCREEN_H; j++)
        for (i = x < 0 ? 0 : x; i < x + w && i < SCREEN_W; i++) put(i, j, r, g, b);
}

/* gfx_poly: fills a convex polygon line by line */
void gfx_poly(const Point *p, int n, int r, int g, int b)
{
    int y, i, top = SCREEN_H, bot = 0;
    for (i = 0; i < n; i++) { if (p[i].y < top) top = p[i].y; if (p[i].y > bot) bot = p[i].y; }
    for (y = top; y < bot && y < SCREEN_H; y++) {
        float fy = y + 0.5f, lo = 1e9f, hi = -1e9f;
        if (y < 0) continue;
        for (i = 0; i < n; i++) {
            Point a = p[i], c = p[(i + 1) % n];
            if ((a.y <= fy) != (c.y <= fy)) {
                float x = a.x + (c.x - a.x) * (fy - a.y) / (float)(c.y - a.y);
                if (x < lo) lo = x;
                if (x > hi) hi = x;
            }
        }
        if (hi >= lo) {
            int x0 = (int)(lo + 0.5f), x1 = (int)(hi + 0.5f), x;
            for (x = x0 < 0 ? 0 : x0; x < x1 && x < SCREEN_W; x++) put(x, y, r, g, b);
        }
    }
}

/* ------------------------------------------------------------------ audio */
static volatile int engFreq, engVol, beepFreq, beepLeft, bassHz, leadHz;

/* audio_render: synthesises engine, beep, bass and lead into a sample buffer */
void audio_render(int16_t *out, int n)
{
    static uint32_t ph, ph2, bph, mph, lph; static int cur;
    int i;
    for (i = 0; i < n; i++) {
        int v = 0;
        cur += (engFreq > cur) - (engFreq < cur);
        ph += (uint32_t)cur * 97391u; ph2 += (uint32_t)cur * 48900u;
        v += (((int)(ph >> 24) - 128) * engVol) / 6;
        v += ((ph2 & 0x80000000u) ? engVol : -engVol) * 12;
        if (beepLeft > 0) { bph += (uint32_t)beepFreq * 97391u; v += (bph & 0x80000000u) ? 3500 : -3500; beepLeft--; }
        if (bassHz) { mph += (uint32_t)bassHz * 97391u; v += (mph & 0x80000000u) ? 1300 : -1300; }
        if (leadHz) { lph += (uint32_t)leadHz * 97391u; v += ((lph >> 30) == 0) ? 900 : -300; }
        out[i] = (int16_t)v;
    }
}

/* snd_engine: sets engine pitch and volume from the speed */
void snd_engine(int speed, int boosting, int on)
{
    engFreq = 45 + speed / 2 + (boosting ? 60 : 0);
    engVol = on ? 90 : 0;
}

/* snd_beep: starts a short high or low beep */
void snd_beep(int high) { beepFreq = high ? 880 : 330; beepLeft = high ? 5000 : 2600; }

/* snd_music: sets the current music notes */
void snd_music(int bass, int lead) { bassHz = bass; leadHz = lead; }
