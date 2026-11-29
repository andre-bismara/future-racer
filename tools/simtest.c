/* Headless race test: an autopilot drives every track; build with the game sources. */
#include <stdio.h>
static int polys, rects;
#include "../src/game.c"
/* gfx_poly: checks that polygons stay on screen and counts them */
void gfx_poly(const Point *p, int n, int r, int g, int b) {
    int i; (void)r; (void)g; (void)b;
    for (i = 0; i < n; i++) if (p[i].x < 0 || p[i].x > SCREEN_W || p[i].y < 0 || p[i].y > SCREEN_H) { printf("BAD POLY\n"); return; }
    polys++;
}
void gfx_rect(int x, int y, int w, int h, int r, int g, int b) { (void)x;(void)y;(void)w;(void)h;(void)r;(void)g;(void)b; rects++; }
void snd_engine(int s, int b, int o) { (void)s;(void)b;(void)o; }
void snd_beep(int h) { (void)h; }
void snd_music(int b, int l) { (void)b; (void)l; }
/* main: races every track with and without boost and prints the results */
int main(void) {
    int t, skill;
    for (t = 0; t < 3; t++) for (skill = 0; skill < 2; skill++) {
        int f, maxp = 0, maxr = 0;
        game_init(); trackNo = t; start_race();
        for (f = 0; f < 30 * 600 && state != ST_FINISH; f++) {
            int b = BTN_ACCEL, want = -curve_at(player.s + 1500) / 20;
            want = clampi(-want, -250, 250);
            if (player.x < -60) b |= BTN_RIGHT;
            if (player.x > 60) b |= BTN_LEFT;
            if (skill) b |= BTN_BOOST;
            (void)want;
            polys = rects = 0; game_update(b); game_render();
            if (polys > maxp) maxp = polys;
            if (rects > maxr) maxr = rects;
        }
        printf("track %d boost %d: finished=%d time=%d.%ds bestlap=%d place=%d maxpolys=%d maxrects=%d\n",
               t, skill, state == ST_FINISH, player.finish / 30, player.finish % 30 * 10 / 30, bestLap / 30, place, maxp, maxr);
    }
    return 0;
}
