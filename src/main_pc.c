/* Future Racer - desktop (Windows / macOS / Linux) layer: SDL2 + 320x240 software renderer. */
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "platform.h"

static uint32_t fb[SCREEN_W * SCREEN_H];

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

void gfx_rect(int x, int y, int w, int h, int r, int g, int b)
{
    int i, j;
    for (j = y < 0 ? 0 : y; j < y + h && j < SCREEN_H; j++)
        for (i = x < 0 ? 0 : x; i < x + w && i < SCREEN_W; i++) put(i, j, r, g, b);
}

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
static volatile int engFreq, engVol, beepFreq, beepLeft;

static void audio_cb(void *u, Uint8 *stream, int len)
{
    static uint32_t ph, ph2, bph; static int cur;
    int16_t *out = (int16_t *)stream; int i, n = len / 2;
    (void)u;
    for (i = 0; i < n; i++) {
        int v = 0;
        cur += (engFreq > cur) - (engFreq < cur);
        ph += (uint32_t)cur * 97391u; ph2 += (uint32_t)cur * 48900u;
        v += (((int)(ph >> 24) - 128) * engVol) / 6;
        v += ((ph2 & 0x80000000u) ? engVol : -engVol) * 12;
        if (beepLeft > 0) { bph += (uint32_t)beepFreq * 97391u; v += (bph & 0x80000000u) ? 3500 : -3500; beepLeft--; }
        out[i] = (int16_t)v;
    }
}

void snd_engine(int speed, int boosting, int on)
{
    engFreq = 45 + speed / 2 + (boosting ? 60 : 0);
    engVol = on ? 90 : 0;
}

void snd_beep(int high) { beepFreq = high ? 880 : 330; beepLeft = high ? 5000 : 2600; }

/* ------------------------------------------------------------------ input */
static int read_buttons(SDL_GameController *pad)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    int b = 0;
    if (k[SDL_SCANCODE_LEFT]  || k[SDL_SCANCODE_A]) b |= BTN_LEFT;
    if (k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) b |= BTN_RIGHT;
    if (k[SDL_SCANCODE_UP]    || k[SDL_SCANCODE_W] || k[SDL_SCANCODE_Z]) b |= BTN_ACCEL;
    if (k[SDL_SCANCODE_DOWN]  || k[SDL_SCANCODE_S] || k[SDL_SCANCODE_X]) b |= BTN_BRAKE;
    if (k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_LSHIFT]) b |= BTN_BOOST;
    if (k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_P] || k[SDL_SCANCODE_ESCAPE]) b |= BTN_START;
    if (k[SDL_SCANCODE_BACKSPACE]) b |= BTN_BACK;
    if (pad) {
#define P(x) SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_##x)
        int ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        if (P(DPAD_LEFT) || ax < -9000) b |= BTN_LEFT;
        if (P(DPAD_RIGHT) || ax > 9000) b |= BTN_RIGHT;
        if (P(A) || SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000) b |= BTN_ACCEL;
        if (P(X) || SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000) b |= BTN_BRAKE;
        if (P(B) || P(RIGHTSHOULDER)) b |= BTN_BOOST;
        if (P(START)) b |= BTN_START;
        if (P(BACK)) b |= BTN_BACK;
#undef P
    }
    return b;
}

/* Developer test: future-racer --screenshot out_prefix  (runs headless with scripted input). */
static int screenshots(const char *prefix)
{
    static const int shots[] = {5, 150, 400, 900, 0};
    int f, i = 0;
    game_init();
    for (f = 1; shots[i]; f++) {
        int b = 0;
        if (f == 20) b = BTN_START;
        if (f > 40) b = BTN_ACCEL | ((f % 90 < 12) ? BTN_LEFT : 0) | (f > 130 && f < 170 ? BTN_BOOST : 0);
        game_update(b);
        game_render();
        if (f == shots[i]) {
            char name[512]; SDL_Surface *s;
            snprintf(name, sizeof name, "%s%d.bmp", prefix, i);
            s = SDL_CreateRGBSurfaceWithFormatFrom(fb, SCREEN_W, SCREEN_H, 32, SCREEN_W * 4, SDL_PIXELFORMAT_ARGB8888);
            SDL_SaveBMP(s, name); SDL_FreeSurface(s); i++;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    SDL_Window *win; SDL_Renderer *ren; SDL_Texture *tex; SDL_GameController *pad = NULL;
    SDL_AudioSpec want; SDL_AudioDeviceID dev;
    Uint64 last, freq; double acc = 0; int running = 1, full = 0, i;

    if (argc > 2 && !strcmp(argv[1], "--screenshot")) return screenshots(argv[2]);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Future Racer", SDL_GetError(), NULL);
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    win = SDL_CreateWindow("Future Racer", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           SCREEN_W * 3, SCREEN_H * 3, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    if (!win || !ren) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Future Racer", SDL_GetError(), NULL);
        return 1;
    }
    SDL_RenderSetLogicalSize(ren, SCREEN_W, SCREEN_H);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    SDL_memset(&want, 0, sizeof want);
    want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 512; want.callback = audio_cb;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (dev) SDL_PauseAudioDevice(dev, 0);
    for (i = 0; i < SDL_NumJoysticks() && !pad; i++)
        if (SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);

    game_init();
    freq = SDL_GetPerformanceFrequency(); last = SDL_GetPerformanceCounter();
    while (running) {
        SDL_Event e; Uint64 now; int steps = 0;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                if (e.key.keysym.sym == SDLK_F11 || e.key.keysym.sym == SDLK_f) {
                    full = !full; SDL_SetWindowFullscreen(win, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                }
                if (e.key.keysym.sym == SDLK_q) running = 0;
            }
            if (e.type == SDL_CONTROLLERDEVICEADDED && !pad) pad = SDL_GameControllerOpen(e.cdevice.which);
            if (e.type == SDL_CONTROLLERDEVICEREMOVED && pad &&
                e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))) {
                SDL_GameControllerClose(pad); pad = NULL;
            }
        }
        now = SDL_GetPerformanceCounter();
        acc += (double)(now - last) / freq; last = now;
        if (acc > 0.2) acc = 0.2;
        while (acc >= 1.0 / 30) { game_update(read_buttons(pad)); acc -= 1.0 / 30; steps++; }
        if (steps) { game_render(); SDL_UpdateTexture(tex, NULL, fb, SCREEN_W * 4); }
        SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, NULL); SDL_RenderPresent(ren);
        SDL_Delay(2);
    }
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_Quit();
    return 0;
}
