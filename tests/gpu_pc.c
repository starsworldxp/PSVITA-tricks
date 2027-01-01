/* The graphics chip's part, for the tests. */
#include "../app/gpu.h"

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../app/ui.h"

struct Layer { int w, h; uint32_t *px; };
static uint32_t screen[SCREEN_W * SCREEN_H], aside[SCREEN_W * SCREEN_H], *to = screen;
static Box window;
static int drawing;

int gpu_init(void) { return 1; }

Layer *layer_new(int w, int h) {
	assert(w > 0 && h > 0 && w <= 4096 && h <= 4096);
	Layer *l = malloc(sizeof(*l));
	*l = (Layer){w, h, malloc((size_t)(w * h) * 4)};
	memset(l->px, 0xA5, (size_t)(w * h) * 4); /* never to be seen */
	return l;
}

void layer_free(Layer *l) {
	if (l)
		free(l->px);
	free(l);
}

void layer_put(Layer *l, int x, int y, int w, int h, const uint32_t *px, int stride) {
	assert(x >= 0 && y >= 0 && x + w <= l->w && y + h <= l->h);
	for (int i = 0; i < h; i++)
		memcpy(l->px + (y + i) * l->w + x, px + i * stride, (size_t)w * 4);
}

static void put(int x, int y, const float *c) { /* red, green, blue, and how solid; 0 to 255 */
	uint32_t *d = &to[y * SCREEN_W + x], out = 0xFF000000;
	for (int k = 0; k < 3; k++)
		out |= (uint32_t)((float)(*d >> 8 * k & 255) * (1 - c[3] / 255) + c[k] * c[3] / 255 + 0.5f) << 8 * k;
	*d = out;
}

static int in(float v, int most) { return v < 0 ? 0 : v > (float)most ? most : (int)v; }

void layer_draw(const Layer *l, Place f, Place t, uint32_t tint) {
	assert(drawing && f.x >= 0 && f.y >= 0 && f.x + f.w <= (float)l->w && f.y + f.h <= (float)l->h && f.w > 0 && f.h > 0);
	for (int y = in(ceilf(t.y - 0.5f), SCREEN_H); y < in(ceilf(t.y + t.h - 0.5f), SCREEN_H); y++)
		for (int x = in(ceilf(t.x - 0.5f), SCREEN_W); x < in(ceilf(t.x + t.w - 0.5f), SCREEN_W); x++) {
			if (x < window.x || y < window.y || x >= window.x + window.w || y >= window.y + window.h)
				continue;
			float u = f.x + ((float)x + 0.5f - t.x) * f.w / t.w - 0.5f, v = f.y + ((float)y + 0.5f - t.y) * f.h / t.h - 0.5f;
			int x0 = (int)floorf(u), y0 = (int)floorf(v);
			float c[4] = {0};
			u -= (float)x0, v -= (float)y0;
			for (int i = 0; i < 4; i++) {
				float part = (i & 1 ? u : 1 - u) * (i >> 1 ? v : 1 - v);
				uint32_t p = l->px[in((float)(y0 + (i >> 1)), l->h - 1) * l->w + in((float)(x0 + (i & 1)), l->w - 1)];
				for (int k = 0; k < 4; k++)
					c[k] += part * (float)(p >> 8 * k & 255) * (float)(tint >> 8 * k & 255) / 255;
			}
			put(x, y, c);
		}
}

void gpu_fill(Place t, uint32_t p) {
	float c[4] = {(float)(p & 255), (float)(p >> 8 & 255), (float)(p >> 16 & 255), (float)(p >> 24)};
	assert(drawing);
	for (int y = in(t.y, SCREEN_H); y < in(t.y + t.h, SCREEN_H); y++)
		for (int x = in(t.x, SCREEN_W); x < in(t.x + t.w, SCREEN_W); x++)
			put(x, y, c);
}

void gpu_within(Box b) { window = b.w ? b : (Box){0, 0, SCREEN_W, SCREEN_H}; }

static void start(uint32_t *where) {
	assert(!drawing);
	drawing = 1;
	to = where;
	gpu_within((Box){0, 0, 0, 0});
	memset(to, 0, sizeof(screen));
}
void gpu_start(void) { start(screen); }
void gpu_start_aside(void) { start(aside); }
void gpu_end(void) { assert(drawing); drawing = 0; }
void gpu_show(void) { assert(!drawing); }
void gpu_read_aside(uint32_t *px) { memcpy(px, aside, sizeof(aside)); }
void gpu_read(uint32_t *px) { memcpy(px, screen, sizeof(screen)); }
