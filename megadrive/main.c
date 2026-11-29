/* Future Racer - Sega Mega Drive edition. Pseudo-3D road made with per-line scrolling
   and palette cycling; cars are hardware sprites; sound uses the PSG. */
typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned long u32;
typedef long s32;
#include "assets.h"

#define DATA       (*(volatile u16 *)0xC00000)
#define CTRL       (*(volatile u16 *)0xC00004)
#define CTRL32     (*(volatile u32 *)0xC00004)
#define PSG        (*(volatile u8 *)0xC00011)
#define PAD_DATA   (*(volatile u8 *)0xA10003)
#define PAD_CTRL   (*(volatile u8 *)0xA10009)

#define PLANE_A 0xC000
#define PLANE_B 0xE000
#define SPRITES 0xF800
#define HSCROLL 0xFC00

#define SECTIONS 24
#define LAPS 3
#define RIVALS 5
#define SECTION_LEN 16384L

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, BTN_B = 16, BTN_C = 32, BTN_A = 64, START = 128 };
enum { ST_TITLE, ST_COUNT, ST_RACE, ST_PAUSE, ST_FINISH };

volatile u16 vblanks;

static u16 text[11][40];                  /* upper half of plane A */
static u16 sprites[80 * 4];
static s16 road_scroll[112];
static int nsprites;

static int state, track, timer, frame, pad, hit;
static int speed, px, curve, boost, boosting, place, sect, lap_no;
static s32 ppos, rpos[RIVALS];
static u32 camz;
static int sky_x;
static int frames, secs, mins, race_frames, lap_start, best_lap, finish_frames;
static int mtick, beep_left;

static const s16 RIVAL_LANE[RIVALS] = { -900, 800, 0, -450, 450 };
static const s16 RIVAL_TOP[RIVALS]  = { 226, 238, 247, 256, 266 };
static const u8  RIVAL_PAL[RIVALS]  = { 2, 3, 3, 1, 2 };
static const u8  RIVAL_SET[RIVALS]  = { 1, 0, 1, 0, 1 };
static const char *const NAMES[3] = { "NEON CITY", "SOLAR DUNES", "ICE ORBIT" };

/* iabs: absolute value */
static int iabs(int v) { return v < 0 ? -v : v; }
/* mul, divu, modu: 16-bit multiply and divide using 68000 instructions */
static int mul(int a, int b) { return (s32)(s16)a * (s16)b; }            /* MULS.W */
static u16 divu(u32 a, u16 b) { u32 r = a; __asm__("divu.w %1,%0" : "+d"(r) : "d"(b)); return (u16)r; }
static u16 modu(u32 a, u16 b) { u32 r = a; __asm__("divu.w %1,%0" : "+d"(r) : "d"(b)); return (u16)(r >> 16); }

/* ------------------------------------------------------------------ video */
/* VDP helpers: set a register, point at VRAM or CRAM, copy words */
static void vdp_reg(int r, int v) { CTRL = 0x8000 | (r << 8) | v; }
static void vram_at(u16 a)  { CTRL32 = 0x40000000UL | ((u32)(a & 0x3FFF) << 16) | (a >> 14); }
static void cram_at(u16 i)  { CTRL32 = 0xC0000000UL | ((u32)(i * 2) << 16); }
static void copy(const u16 *src, int words) { while (words--) DATA = *src++; }

/* load_track_colours: loads the sky palette of the current track */
static void load_track_colours(void)
{
    cram_at(16); copy(SKY_PAL + track * 16, 16);
}

/* animate_road: cycles road colours to give the feeling of speed */
static void animate_road(void)
{
    const u16 *c = ROAD_COL + track * 7;
    int off = (camz >> 9) & 3, p, kind;
    cram_at(1);
    for (kind = 0; kind < 3; kind++)                 /* ground, road, edge */
        for (p = 0; p < 4; p++)
            DATA = c[kind * 2 + (((p + off) & 3) < 2 ? 0 : 1)];
    DATA = c[6];
}

/* video_init: configures the video chip and uploads tiles, maps and palettes */
static void video_init(void)
{
    static const u8 regs[19] = { 0x04, 0x34, PLANE_A >> 10, 0xB000 >> 10, PLANE_B >> 13, SPRITES >> 9, 0, 0,
                                 0, 0, 0xFF, 0x03, 0x81, HSCROLL >> 10, 0, 0x02, 0x01, 0, 0 };
    int i, y, x;
    (void)CTRL;
    for (i = 0; i < 19; i++) vdp_reg(i, regs[i]);
    vram_at(0);
    for (i = 0; i < 0x8000; i++) DATA = 0;
    CTRL32 = 0x40000010UL; DATA = 0; DATA = 0;       /* vertical scroll = 0 */
    cram_at(0);
    for (i = 0; i < 64; i++) DATA = 0;
    vram_at(0); copy(TILES, TILE_COUNT * 16);
    for (y = 0; y < 14; y++) {
        vram_at(PLANE_B + y * 128); copy(SKY_MAP + y * 64, 64);
        vram_at(PLANE_A + (y + 14) * 128);
        for (x = 0; x < 64; x++) DATA = ROAD_MAP[y * 64 + x];
    }
    cram_at(32); copy(CAR_PAL, 32);
}

/* sprite: adds a sprite to this frame's list */
static void sprite(int x, int y, int size, u16 attr)
{
    u16 *s;
    if (nsprites >= 80 || x <= -32 || x >= 320) return;
    s = sprites + nsprites * 4;
    s[0] = y + 128;
    s[1] = (((size - 1) << 2 | (size - 1)) << 8) | (nsprites + 1);
    s[2] = attr | 0x8000;
    s[3] = x + 128;
    nsprites++;
}

/* text on the sky (plane A) */
/* print: writes text into the text buffer */
static void print(int col, int row, const char *s, int yellow)
{
    for (; *s && col < 40; s++, col++)
        text[row][col] = 0x8000 | 0x2000 | ((yellow ? FONT_Y : FONT_W) + *s - 32);
}
/* center: writes horizontally centred text */
static void center(int row, const char *s, int yellow)
{
    int n = 0; while (s[n]) n++;
    print((40 - n) / 2, row, s, yellow);
}
/* text over the road (sprites) */
/* sprint: draws text using sprites */
static void sprint(int x, int y, const char *s, int yellow)
{
    for (; *s; s++, x += 7)
        if (*s != ' ') sprite(x, y, 1, 0x2000 | ((yellow ? FONT_Y : FONT_W) + *s - 32));
}

/* put_num: appends a zero-padded number */
static char *put_num(char *d, int v, int digits)
{
    char t[6]; int n = 0;
    do { t[n++] = '0' + modu(v, 10); v = divu(v, 10); } while (v);
    while (n < digits) t[n++] = '0';
    while (n) *d++ = t[--n];
    *d = 0; return d;
}
/* put_str: appends a string */
static char *put_str(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
/* put_time: formats frames as M:SS.cc */
static void put_time(char *d, int f)         /* f = frames at 60 Hz */
{
    int s = divu(f, 60), cs = divu(mul(modu(f, 60), 5), 3);
    d = put_num(d, divu(s, 60), 1); d = put_str(d, ":");
    d = put_num(d, modu(s, 60), 2); d = put_str(d, ".");
    put_num(d, cs, 2);
}

/* ------------------------------------------------------------------ input and sound */
/* read_pad: reads the controller */
static int read_pad(void)
{
    int hi, lo, b;
    PAD_DATA = 0x40; __asm__ volatile("nop;nop;nop;nop"); hi = PAD_DATA;
    PAD_DATA = 0x00; __asm__ volatile("nop;nop;nop;nop"); lo = PAD_DATA;
    PAD_DATA = 0x40;
    hi = ~hi; lo = ~lo;
    b = hi & 0x3F;                          /* up down left right B C */
    if (lo & 0x10) b |= BTN_A;
    if (lo & 0x20) b |= START;
    return b;
}

/* psg_tone: sets the pitch and volume of a sound channel */
static void psg_tone(int ch, int period, int vol)    /* vol 0 (off) .. 15 (loud) */
{
    if (!period) vol = 0;
    if (period > 1023) period = 1023;
    PSG = 0x80 | (ch << 5) | (period & 15);
    PSG = (period >> 4) & 63;
    PSG = 0x90 | (ch << 5) | (15 - vol);
}

/* beep: starts a short beep */
static void beep(int high) { psg_tone(0, high ? 127 : 320, 13); beep_left = high ? 14 : 8; }

/* sound: updates music, beep and engine noise each frame */
static void sound(void)
{
    if (state == ST_PAUSE) { psg_tone(0, 0, 0); psg_tone(1, 0, 0); psg_tone(2, 0, 0); PSG = 0xFF; return; }
    if (!(frame & 7)) {
        mtick = (mtick + 1) & 63;
        psg_tone(1, BASS_PSG[mtick], 9);
        psg_tone(2, LEAD_PSG[mtick], 7);
    }
    if (beep_left && !--beep_left) psg_tone(0, 0, 0);
    /* engine: periodic noise whose pitch follows the speed */
    if (state != ST_TITLE) {
        PSG = 0xE0 | (speed > 280 ? 0 : speed > 130 ? 1 : 2);
        PSG = 0xF0 | (boosting ? 8 : 11);
    } else PSG = 0xFF;
}

/* ------------------------------------------------------------------ game */
/* title_init: returns to the title screen */
static void title_init(void) { state = ST_TITLE; speed = px = curve = boosting = 0; load_track_colours(); }

/* start_race: resets the race and starts the countdown */
static void start_race(void)
{
    int i;
    ppos = 0; speed = px = curve = sect = boosting = 0; camz = 0; sky_x = 0;
    boost = 400; place = RIVALS + 1; lap_no = 1;
    frames = secs = mins = race_frames = lap_start = best_lap = 0;
    for (i = 0; i < RIVALS; i++) rpos[i] = 2500 + 2200L * i;
    timer = 180; state = ST_COUNT; beep(0);
}

/* advance: moves forward, counts laps and updates the road curve */
static void advance(void)
{
    int s, target;
    camz += speed;
    ppos += speed;
    s = ppos >> 14;
    if (s != sect) {
        sect = s;
        if (state == ST_RACE && modu(s, SECTIONS) == 0) {
            int lap = race_frames - lap_start;
            lap_start = race_frames;
            if (!best_lap || lap < best_lap) best_lap = lap;
            boost = 400; beep(1);
            if (s >= SECTIONS * LAPS) {
                finish_frames = race_frames; state = ST_FINISH; timer = 0; boosting = 0;
            } else lap_no++;
        }
    }
    target = CURVES[mul(track, SECTIONS) + modu(sect, SECTIONS)];
    if (curve < target) curve++;
    if (curve > target) curve--;
    if (speed && !(frame & 1)) sky_x -= curve / 8;
}

/* move_rivals: moves each rival at its own speed */
static void move_rivals(void)
{
    int i;
    for (i = 0; i < RIVALS; i++) rpos[i] += RIVAL_TOP[i] + track * 3;
}

/* drive: player steering, throttle, boost, bumps and position */
static void drive(void)
{
    int limit, i, drift;
    if (speed) {
        if (pad & LEFT) px -= 44;
        if (pad & RIGHT) px += 44;
    }
    drift = mul(iabs(curve), speed >> 2) >> 7;
    px += curve > 0 ? -drift : drift;
    if (iabs(px) > 2400) {
        px = px < 0 ? -2400 : 2400;
        if (speed > 110) { speed -= 12; if (!(frame & 15)) beep(0); }
    }
    boosting = (pad & BTN_C) && boost > 0 && speed > 80;
    if (boosting) { boost--; speed += 6; }
    else if (!(frame & 3) && boost < 400 && !(pad & BTN_C)) boost++;
    if (pad & BTN_B) speed += 2;
    else if (pad & BTN_A) speed -= 6;
    else speed--;
    if (iabs(px) > 1536 && speed > 150) speed -= 4;
    limit = boosting ? 400 : 300;
    if (speed > 400) speed = 400;
    if (speed > limit) { speed -= 5; if (speed < limit) speed = limit; }
    if (speed < 0) speed = 0;

    place = 1;
    for (i = 0; i < RIVALS; i++) {
        s32 d = rpos[i] - ppos;
        int side = px - RIVAL_LANE[i];
        if (d >= 0) place++;
        if (d > 0 && d < 512 && iabs(side) < 520 && speed > 180) {   /* bump */
            speed -= 50; px += side < 0 ? -96 : 96; beep(0);
        }
    }
}

/* update: advances the game according to its state */
static void update(void)
{
    switch (state) {
    case ST_TITLE:
        camz += 96;
        if (hit & (LEFT | RIGHT)) {
            track += (hit & RIGHT) ? 1 : 2; if (track >= 3) track -= 3;
            load_track_colours(); beep(1);
        }
        if (hit & (START | BTN_B)) start_race();
        break;
    case ST_COUNT:
        if (--timer == 0) { state = ST_RACE; beep(1); }
        else if (timer == 120 || timer == 60) beep(0);
        break;
    case ST_RACE:
        if (hit & START) { state = ST_PAUSE; break; }
        race_frames++;
        drive(); move_rivals(); advance();
        break;
    case ST_PAUSE:
        if (hit & START) state = ST_RACE;
        else if (hit & BTN_A) title_init();
        break;
    case ST_FINISH:
        timer++;
        if (speed > 120) speed -= 3;
        px -= px / 16;
        move_rivals(); advance();
        if (timer > 60 && (hit & START)) title_init();
        break;
    }
}

/* ------------------------------------------------------------------ frame */
/* shift_at / lateral_at: horizontal offset of a road line from the curve and the player position */
static int shift_at(int n) { return -(mul(BEND[n], curve) >> 5); }
static int lateral_at(int n) { return -(mul(px >> 4, n) >> 6); }

/* draw_car: draws a car sprite sized by its distance */
static void draw_car(int x, int bottom, int n, int pal, int set)
{
    static const u8 SIZE[4] = { 4, 3, 2, 1 };
    int k = n >= 62 ? 0 : n >= 40 ? 1 : n >= 18 ? 2 : 3;
    int w = SIZE[k] * 8;
    sprite(x - w / 2, bottom - w, SIZE[k], (pal << 13) | CAR_TILES[set][k]);
}

/* build: prepares the text, road scroll and sprites for the next frame */
static void build(void)
{
    char buf[32], *d;
    int i, j, x, y;
    for (y = 0; y < 11; y++) for (x = 0; x < 40; x++) text[y][x] = 0;
    nsprites = 0;
    for (i = 0; i < 112; i++) road_scroll[i] = -96 + shift_at(i + 1) + lateral_at(i + 1);

    if (state == ST_TITLE) {
        center(1, "F U T U R E   R A C E R", 1);
        center(3, "MEGA DRIVE EDITION", 0);
        d = put_str(buf, "<  "); d = put_str(d, NAMES[track]); put_str(d, "  >");
        center(6, buf, 0);
        if (frame & 32) center(9, "PRESS START", 1);
        sprint(83, 190, "B: GAS   A: BRAKE", 0);
        sprint(121, 204, "C: BOOST", 1);
        return;
    }
    d = put_str(buf, "LAP "); d = put_num(d, lap_no, 1); put_str(d, "/3");
    print(1, 1, buf, 0);
    d = put_str(buf, "POS "); d = put_num(d, place, 1); put_str(d, "/6");
    print(1, 2, buf, 1);
    put_time(buf, state == ST_FINISH ? finish_frames : race_frames);
    print(32, 1, buf, 0);
    if (best_lap) { d = put_str(buf, "BEST "); put_time(d, best_lap); print(27, 2, buf, 1); }

    if (state == ST_COUNT) { put_num(buf, divu(timer + 59, 60), 1); center(6, buf, 1); }
    else if (state == ST_RACE && race_frames < 60) center(6, "GO!", 1);
    else if (state == ST_PAUSE) { center(5, "PAUSED", 0); center(7, "START: RESUME   A: MENU", 1); }
    else if (state == ST_FINISH) {
        center(4, place == 1 ? "YOU WIN!" : "FINISH!", 1);
        d = put_str(buf, "POSITION "); put_num(d, place, 1); center(6, buf, 0);
        if (timer > 60) center(9, "PRESS START", 1);
    }

    put_num(buf, speed, 3);
    sprint(256, 208, buf, 0); sprint(282, 208, "KMH", 1);
    sprint(8, 196, "BOOST", 1);
    for (i = 0, x = 8; i < (boost >> 5); i++, x += 6) sprint(x, 208, "-", 0);

    /* player first (front), then rivals from nearest to farthest */
    x = 160 + ((pad & LEFT) ? -3 : (pad & RIGHT) ? 3 : 0);
    draw_car(x, 214 + (boosting ? (frame & 1) : 0), 112, 2, 0);
    {
        u8 order[RIVALS]; int count = 0;
        for (i = 0; i < RIVALS; i++) {
            s32 dist = rpos[i] - ppos;
            if (dist < 0 || dist > 30000L) continue;
            for (j = count; j > 0 && rpos[order[j - 1]] > rpos[i]; j--) order[j] = order[j - 1];
            order[j] = i; count++;
        }
        for (j = 0; j < count; j++) {
            int r = order[j];
            int z = 74 + (int)((rpos[r] - ppos) >> 4);
            int n = LINE_OF_Z[z >> 3];
            x = 160 + shift_at(n) + lateral_at(n) + (mul(RIVAL_LANE[r] >> 4, n) >> 6);
            draw_car(x, 112 + n, n, RIVAL_PAL[r], RIVAL_SET[r]);
        }
    }
}

/* present: copies the prepared frame to video memory during vblank */
static void present(void)
{
    int i, y;
    /* the top text rows go first: the beam reaches them first */
    for (y = 0; y < 11; y++) { vram_at(PLANE_A + y * 128); copy(text[y], 40); }
    animate_road();
    vram_at(SPRITES);
    if (nsprites) {
        sprites[(nsprites - 1) * 4 + 1] &= 0xFF00;      /* end of the sprite list */
        copy(sprites, nsprites * 4);
    } else { DATA = 0; DATA = 0; DATA = 0; DATA = 0; }
    vdp_reg(15, 4);                                     /* plane A scroll of every line */
    vram_at(HSCROLL + 112 * 4);
    for (i = 0; i < 112; i++) DATA = road_scroll[i];
    vram_at(HSCROLL + 2);                               /* plane B: sky */
    for (i = 0; i < 112; i++) DATA = sky_x & 511;
    vdp_reg(15, 2);
}

/* main: initialises hardware and runs one loop per frame */
int main(void)
{
    int prev = 0, i;
    PAD_CTRL = 0x40; PAD_DATA = 0x40;
    for (i = 0; i < 4; i++) PSG = 0x9F | (i << 5);
    video_init();
    title_init();
    build();
    vdp_reg(1, 0x74);                                   /* display and vblank interrupt on */
    __asm__ volatile("move.w #0x2300,%sr");
    for (;;) {
        u16 v = vblanks;
        while (vblanks == v) { }
        present();
        pad = read_pad(); hit = pad & ~prev; prev = pad;
        frame++;
        update();
        sound();
        build();
    }
}
