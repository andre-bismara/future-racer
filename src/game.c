/* Future Racer - game logic and 3D renderer (integer math only, runs on a 33 MHz PS1). */
#include "platform.h"
#include "tables.h"

#define SEGS        256       /* track segments per lap */
#define SEG_LEN     640       /* sub-units of progress per segment */
#define TRACK_LEN   (SEGS * SEG_LEN)
#define ROAD_W      520       /* half width of the road */
#define WALL_X      700       /* the car cannot go further than this */
#define DRAW_DIST   36
#define FOCAL       200
#define NEAR_Z      80
#define LAPS        3
#define RIVALS      5
#define FPS         30
#define MAX_SPEED   300
#define BOOST_SPEED 390

typedef struct { int x, y, z; } Vec;
typedef struct { unsigned char r, g, b; } Color;

typedef struct {
    const char *name;
    int radius, wobA, freqA, wobB, freqB, hill, hillFreq;
    Color sky1, sky2, sun, ground1, ground2, road1, road2, edge1, edge2, prop, glow;
} Track;

/* The three tracks: name, shape parameters and colours */
static const Track TRACKS[3] = {
    { "NEON CITY", 15000, 2600, 3, 900, 5, 500, 2,
      {8,4,28}, {70,16,96}, {255,60,160}, {14,10,36}, {20,14,48}, {44,44,66}, {52,52,76},
      {0,240,255}, {255,40,170}, {34,24,70}, {0,240,255} },
    { "SOLAR DUNES", 16000, 2200, 4, 1200, 7, 900, 3,
      {40,8,30}, {200,80,30}, {255,220,60}, {120,52,24}, {138,64,28}, {56,44,48}, {66,52,56},
      {255,210,40}, {255,80,20}, {90,34,30}, {255,230,120} },
    { "ICE ORBIT", 17000, 3400, 5, 800, 8, 1100, 4,
      {0,2,10}, {10,40,80}, {180,230,255}, {30,70,104}, {38,84,122}, {40,52,70}, {48,62,84},
      {255,255,255}, {90,170,255}, {60,110,160}, {190,255,250} },
};

typedef struct {
    int s;        /* distance travelled since the start line (can exceed one lap) */
    int x;        /* lateral offset */
    int speed;    /* sub-units per frame x 1 */
    int finish;   /* race time in frames, 0 = still racing */
    int lane, top;
    Color col;
} Car;

/* Race states */
enum { ST_TITLE, ST_COUNT, ST_RACE, ST_PAUSE, ST_FINISH };

static Vec  path[SEGS];
static Car  player, rival[RIVALS];
static int  state, trackNo, timer, raceTime, lapStart, bestLap, lastLap, curLap;
static int  boost, boosting, prevButtons, frameCount, place, steerAnim;
static Vec  cam;
static int  camSin, camCos;

/* isin: sine from a lookup table (angle 0..1023, result scaled by 4096) */
static int isin(int a) { return SIN_TAB[a & 1023]; }
/* icos: cosine from the same table */
static int icos(int a) { return SIN_TAB[(a + 256) & 1023]; }
/* iabs: absolute value */
static int iabs(int a) { return a < 0 ? -a : a; }
/* clampi: limits a value to the range lo..hi */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* build_track: generates the centre-line points of the selected track */
static void build_track(void)
{
    const Track *t = &TRACKS[trackNo];
    int i;
    for (i = 0; i < SEGS; i++) {
        int a = i * 4; /* 256 segments x 4 = one turn */
        int r = t->radius + ((t->wobA * isin(a * t->freqA)) >> 12)
                          + ((t->wobB * isin(a * t->freqB + 200)) >> 12);
        path[i].x = (r * isin(a)) >> 12;
        path[i].z = (r * icos(a)) >> 12;
        path[i].y = (t->hill * isin(a * t->hillFreq)) >> 12;
    }
}

/* Centre of the road and the unit "right" vector at distance s. */
static void track_at(int s, Vec *pos, int *rx, int *rz)
{
    int i, f, j, k, dx, dz, len, ax, az;
    s %= TRACK_LEN; if (s < 0) s += TRACK_LEN;
    i = s / SEG_LEN; f = s % SEG_LEN; j = (i + 1) % SEGS; k = (i + SEGS - 1) % SEGS;
    pos->x = path[i].x + (path[j].x - path[i].x) * f / SEG_LEN;
    pos->y = path[i].y + (path[j].y - path[i].y) * f / SEG_LEN;
    pos->z = path[i].z + (path[j].z - path[i].z) * f / SEG_LEN;
    /* direction, blended between neighbours so the camera turns smoothly */
    ax = path[j].x - path[k].x; az = path[j].z - path[k].z;
    k = (i + 2) % SEGS;
    dx = ax + (path[k].x - path[i].x - ax) * f / SEG_LEN;
    dz = az + (path[k].z - path[i].z - az) * f / SEG_LEN;
    len = iabs(dx) > iabs(dz) ? iabs(dx) + iabs(dz) * 3 / 8 : iabs(dz) + iabs(dx) * 3 / 8;
    if (len == 0) len = 1;
    *rx = dz * 4096 / len;
    *rz = -dx * 4096 / len;
}

/* Heading (0..1023) of the track at segment i, used for curve force. */
static int curve_at(int s)
{
    Vec p; int ax, az, bx, bz;
    track_at(s, &p, &ax, &az);
    track_at(s + SEG_LEN * 3, &p, &bx, &bz);
    return (int)(((long)bx * az - (long)bz * ax) >> 12); /* >0: right-hand bend */
}

/* ------------------------------------------------------------------ projection */

/* to_view: converts a world point into camera space */
static Vec to_view(int x, int y, int z)
{
    Vec v; int dx = x - cam.x, dz = z - cam.z;
    v.x = (dx * camCos - dz * camSin) >> 12;
    v.z = (dx * camSin + dz * camCos) >> 12;
    v.y = y - cam.y;
    return v;
}

/* clip_edge: clips a 2D polygon against one screen edge */
static int clip_edge(const Point *in, int n, Point *out, int axis, int limit, int keepLess)
{
    int i, m = 0;
    for (i = 0; i < n; i++) {
        Point a = in[i], b = in[(i + 1) % n];
        int va = axis ? a.y : a.x, vb = axis ? b.y : b.x;
        int ia = keepLess ? va <= limit : va >= limit;
        int ib = keepLess ? vb <= limit : vb >= limit;
        if (ia) out[m++] = a;
        if (ia != ib) {
            Point c, t;
            if (va > vb) { int k = va; va = vb; vb = k; t = a; a = b; b = t; }
            if (axis) { c.y = limit; c.x = a.x + (b.x - a.x) * (limit - va) / (vb - va); }
            else      { c.x = limit; c.y = a.y + (b.y - a.y) * (limit - va) / (vb - va); }
            out[m++] = c;
        }
    }
    return m;
}

/* poly2d: clips a polygon to the screen and draws it */
static void poly2d(const Point *p, int n, Color c)
{
    Point a[16], b[16];
    n = clip_edge(p, n, a, 0, 0, 0);            if (n < 3) return;
    n = clip_edge(a, n, b, 0, SCREEN_W, 1);     if (n < 3) return;
    n = clip_edge(b, n, a, 1, 0, 0);            if (n < 3) return;
    n = clip_edge(a, n, b, 1, SCREEN_H, 1);     if (n < 3) return;
    gfx_poly(b, n, c.r, c.g, c.b);
}

/* Draws a view-space convex polygon (up to 4 corners) with near-plane clipping. */
static void poly3d(const Vec *v, int n, Color c)
{
    Vec o[8]; Point p[8]; int i, m = 0;
    for (i = 0; i < n; i++) {
        Vec a = v[i], b = v[(i + 1) % n];
        int ia = a.z >= NEAR_Z, ib = b.z >= NEAR_Z;
        if (ia) o[m++] = a;
        if (ia != ib) {
            Vec q, t; int num, den;
            if (a.z > b.z) { t = a; a = b; b = t; }
            num = NEAR_Z - a.z; den = b.z - a.z;
            q.x = a.x + (b.x - a.x) * num / den;
            q.y = a.y + (b.y - a.y) * num / den;
            q.z = NEAR_Z;
            o[m++] = q;
        }
    }
    if (m < 3) return;
    for (i = 0; i < m; i++) {
        p[i].x = clampi(SCREEN_W / 2 + o[i].x * FOCAL / o[i].z, -8000, 8000);
        p[i].y = clampi(SCREEN_H / 2 - o[i].y * FOCAL / o[i].z, -8000, 8000);
    }
    poly2d(p, m, c);
}

/* quad3d: draws a four-cornered 3D face */
static void quad3d(Vec a, Vec b, Vec c, Vec d, Color col)
{
    Vec v[4]; v[0] = a; v[1] = b; v[2] = c; v[3] = d;
    poly3d(v, 4, col);
}

/* fade: blends two colours (used for fog) */
static Color fade(Color c, Color to, int k) /* k: 0 = c, 256 = to */
{
    Color r;
    r.r = c.r + (to.r - c.r) * k / 256;
    r.g = c.g + (to.g - c.g) * k / 256;
    r.b = c.b + (to.b - c.b) * k / 256;
    return r;
}

/* ------------------------------------------------------------------ font */

static const char FONT_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:/.-<>!+'";
static const unsigned char FONT[][7] = {
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
 {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
 {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,27,17},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,6,8,16,31},{30,1,1,14,1,1,30},
 {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
 {14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
 {0,4,0,0,0,4,0},{1,1,2,4,8,16,16},{0,0,0,0,0,0,4},{0,0,0,31,0,0,0},
 {2,4,8,16,8,4,2},{8,4,2,1,2,4,8},{4,4,4,4,4,0,4},{0,4,4,31,4,4,0},{4,4,0,0,0,0,0}
};

/* str_len: length of a string */
static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* text: draws a string with the built-in 5x7 font */
static void text(int x, int y, const char *s, int scale, int r, int g, int b)
{
    for (; *s; s++, x += 6 * scale) {
        int g_i = 0, row, col;
        if (*s == ' ') continue;
        while (FONT_CHARS[g_i] && FONT_CHARS[g_i] != *s) g_i++;
        if (!FONT_CHARS[g_i]) continue;
        for (row = 0; row < 7; row++) {
            int bits = FONT[g_i][row];
            for (col = 0; col < 5; col++) {
                int run = 0;
                while (col + run < 5 && (bits & (16 >> (col + run)))) run++;
                if (run) {
                    gfx_rect(x + col * scale, y + row * scale, run * scale, scale, r, g, b);
                    col += run;
                }
            }
        }
    }
}

/* text_shadow: text with a black drop shadow */
static void text_shadow(int x, int y, const char *s, int scale, int r, int g, int b)
{
    text(x + 1, y + 1, s, scale, 0, 0, 0);
    text(x, y, s, scale, r, g, b);
}

/* text_center: horizontally centred text */
static void text_center(int y, const char *s, int scale, int r, int g, int b)
{
    text_shadow((SCREEN_W - (str_len(s) * 6 - 1) * scale) / 2, y, s, scale, r, g, b);
}

/* put_str: appends a string to a buffer */
static char *put_str(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
/* put_num: appends a number, zero-padded to 'digits' */
static char *put_num(char *d, int v, int digits)
{
    char t[12]; int n = 0;
    do { t[n++] = '0' + v % 10; v /= 10; } while (v);
    while (n < digits) t[n++] = '0';
    while (n) *d++ = t[--n];
    *d = 0; return d;
}
/* put_time: formats a frame count as M:SS.cc */
static void put_time(char *d, int frames)
{
    int cs = frames * 100 / FPS;
    d = put_num(d, cs / 6000, 1); d = put_str(d, ":");
    d = put_num(d, cs / 100 % 60, 2); d = put_str(d, ".");
    put_num(d, cs % 100, 2);
}

/* ------------------------------------------------------------------ race logic */

/* start_race: resets the player, rivals and counters and starts the countdown */
static void start_race(void)
{
    static const Color cols[RIVALS] = {{255,200,0},{60,255,90},{190,80,255},{255,110,20},{230,230,240}};
    int i;
    build_track();
    player.s = 0; player.x = 0; player.speed = 0; player.finish = 0;
    player.col.r = 255; player.col.g = 40; player.col.b = 70;
    for (i = 0; i < RIVALS; i++) {
        rival[i].s = 900 + i * 700;
        rival[i].lane = (i & 1) ? 260 : -260;
        rival[i].x = rival[i].lane;
        rival[i].speed = 0; rival[i].finish = 0;
        rival[i].top = 232 + i * 9 + trackNo * 2;
        rival[i].col = cols[i];
    }
    state = ST_COUNT; timer = FPS * 3; raceTime = 0; lapStart = 0; bestLap = 0; lastLap = 0;
    curLap = 1; boost = 100; boosting = 0; place = RIVALS + 1;
}

/* update_rivals: moves the computer cars, with rubber banding, lane weaving and collisions */
static void update_rivals(void)
{
    int i;
    for (i = 0; i < RIVALS; i++) {
        Car *c = &rival[i];
        int target = c->top, gap = c->s - player.s;
        if (gap > 9000) target -= 30;       /* gentle rubber band */
        if (gap < -9000) target += 25;
        if (c->speed < target) c->speed += 3; else c->speed -= 2;
        c->s += c->speed;
        /* weave between lanes */
        {
            int want = c->lane + ((140 * isin(c->s / 100 + i * 170)) >> 12);
            c->x += clampi(want - c->x, -8, 8);
        }
        if (!c->finish && c->s >= TRACK_LEN * LAPS) c->finish = raceTime;
        /* bumping */
        if (!player.finish && iabs(c->s - player.s) < 500 && iabs(c->x - player.x) < 190) {
            int push = player.x < c->x ? -1 : 1;
            player.x += push * 24;
            c->x -= push * 14;
            if (player.s < c->s && player.speed > c->speed - 20) {
                player.speed = c->speed * 3 / 4; c->speed += 12; snd_beep(0);
            }
        }
    }
}

/* drive_player: applies steering, throttle, brake, boost, curve drift and walls */
static void drive_player(int btn)
{
    int steer = 0, limit, curve;
    if (btn & BTN_LEFT) steer--;
    if (btn & BTN_RIGHT) steer++;
    steerAnim += clampi(steer * 8 - steerAnim, -2, 2);

    boosting = (btn & BTN_BOOST) && boost > 0 && player.speed > 80;
    limit = boosting ? BOOST_SPEED : MAX_SPEED;
    if (boosting) { boost -= 2; if (boost < 0) boost = 0; player.speed += 8; }
    else if (frameCount % 6 == 0 && boost < 100) boost++;

    if (btn & BTN_ACCEL)      player.speed += player.speed < 160 ? 5 : 3;
    else if (btn & BTN_BRAKE) player.speed -= 10;
    else                      player.speed -= 2;
    if (player.speed > limit) player.speed -= 6;

    curve = curve_at(player.s);
    player.x += steer * (12 + player.speed / 12) * (player.speed > 0);
    player.x -= curve * player.speed / 6400;     /* centrifugal drift */

    if (iabs(player.x) > ROAD_W && player.speed > 150) player.speed -= 7;  /* rumble zone */
    if (iabs(player.x) > WALL_X) {
        player.x = player.x < 0 ? -WALL_X : WALL_X;
        if (player.speed > 110) { player.speed -= 12; snd_beep(0); }
    }
    player.speed = clampi(player.speed, 0, BOOST_SPEED);
    player.s += player.speed;
}

/* update_place: computes the player's race position */
static void update_place(void)
{
    int i, p = 1;
    for (i = 0; i < RIVALS; i++)
        if (rival[i].finish ? (!player.finish || rival[i].finish < player.finish)
                            : (!player.finish && rival[i].s > player.s)) p++;
    place = p;
}

/* Original chiptune: 4 bars of 16th-ish steps (one step = 4 frames), bass + lead. 0 = rest. */
static const short BASS[64] = {
    110,0,110,220,110,0,110,220,110,0,110,220,110,0,131,147,
     87,0, 87,175, 87,0, 87,175, 87,0, 87,175, 87,0, 98,104,
    131,0,131,262,131,0,131,262,131,0,131,262,131,0,123,110,
     98,0, 98,196, 98,0, 98,196, 98,0, 98,196, 98,0,104,123 };
static const short LEAD[64] = {
    440,0,523,0,659,0,523,440,0,440,523,587,659,0,0,0,
    349,0,440,0,523,0,440,349,0,349,440,523,587,0,523,0,
    523,0,659,0,784,0,659,523,0,523,659,698,784,0,880,0,
    392,0,494,0,587,0,494,392,0,587,659,587,494,0,392,0 };

/* update_music: plays the next step of the music */
static void update_music(void)
{
    static int tick;
    int i;
    if (state == ST_PAUSE) { snd_music(0, 0); return; }
    i = (tick++ / 4) & 63;
    /* the title screen plays the bass line and a sparser melody */
    snd_music(BASS[i], (state == ST_TITLE && (i & 1)) ? 0 : LEAD[i]);
}

/* game_init: starts at the title screen */
void game_init(void) { state = ST_TITLE; trackNo = 0; build_track(); }

/* game_update: advances the game by one frame according to its state */
void game_update(int btn)
{
    int hit = btn & ~prevButtons;
    prevButtons = btn;
    frameCount++;

    switch (state) {
    case ST_TITLE:
        if (hit & BTN_LEFT)  { trackNo = (trackNo + 2) % 3; build_track(); snd_beep(1); }
        if (hit & BTN_RIGHT) { trackNo = (trackNo + 1) % 3; build_track(); snd_beep(1); }
        if (hit & (BTN_START | BTN_ACCEL)) { start_race(); snd_beep(1); }
        player.s += 160; player.x = 0;
        break;
    case ST_COUNT:
        if (timer % FPS == 0) snd_beep(0);
        if (--timer <= 0) { state = ST_RACE; snd_beep(1); }
        break;
    case ST_RACE:
        if (hit & BTN_START) { state = ST_PAUSE; break; }
        raceTime++;
        drive_player(btn);
        update_rivals();
        if (player.s >= curLap * TRACK_LEN) {
            lastLap = raceTime - lapStart; lapStart = raceTime;
            if (!bestLap || lastLap < bestLap) bestLap = lastLap;
            snd_beep(1);
            if (curLap == LAPS) { player.finish = raceTime; update_place(); state = ST_FINISH; timer = 0; break; }
            curLap++; boost = 100;
        }
        update_place();
        break;
    case ST_PAUSE:
        if (hit & BTN_START) state = ST_RACE;
        if (hit & BTN_BACK) { state = ST_TITLE; build_track(); }
        break;
    case ST_FINISH:
        timer++;
        player.speed += clampi(120 - player.speed, -4, 4);
        player.s += player.speed;
        player.x -= player.x / 10;
        boosting = 0;
        if (timer > FPS && (hit & (BTN_START | BTN_BACK))) state = ST_TITLE;
        break;
    }
    update_music();
    snd_engine(player.speed, boosting, state == ST_RACE || state == ST_COUNT || state == ST_FINISH);
}

/* ------------------------------------------------------------------ rendering */

/* draw_backdrop: draws sky, stars, sun, skyline and ground */
static void draw_backdrop(int heading)
{
    const Track *t = &TRACKS[trackNo];
    int i, horizon = SCREEN_H / 2 + 6, sunX;
    for (i = 0; i < 12; i++) {
        Color c = fade(t->sky1, t->sky2, i * 256 / 11);
        gfx_rect(0, i * horizon / 12, SCREEN_W, horizon / 12 + 1, c.r, c.g, c.b);
    }
    for (i = 0; i < 40; i++) {              /* stars */
        int x = (i * 137 + 29 - heading * 2) & 511, y = (i * 53) % 70;
        if (x < SCREEN_W) gfx_rect(x, y, 1 + (i % 9 == 0), 1, 220, 220, 255);
    }
    sunX = ((512 + 160 - heading * 2) & 2047) - 512;
    if (sunX > -60 && sunX < SCREEN_W + 60) { /* striped retro sun */
        for (i = 0; i < 40; i += 2) {
            int dy = i - 20, w = 0;
            Color c = fade(t->sun, t->sky2, i * 3);
            while ((w + 1) * (w + 1) + dy * dy * 4 / 3 <= 28 * 28) w++;
            if (sunX - w >= 0 && sunX + w <= SCREEN_W && w)
                gfx_rect(sunX - w, 58 + i * 3 / 2, w * 2, i > 24 ? 2 : 3, c.r, c.g, c.b);
        }
    }
    for (i = 0; i < 24; i++) {              /* distant skyline */
        int x = ((i * 43 - heading * 3) & 1023) - 60, h = 12 + (i * 29) % 34, w = 18 + (i * 7) % 20;
        Color c = fade(t->prop, t->sky2, 100);
        if (x < SCREEN_W && x + w > 0) {
            int x0 = x < 0 ? 0 : x, x1 = x + w > SCREEN_W ? SCREEN_W : x + w;
            if (trackNo == 1) {
                Point p[3];
                p[0].x = x - 14; p[0].y = horizon; p[1].x = x + w / 2; p[1].y = horizon - h; p[2].x = x + w + 14; p[2].y = horizon;
                poly2d(p, 3, c);
            } else {
                gfx_rect(x0, horizon - h, x1 - x0, h, c.r, c.g, c.b);
                if (x + 4 >= 0 && x + 6 < SCREEN_W)
                    gfx_rect(x + 4, horizon - h + 4, 2, 2, t->glow.r, t->glow.g, t->glow.b);
            }
        }
    }
    gfx_rect(0, horizon, SCREEN_W, SCREEN_H - horizon, t->ground1.r, t->ground1.g, t->ground1.b);
}

/* A low-poly hover car. (x,y,z) is the ground point, (fx,fz) forward, (rx,rz) right. */
static void draw_car(int s, int x, Color col, int roll, int flame)
{
    Vec c, v[12]; int rx, rz, fx, fz, i, bob;
    static const short M[12][3] = { /* right, up, forward */
        {-95,30,-130},{95,30,-130},{35,28,170},{-35,28,170},     /* hull bottom */
        {-85,70,-120},{85,70,-120},{26,45,150},{-26,45,150},     /* hull top */
        {-40,112,-70},{40,112,-70},{28,100,15},{-28,100,15}      /* canopy */
    };
    Color dark = {col.r / 2, col.g / 2, col.b / 2}, mid = {col.r * 3 / 4, col.g * 3 / 4, col.b * 3 / 4};
    Color glass = {70,200,255}, glass2 = {30,90,140}, black = {8,8,14}, fire = {80,230,255}, white = {255,255,255};
    track_at(s, &c, &rx, &rz);
    fx = -rz; fz = rx;
    c.x += (rx * x) >> 12; c.z += (rz * x) >> 12;
    bob = isin(frameCount * 60 + s) >> 10;
    { /* shadow */
        static const short S[4][2] = {{-110,-130},{110,-130},{50,170},{-50,170}};
        for (i = 0; i < 4; i++)
            v[i] = to_view(c.x + ((rx * S[i][0] + fx * S[i][1]) >> 12), c.y + 2,
                           c.z + ((rz * S[i][0] + fz * S[i][1]) >> 12));
        quad3d(v[0], v[1], v[2], v[3], black);
    }
    for (i = 0; i < 12; i++) {
        int lr = M[i][0], up = M[i][1] + bob - (lr * roll >> 8), fw = M[i][2];
        v[i] = to_view(c.x + ((rx * lr + fx * fw) >> 12), c.y + up, c.z + ((rz * lr + fz * fw) >> 12));
    }
    if (v[0].z < NEAR_Z || v[1].z < NEAR_Z) return;
    /* far to near: nose, visible flank, deck, canopy, rear, spoiler */
    quad3d(v[3], v[2], v[6], v[7], dark);
    if (v[1].x < 0) quad3d(v[1], v[2], v[6], v[5], mid);
    if (v[0].x > 0) quad3d(v[3], v[0], v[4], v[7], mid);
    quad3d(v[4], v[5], v[6], v[7], col);
    if (v[9].x < 0) quad3d(v[5], v[6], v[10], v[9], glass2);
    if (v[8].x > 0) quad3d(v[7], v[4], v[8], v[11], glass2);
    quad3d(v[8], v[9], v[10], v[11], glass);
    quad3d(v[4], v[5], v[9], v[8], glass2);
    quad3d(v[0], v[1], v[5], v[4], dark);
    for (i = -1; i <= 1; i += 2) { /* thrusters */
        Vec q[4]; int k, w = flame ? 34 : 24;
        static const short O[4][2] = {{-1,-1},{1,-1},{1,1},{-1,1}};
        for (k = 0; k < 4; k++) {
            int lr = i * 48 + O[k][0] * w, up = 50 + O[k][1] * (w / 2) + bob;
            q[k] = to_view(c.x + ((rx * lr - fx * 134) >> 12), c.y + up, c.z + ((rz * lr - fz * 134) >> 12));
        }
        poly3d(q, 4, (flame && (frameCount & 1)) ? white : fire);
    }
    { /* spoiler: two struts and a wing */
        static const short W[12][2] = {
            {-125,104},{125,104},{125,120},{-125,120},
            {-80,66},{-68,66},{-68,104},{-80,104},
            {68,66},{80,66},{80,104},{68,104}
        };
        Vec q[12];
        for (i = 0; i < 12; i++) {
            int lr = W[i][0], up = W[i][1] + bob - (lr * roll >> 8);
            q[i] = to_view(c.x + ((rx * lr - fx * 128) >> 12), c.y + up, c.z + ((rz * lr - fz * 128) >> 12));
        }
        poly3d(q + 4, 4, mid); poly3d(q + 8, 4, mid); poly3d(q, 4, col);
    }
}

/* draw_world: draws road, scenery and rival cars from far to near */
static void draw_world(int camS)
{
    const Track *t = &TRACKS[trackNo];
    Vec L[DRAW_DIST + 1][6];
    int base = camS / SEG_LEN, k, i;
    for (k = 0; k <= DRAW_DIST; k++) {
        Vec c; int rx, rz;
        static const int OFF[6] = {-2400, -ROAD_W - 110, -ROAD_W, ROAD_W, ROAD_W + 110, 2400};
        track_at((base + k - 1) * SEG_LEN, &c, &rx, &rz);
        for (i = 0; i < 6; i++)
            L[k][i] = to_view(c.x + ((rx * OFF[i]) >> 12), c.y, c.z + ((rz * OFF[i]) >> 12));
    }
    for (k = DRAW_DIST - 1; k >= 0; k--) {   /* far to near */
        int seg = (base + k - 1 + SEGS) % SEGS;
        int fog = k < 14 ? 0 : (k - 14) * 256 / (DRAW_DIST - 13);
        int band = (seg >> 1) & 1;
        Vec *a = L[k], *b = L[k + 1];
        Color ground = fade(band ? t->ground1 : t->ground2, t->sky2, fog);
        Color road = fade(band ? t->road1 : t->road2, t->sky2, fog);
        Color edge = fade(band ? t->edge1 : t->edge2, t->sky2, fog);
        if (a[2].z < -600 && b[2].z < -600) continue;
        quad3d(a[0], a[1], b[1], b[0], ground);
        quad3d(a[4], a[5], b[5], b[4], ground);
        quad3d(a[1], a[2], b[2], b[1], edge);
        quad3d(a[3], a[4], b[4], b[3], edge);
        quad3d(a[2], a[3], b[3], b[2], road);
        if (seg == 0) {                      /* start / finish line */
            for (i = 0; i < 8; i++) {
                Vec p0 = a[2], p1 = a[2], q0 = b[2], q1 = b[2];
                Color c = {235,235,235}, d = {20,20,20};
                p0.x += (a[3].x - a[2].x) * i / 8;     p0.z += (a[3].z - a[2].z) * i / 8;
                p1.x += (a[3].x - a[2].x) * (i+1) / 8; p1.z += (a[3].z - a[2].z) * (i+1) / 8;
                q0.x += (b[3].x - b[2].x) * i / 8;     q0.z += (b[3].z - b[2].z) * i / 8;
                q1.x += (b[3].x - b[2].x) * (i+1) / 8; q1.z += (b[3].z - b[2].z) * (i+1) / 8;
                p0.y = a[2].y + (a[3].y - a[2].y) * i / 8; p1.y = p0.y;
                quad3d(p0, p1, q1, q0, (i & 1) ? c : d);
            }
        } else if (band && k < 24) {         /* lane markers */
            Vec p0 = a[2], p1 = a[2], q0 = b[2], q1 = b[2];
            Color c = fade(t->glow, t->sky2, fog);
            p0.x = (a[2].x * 51 + a[3].x * 49) / 100; p0.z = (a[2].z * 51 + a[3].z * 49) / 100;
            p1.x = (a[2].x * 49 + a[3].x * 51) / 100; p1.z = (a[2].z * 49 + a[3].z * 51) / 100;
            q0.x = (b[2].x * 51 + b[3].x * 49) / 100; q0.z = (b[2].z * 51 + b[3].z * 49) / 100;
            q1.x = (b[2].x * 49 + b[3].x * 51) / 100; q1.z = (b[2].z * 49 + b[3].z * 51) / 100;
            p0.y = p1.y = (a[2].y + a[3].y) / 2; q0.y = q1.y = (b[2].y + b[3].y) / 2;
            quad3d(p0, p1, q1, q0, c);
        }
        /* roadside towers */
        if (seg % 4 == 0) for (i = 0; i < 2; i++) {
            Vec n = i ? a[4] : a[1], o = i ? a[5] : a[0], p, q, r, s;
            int h = 300 + (seg * 97 + i * 211) % 900, d = 8 + (seg * 5 + i * 3) % 14;
            Color body = fade(t->prop, t->sky2, fog), lit = fade(t->glow, t->sky2, fog);
            p.x = n.x + (o.x - n.x) * d / 100; p.z = n.z + (o.z - n.z) * d / 100; p.y = n.y;
            q.x = n.x + (o.x - n.x) * (d + 14) / 100; q.z = n.z + (o.z - n.z) * (d + 14) / 100; q.y = n.y;
            if (p.z < NEAR_Z * 2 || q.z < NEAR_Z * 2) continue;
            r = q; r.y += h; s = p; s.y += h;
            quad3d(p, q, r, s, body);
            { Vec e = s, f = r; e.y += 40; f.y += 40; quad3d(s, r, f, e, lit); }
            if (k < 20) { Vec e = p, f = q; e.y += h / 2; f.y += h / 2;
                          { Vec g2 = f, h2 = e; g2.y += 24; h2.y += 24; quad3d(e, f, g2, h2, lit); } }
        }
        if (seg % 64 == 32 || seg == 0) {    /* neon gates */
            Vec p = a[1], q = a[4], p2, q2, p3, q3, in;
            Color c = fade(seg ? t->edge2 : t->glow, t->sky2, fog);
            if (p.z > NEAR_Z * 2 && q.z > NEAR_Z * 2) {
                p2 = p; p2.y += 560; q2 = q; q2.y += 560; p3 = p; p3.y += 640; q3 = q; q3.y += 640;
                quad3d(p2, q2, q3, p3, c);
                in = p; in.x += (q.x - p.x) / 28; in.z += (q.z - p.z) / 28;
                { Vec t2 = in; t2.y += 560; quad3d(p, in, t2, p2, c); }
                in = q; in.x += (p.x - q.x) / 28; in.z += (p.z - q.z) / 28;
                { Vec t2 = in; t2.y += 560; quad3d(in, q, q2, t2, c); }
            }
        }
        /* cars standing on this segment */
        if (state != ST_TITLE) {
            int order[RIVALS], n = 0, j;
            for (i = 0; i < RIVALS; i++) {
                int rel = (rival[i].s - (base + k - 1) * SEG_LEN) % TRACK_LEN;
                if (rel < 0) rel += TRACK_LEN;
                if (rel < SEG_LEN) {
                    for (j = n; j > 0 && (rival[order[j-1]].s % SEG_LEN) < (rival[i].s % SEG_LEN); j--) order[j] = order[j-1];
                    order[j] = i; n++;
                }
            }
            for (j = 0; j < n; j++) draw_car(rival[order[j]].s, rival[order[j]].x, rival[order[j]].col, 0, 0);
        }
    }
}

/* draw_hud: draws lap, position, times, speed and boost bar */
static void draw_hud(void)
{
    char buf[32], *d;
    int i, kmh = player.speed * 5 / 4;
    d = put_str(buf, "LAP "); d = put_num(d, curLap, 1); d = put_str(d, "/"); put_num(d, LAPS, 1);
    text_shadow(8, 8, buf, 1, 255, 255, 255);
    d = put_str(buf, "POS "); d = put_num(d, place, 1); d = put_str(d, "/"); put_num(d, RIVALS + 1, 1);
    text_shadow(8, 20, buf, 2, 255, 220, 60);
    put_time(buf, raceTime); text_shadow(262, 8, buf, 1, 255, 255, 255);
    if (bestLap) { d = put_str(buf, "BEST "); put_time(d, bestLap); text_shadow(232, 20, buf, 1, 120, 255, 200); }
    put_num(buf, kmh, 3); text_shadow(238, 208, buf, 3, 255, 255, 255);
    text_shadow(294, 222, "KMH", 1, 0, 240, 255);
    text_shadow(8, 212, "BOOST", 1, 0, 240, 255);
    gfx_rect(8, 222, 82, 8, 20, 20, 40);
    for (i = 0; i < boost / 5; i++) gfx_rect(9 + i * 4, 223, 3, 6, i < 5 ? 255 : 0, i < 5 ? 80 : 240, 255);
}

/* game_render: places the camera and draws the whole frame */
void game_render(void)
{
    const Track *t = &TRACKS[trackNo];
    Vec c; int rx, rz, camS, yawHeading, camX;
    char buf[40], *d;

    camS = player.s - 1250;
    track_at(camS + 625, &c, &rx, &rz);
    camSin = -rz; camCos = rx;               /* forward = (-rz, rx) */
    track_at(camS, &c, &rx, &rz);
    camX = player.x * 3 / 4;
    cam.x = c.x + ((camCos * camX) >> 12);
    cam.z = c.z - ((camSin * camX) >> 12);
    cam.y = c.y + 270;

    /* heading for the parallax backdrop */
    {
        int best = 0, bestDot = -0x7fffffff, a;
        for (a = 0; a < 1024; a += 4) {
            int dot = isin(a) * (-camSin) + icos(a) * camCos;
            if (dot > bestDot) { bestDot = dot; best = a; }
        }
        yawHeading = best;
    }
    draw_backdrop(yawHeading);
    draw_world(((camS % TRACK_LEN) + TRACK_LEN) % TRACK_LEN);
    if (state != ST_TITLE) draw_car(player.s, player.x, player.col, steerAnim, boosting);

    if (state == ST_TITLE) {
        text_center(30, "FUTURE", 5, 0, 240, 255);
        text_center(72, "RACER", 5, 255, 40, 170);
        d = put_str(buf, "<  "); d = put_str(d, t->name); put_str(d, "  >");
        text_center(142, buf, 2, 255, 255, 255);
        if ((frameCount / 15) & 1) text_center(172, "PRESS START", 2, 255, 220, 60);
        gfx_rect(0, 198, SCREEN_W, 38, 8, 6, 20);
        text_center(206, "LEFT/RIGHT: TRACK   3 LAPS   6 RACERS", 1, 200, 200, 230);
        text_center(222, "ACCELERATE - BRAKE - BOOST", 1, 140, 140, 180);
        return;
    }
    draw_hud();
    if (state == ST_COUNT) {
        put_num(buf, (timer + FPS - 1) / FPS, 1);
        text_center(70, buf, 6, 255, 220, 60);
    } else if (state == ST_RACE && raceTime < FPS) {
        text_center(70, "GO!", 6, 80, 255, 120);
    } else if (state == ST_RACE && curLap == LAPS && raceTime - lapStart < FPS * 2) {
        text_center(60, "FINAL LAP", 3, 255, 80, 80);
    } else if (state == ST_PAUSE) {
        text_center(80, "PAUSED", 4, 255, 255, 255);
        text_center(124, "START: RESUME", 1, 255, 220, 60);
        text_center(138, "SELECT / BACKSPACE: MENU", 1, 255, 220, 60);
    } else if (state == ST_FINISH) {
        text_center(48, place == 1 ? "YOU WIN!" : "FINISH!", 4, 255, 220, 60);
        d = put_str(buf, "POSITION "); put_num(d, place, 1);
        text_center(92, buf, 2, 255, 255, 255);
        d = put_str(buf, "TIME "); put_time(d, player.finish);
        text_center(114, buf, 2, 255, 255, 255);
        d = put_str(buf, "BEST LAP "); put_time(d, bestLap);
        text_center(136, buf, 1, 120, 255, 200);
        if (timer > FPS) text_center(166, "PRESS START", 2, 0, 240, 255);
    }
}
