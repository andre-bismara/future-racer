/* Future Racer - platform interface shared by the desktop and PlayStation builds. */
#ifndef PLATFORM_H
#define PLATFORM_H

#define SCREEN_W 320
#define SCREEN_H 240

enum {
    BTN_LEFT = 1, BTN_RIGHT = 2, BTN_UP = 4, BTN_DOWN = 8,
    BTN_ACCEL = 16, BTN_BRAKE = 32, BTN_BOOST = 64,
    BTN_START = 128, BTN_BACK = 256
};

typedef struct { int x, y; } Point;

/* Drawing happens in submission order (painter's algorithm). */
void gfx_poly(const Point *p, int n, int r, int g, int b); /* convex, already on screen */
void gfx_rect(int x, int y, int w, int h, int r, int g, int b);

void snd_engine(int speed, int boosting, int on); /* speed: 0..400 */
void snd_beep(int high);
void snd_music(int bassHz, int leadHz); /* 0 = silent; held until the next call */

void game_init(void);
void game_update(int buttons); /* fixed 30 Hz step */
void game_render(void);

#endif
