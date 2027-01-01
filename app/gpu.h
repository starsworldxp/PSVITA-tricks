/* The graphics chip puts finished pictures on the screen: moved, scaled, tinted and
 * faded, which it does far faster than the processor could draw them again.
 * gpu_vita.c is the real one; tests/gpu_pc.c does the same on a computer. */
#ifndef GPU_H
#define GPU_H
#include <stdint.h>

#include "draw.h"

typedef struct Layer Layer; /* a picture in the chip's memory; pixels 0xAABBGGRR */
typedef struct { float x, y, w, h; } Place;

int gpu_init(void);
Layer *layer_new(int w, int h); /* or NULL */
void layer_free(Layer *l);
void layer_put(Layer *l, int x, int y, int w, int h, const uint32_t *px, int stride);
/* tint: what it is multiplied by; white leaves it as it is. */
void layer_draw(const Layer *l, Place from, Place to, uint32_t tint);
void gpu_fill(Place to, uint32_t c);
void gpu_within(Box b); /* all empty: everywhere again */
void gpu_start(void);
void gpu_end(void);              /* returns when it is all drawn */
void gpu_show(void);             /* puts it on the screen, at the screen's pace */
void gpu_start_aside(void);      /* like gpu_start, but nobody will see it: for gpu_read_aside after gpu_end */
void gpu_read_aside(uint32_t *px);
void gpu_read(uint32_t *px);     /* what was last shown */
#endif
