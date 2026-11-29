/* Future Racer - desktop (Windows / macOS / Linux) layer: SDL2 + 320x240 software renderer. */
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "platform.h"
#include "soft.h"

/* audio_cb: SDL callback that fills the audio buffer */
static void audio_cb(void *u, Uint8 *stream, int len)
{
    (void)u;
    audio_render((int16_t *)stream, len / 2);
}

/* ------------------------------------------------------------------ input */
/* read_buttons: combines keyboard and gamepad input */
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
/* screenshots: runs a scripted race and saves frames */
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

/* main: opens window and audio, then runs the game at a fixed 30 Hz */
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
