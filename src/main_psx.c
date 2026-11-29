/* Future Racer - PlayStation layer (PSn00bSDK). */
#include <stdint.h>
#include <stddef.h>
#include <psxgpu.h>
#include <psxapi.h>
#include <psxetc.h>
#include <psxpad.h>
#include <psxspu.h>
#include <hwregs_c.h>
#include "platform.h"

#define PRIM_BYTES (128 * 1024)

typedef struct {
    DISPENV disp; DRAWENV draw;
    uint32_t ot[1];
    uint32_t prim[PRIM_BYTES / 4];
} Buffer;

static Buffer  buf[2];
static int     cur;
static uint8_t *next;
static void    *tail;      /* primitives are chained in submission order */
static uint8_t padbuf[2][34];

/* alloc_prim: reserves space for a drawing primitive in this frame */
static void *alloc_prim(int size)
{
    uint8_t *p = next;
    if (p + size > (uint8_t *)buf[cur].prim + PRIM_BYTES) return NULL;
    next += size;
    return p;
}

/* link_prim: appends a primitive to the draw list */
static void link_prim(void *p) { addPrim(tail, p); tail = p; }

/* gfx_rect: queues a rectangle */
void gfx_rect(int x, int y, int w, int h, int r, int g, int b)
{
    TILE *t = (TILE *)alloc_prim(sizeof(TILE));
    if (!t) return;
    setTile(t); setXY0(t, x, y); setWH(t, w, h); setRGB0(t, r, g, b);
    link_prim(t);
}

/* A convex polygon is sent as a fan of quads (and one final triangle). */
void gfx_poly(const Point *p, int n, int r, int g, int b)
{
    int i = 1;
    while (i + 2 < n) {
        POLY_F4 *q = (POLY_F4 *)alloc_prim(sizeof(POLY_F4));
        if (!q) return;
        setPolyF4(q); setRGB0(q, r, g, b);
        /* GPU quad order is Z-shaped: 0, 1, 3, 2 around the outline */
        setXY4(q, p[0].x, p[0].y, p[i].x, p[i].y,
                  p[i + 2].x, p[i + 2].y, p[i + 1].x, p[i + 1].y);
        link_prim(q);
        i += 2;
    }
    if (i + 1 < n) {
        POLY_F3 *t = (POLY_F3 *)alloc_prim(sizeof(POLY_F3));
        if (!t) return;
        setPolyF3(t); setRGB0(t, r, g, b);
        setXY3(t, p[0].x, p[0].y, p[i].x, p[i].y, p[i + 1].x, p[i + 1].y);
        link_prim(t);
    }
}

/* ------------------------------------------------------------------ audio */
#define ENGINE_ADDR 0x1010
#define BEEP_ADDR   0x1020
static int beepLeft;

/* two single-block looping ADPCM waves: saw (engine), then square (beep) */
static const uint32_t WAVES[16] = {
    0xBAA90702, 0xFEEDDCCB, 0x3221100F, 0x76655443,
    0x77770702, 0x77777777, 0x99999977, 0x99999999,
};

/* voice_start: starts a looping sound on a hardware voice */
static void voice_start(int ch, int addr, int pitch, int vol)
{
    SPU_CH_VOL_L(ch) = vol; SPU_CH_VOL_R(ch) = vol;
    SPU_CH_FREQ(ch) = pitch;
    SPU_CH_ADDR(ch) = getSPUAddr(addr);
    SPU_CH_LOOP_ADDR(ch) = getSPUAddr(addr);
    SPU_CH_ADSR1(ch) = 0x00ff;
    SPU_CH_ADSR2(ch) = 0x0000;
    SpuSetKey(1, 1 << ch);
}

/* audio_init: uploads the waveforms and starts the engine sound */
static void audio_init(void)
{
    SpuInit();
    SpuSetTransferMode(SPU_TRANSFER_BY_DMA);
    SpuSetTransferStartAddr(ENGINE_ADDR);
    SpuWrite(WAVES, sizeof(WAVES));
    SpuIsTransferCompleted(SPU_TRANSFER_WAIT);
    voice_start(0, ENGINE_ADDR, 0x80, 0);
}

/* snd_engine: updates engine pitch and volume */
void snd_engine(int speed, int boosting, int on)
{
    int freq = 45 + speed / 2 + (boosting ? 60 : 0);
    SPU_CH_FREQ(0) = freq * 26 / 10;
    SPU_CH_VOL_L(0) = on ? 0x1400 : 0;
    SPU_CH_VOL_R(0) = on ? 0x1400 : 0;
}

/* snd_beep: plays a short beep */
void snd_beep(int high)
{
    voice_start(1, BEEP_ADDR, high ? 2290 : 860, 0x1000);
    beepLeft = high ? 4 : 2;
}

/* voices 2 (bass) and 3 (lead) reuse the one-block waves; pitch = Hz * 28 * 4096 / 44100 */
/* snd_music: updates bass and lead voices when notes change */
void snd_music(int bass, int lead)
{
    static int last[2];
    int hz[2], i;
    hz[0] = bass; hz[1] = lead;
    for (i = 0; i < 2; i++) {
        if (hz[i] == last[i]) continue;
        last[i] = hz[i];
        if (hz[i]) voice_start(2 + i, i ? BEEP_ADDR : ENGINE_ADDR, hz[i] * 26 / 10, i ? 0x0600 : 0x0e00);
        else SpuSetKey(0, 1 << (2 + i));
    }
}

/* read_buttons: converts the controller state, including the analog stick */
static int read_buttons(void)
{
    const PADTYPE *pad = (const PADTYPE *)padbuf[0];
    int b = 0;
    uint16_t k;
    if (pad->stat != 0) return 0;
    k = ~pad->btn;
    if (k & PAD_LEFT) b |= BTN_LEFT;
    if (k & PAD_RIGHT) b |= BTN_RIGHT;
    if (k & PAD_UP) b |= BTN_UP;
    if (k & PAD_DOWN) b |= BTN_DOWN;
    if (k & PAD_CROSS) b |= BTN_ACCEL;
    if (k & PAD_SQUARE) b |= BTN_BRAKE;
    if (k & (PAD_CIRCLE | PAD_R1)) b |= BTN_BOOST;
    if (k & PAD_START) b |= BTN_START;
    if (k & PAD_SELECT) b |= BTN_BACK;
    if (pad->type == PAD_ID_ANALOG || pad->type == PAD_ID_ANALOG_STICK) {
        if (pad->ls_x < 64) b |= BTN_LEFT;
        if (pad->ls_x > 192) b |= BTN_RIGHT;
    }
    return b;
}

/* main: sets up the PlayStation and runs the frame loop */
int main(void)
{
    int i, last;
    ResetGraph(0);
    SetVideoMode(MODE_NTSC);
    for (i = 0; i < 2; i++) {
        SetDefDrawEnv(&buf[i].draw, 0, i * SCREEN_H, SCREEN_W, SCREEN_H);
        SetDefDispEnv(&buf[i].disp, 0, (i ^ 1) * SCREEN_H, SCREEN_W, SCREEN_H);
        setRGB0(&buf[i].draw, 0, 0, 0);
        buf[i].draw.isbg = 1;
        buf[i].draw.dtd = 1;
    }
    audio_init();
    InitPAD(padbuf[0], 34, padbuf[1], 34);
    padbuf[0][0] = padbuf[1][0] = 0xff;
    StartPAD();
    ChangeClearPAD(0);
    game_init();
    SetDispMask(1);
    last = VSync(-1);

    for (;;) {
        int now = VSync(-1), steps = (now - last) / 2;
        if (steps < 1) steps = 1;
        if (steps > 4) { steps = 4; last = now; } else last += steps * 2;
        while (steps--) {
            game_update(read_buttons());
            if (beepLeft && !--beepLeft) SpuSetKey(0, 1 << 1);
        }
        next = (uint8_t *)buf[cur].prim;
        ClearOTagR(buf[cur].ot, 1);
        tail = &buf[cur].ot[0];
        game_render();

        DrawSync(0);
        while (VSync(-1) - now < 2) VSync(0);   /* cap at 30 fps */
        PutDispEnv(&buf[cur].disp);
        DrawOTagEnv(&buf[cur].ot[0], &buf[cur].draw);
        cur ^= 1;
    }
    return 0;
}
