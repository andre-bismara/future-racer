#ifndef SOFT_H
#define SOFT_H
#include <stdint.h>
#include "platform.h"
extern uint32_t fb[SCREEN_W * SCREEN_H]; /* ARGB8888 */
void audio_render(int16_t *out, int samples);   /* 44100 Hz mono */
#endif
