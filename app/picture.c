#include "picture.h"

#include <math.h>
#include <string.h>

#include "../shared.h"

static float ramp(float x, float lo, float hi) {
	x = (x - lo) / (hi - lo);
	return x < 0 ? 0 : x > 1 ? 1 : x;
}

/* rgb over what is there, a from 0 to 1. */
static void lay(unsigned char *c, uint32_t rgb, float a) {
	float under = (float)c[3] / 255 * (1 - a), all = a + under;
	for (int i = 0; i < 3 && all > 0; i++)
		c[i] = (unsigned char)(((float)(rgb >> (16 - 8 * i) & 0xFF) * a + (float)c[i] * under) / all + 0.5f);
	c[3] = (unsigned char)(all * 255 + 0.5f);
}

static uint32_t mix(uint32_t a, uint32_t b, float t) {
	uint32_t out = 0;
	for (int s = 0; s < 24; s += 8)
		out |= (uint32_t)((float)(a >> s & 0xFF) + ((float)(b >> s & 0xFF) - (float)(a >> s & 0xFF)) * t + 0.5f) << s;
	return out;
}

/* Distance to a box with round corners. */
static float box(float x, float y, float l, float t, float r, float b, float round) {
	float dx = fabsf(x - (l + r) / 2) - (r - l) / 2 + round, dy = fabsf(y - (t + b) / 2) - (b - t) / 2 + round;
	float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0, in = dx > dy ? dx : dy;
	return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - round;
}

void picture_battery(unsigned char *dst, uint32_t rgb, int level) {
	memset(dst, 0, VC_CELL_W * VC_CELL_H * 4);
	for (int y = 0; y < VC_CELL_H; y++)
		for (int x = 0; x < VC_CELL_W; x++) {
			unsigned char *c = dst + (y * VC_CELL_W + x) * 4;
			float u = (float)x + 0.5f, v = (float)y + 0.5f;
			/* like Sony's: its tip on the left, emptying from there */
			float tip = box(u, v, 3, 10, 9, 18, 1.5f), body = box(u, v, 6, 5, 45, 23, 3);
			lay(c, 0x1C1418, 1 - ramp(tip < body ? tip : body, -0.5f, 0.5f));
			lay(c, 0xFFFFFF, 1 - ramp(box(u, v, 8, 7, 43, 21, 1.5f), -0.5f, 0.5f));
			float from = 41.5f - 32 * (float)level / 4;
			uint32_t fill = mix(mix(rgb, 0xFFFFFF, 0.25f), mix(rgb, 0, 0.15f), ramp(v, 8, 20));
			if (level > 0)
				lay(c, fill, 1 - ramp(box(u, v, from, 8.5f, 41.5f, 19.5f, 1), -0.5f, 0.5f));
			else /* nearly empty: a red sliver */
				lay(c, 0xD02020, 1 - ramp(box(u, v, 38.5f, 8.5f, 41.5f, 19.5f, 1), -0.5f, 0.5f));
		}
}
