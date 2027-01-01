#include "draw.h"

#include <math.h>
#include <string.h>

#define MOST_W 960
#define MOST_H 544

static Canvas to;
static Box window; /* nothing is drawn outside it */

void draw_to(Canvas c) {
	to = c;
	window = (Box){0, 0, c.w, c.h};
}

static uint32_t swap(uint32_t rgb) { return 0xFF000000u | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | (rgb >> 16 & 0xFF); }

/* Both as in memory; two colours at a time. */
static inline uint32_t over(uint32_t d, uint32_t s, uint32_t a) {
	uint32_t rb = ((d & 0xFF00FF) * (256 - a) + (s & 0xFF00FF) * a) >> 8 & 0xFF00FF;
	uint32_t g = ((d & 0xFF00) * (256 - a) + (s & 0xFF00) * a) >> 8 & 0xFF00;
	return 0xFF000000u | rb | g;
}

uint32_t mix(uint32_t a, uint32_t b, int t) { return over(a, b, (uint32_t)t) & 0xFFFFFF; }

static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

static Box clip(Box b) {
	int x = imax(b.x, window.x), y = imax(b.y, window.y), r = imin(b.x + b.w, window.x + window.w), d = imin(b.y + b.h, window.y + window.h);
	return (Box){x, y, imax(r - x, 0), imax(d - y, 0)};
}

void draw_within(Box b) { window = b.w ? b : (Box){0, 0, to.w, to.h}; }

void fill(Box b, uint32_t rgb) {
	uint32_t c = swap(rgb);
	b = clip(b);
	for (int y = b.y; y < b.y + b.h; y++)
		for (int x = b.x; x < b.x + b.w; x++)
			to.px[y * to.w + x] = c;
}

void blend(Canvas dst, const uint32_t *a, const uint32_t *b, int t) {
	for (int i = 0; i < dst.w * dst.h; i++)
		dst.px[i] = over(a[i], b[i], (uint32_t)t);
}

void wash(const uint32_t small[WASH_H][WASH_W]) {
	enum { CELL = 32 };
	for (int y = 0; y < to.h; y++) {
		const uint32_t *a = small[y / CELL], *b = small[y / CELL + 1];
		uint32_t *row = to.px + y * to.w;
		int t = y % CELL;
		for (int i = 0; i < WASH_W - 1; i++, row += CELL) {
			int c[3], d[3];
			for (int k = 0; k < 3; k++) {
				int s = 8 * k, p = (int)(a[i] >> s & 0xFF) * (CELL - t) + (int)(b[i] >> s & 0xFF) * t;
				int q = (int)(a[i + 1] >> s & 0xFF) * (CELL - t) + (int)(b[i + 1] >> s & 0xFF) * t;
				c[k] = p * 128 + 2048, d[k] = (q - p) * 4; /* 4096 times the colour */
			}
			for (int k = 0; k < CELL; k++) {
				row[k] = 0xFF000000u | (uint32_t)(c[0] >> 12) << 16 | (uint32_t)(c[1] >> 12) << 8 | (uint32_t)(c[2] >> 12);
				c[0] += d[0], c[1] += d[1], c[2] += d[2];
			}
		}
	}
}

/* How far the middle of a dot is outside the box (less than 0: inside). */
static float outside(Box b, int r, int x, int y) {
	float dx = fabsf((float)x + 0.5f - (float)b.x - (float)b.w / 2) - (float)b.w / 2 + (float)r;
	float dy = fabsf((float)y + 0.5f - (float)b.y - (float)b.h / 2) - (float)b.h / 2 + (float)r;
	if (dx > 0 && dy > 0)
		return sqrtf(dx * dx + dy * dy) - (float)r;
	return (dx > dy ? dx : dy) - (float)r;
}

static int cover(float d) { return d <= -0.5f ? 256 : d >= 0.5f ? 0 : (int)((0.5f - d) * 256); }

/* Whether a dot needs no reckoning, being far enough from the corners and the rim. */
static int inner(Box b, int r, int rim, int x, int y) {
	int mid_y = y >= b.y + r && y < b.y + b.h - r, mid_x = x >= b.x + r && x < b.x + b.w - r;
	return (mid_y && x >= b.x + rim && x < b.x + b.w - rim) || (mid_x && y >= b.y + rim && y < b.y + b.h - rim);
}

void page(Box b, int r, uint32_t rgb) {
	uint32_t shade[257];
	int across[MOST_W]; /* reckoned once: the Vita's processor can't divide, and dividing per dot is slow */
	Box c = clip(b);
	for (int i = 0; i < c.w; i++) {
		int u = (c.x + i - b.x) * 256 / b.w;
		across[i] = (u - 56) * (u - 56) / 800 + u / 16;
	}
	for (int i = 0; i < 257; i++)
		shade[i] = swap(i > 128 ? mix(rgb, 0xFFFFFF, i - 128) : mix(rgb, 0, 128 - i));
	for (int y = c.y; y < c.y + c.h; y++) {
		int v = (y - b.y) * 256 / b.h, down = 194 - v * v / 1000 - v / 10;
		for (int x = c.x; x < c.x + c.w; x++) {
			int l = down - across[x - c.x];
			uint32_t *d = &to.px[y * to.w + x];
			int a = y >= b.y + r || inner(b, r, 0, x, y) ? 256 : cover(outside(b, r, x, y)); /* its foot is square */
			*d = a == 256 ? shade[l] : over(*d, shade[l], (uint32_t)a);
		}
	}
}

/* The dots of row y that are in the box for certain: from *x0 up to *x1. */
static void sure(Box b, int r, int y, int *x0, int *x1) {
	int in = y < b.y + r ? b.y + r - y : y >= b.y + b.h - r ? y + 1 - (b.y + b.h - r) : 0;
	int cut = in ? r - (int)sqrtf((float)(r * r - in * in)) + 1 : 0;
	*x0 = b.x + cut;
	*x1 = imax(b.x + b.w - cut, *x0);
}

static void cover_row(uint32_t *row, int from, int upto, uint32_t s, int a) {
	from = imax(from, window.x), upto = imin(upto, window.x + window.w);
	if (a >= 256)
		for (int x = from; x < upto; x++)
			row[x] = s;
	else if (a > 0)
		for (int x = from; x < upto; x++)
			row[x] = over(row[x], s, (uint32_t)a);
}

void round_box(Box b, int r, uint32_t top, uint32_t bottom, int a) {
	Box c = clip(b);
	r = imin(r, imin(b.w, b.h) / 2);
	for (int y = c.y; y < c.y + c.h; y++) {
		uint32_t s = swap(top == bottom ? top : mix(top, bottom, (y - b.y) * 256 / b.h)), *row = to.px + y * to.w;
		int x0, x1;
		sure(b, r, y, &x0, &x1);
		for (int x = c.x; x < imin(x0, c.x + c.w); x++)
			row[x] = over(row[x], s, (uint32_t)(cover(outside(b, r, x, y)) * a >> 8));
		cover_row(row, x0, x1, s, a);
		for (int x = imax(x1, c.x); x < c.x + c.w; x++)
			row[x] = over(row[x], s, (uint32_t)(cover(outside(b, r, x, y)) * a >> 8));
	}
}

void ring(Box b, int r, int thick, uint32_t rgb, int a) {
	Box c = clip(b);
	uint32_t s = swap(rgb);
	r = imin(r, imin(b.w, b.h) / 2);
	for (int y = c.y; y < c.y + c.h; y++)
		for (int x = c.x; x < c.x + c.w; x++) {
			if (inner(b, r, thick + 1, x, y)) {
				x = imax(x, y >= b.y + thick + 1 && y < b.y + b.h - thick - 1 ? (y >= b.y + r && y < b.y + b.h - r ? b.x + b.w - thick - 2 : b.x + b.w - r - 1) : x);
				continue;
			}
			float d = outside(b, r, x, y);
			int k = imin(cover(d), 256 - cover(d + (float)thick)) * a >> 8;
			if (k > 0)
				to.px[y * to.w + x] = over(to.px[y * to.w + x], s, (uint32_t)k);
		}
}

static int shade_at(float d, int spread, int a) {
	d /= (float)spread;
	if (d >= 1)
		return 0;
	d = d < -1 ? 1 : (1 - d) / 2;
	return (int)(d * d * (float)a);
}

void shadow(Box b, int r, int spread, int down, uint32_t rgb, int a) {
	Box under = b, at;
	uint32_t s = swap(rgb);
	under.y += down;
	r = imin(r, imin(b.w, b.h) / 2);
	at = clip((Box){under.x - spread, under.y - spread, under.w + 2 * spread, under.h + 2 * spread});
	for (int y = at.y; y < at.y + at.h; y++) {
		uint32_t *row = to.px + y * to.w;
		int x0 = b.x + b.w / 2, x1 = x0, left = b.x + r, right = b.x + b.w - r;
		if (y >= b.y && y < b.y + b.h) /* what the box itself hides is left out */
			sure(b, r, y, &x0, &x1);
		for (int x = at.x; x < at.x + at.w; x++) {
			if (x == x0 && x1 > x0)
				x = imin(x1, at.x + at.w);
			if (x == left && right > left && !(x1 > x0)) { /* between the corners a row is all the same */
				cover_row(row, left, right, s, shade_at(outside(under, r, x, y), spread, a));
				x = right;
			}
			if (x >= at.x + at.w)
				break;
			row[x] = over(row[x], s, (uint32_t)shade_at(outside(under, r, x, y), spread, a));
		}
	}
}

/* The colour between four dots; fx, fy: 65536 to a dot. */
static uint32_t sample(const uint32_t *src, int sw, int sh, int fx, int fy, int *alpha) {
	int x0 = fx >> 16, y0 = fy >> 16;
	const uint32_t *row = src + y0 * sw, *next = src + imin(y0 + 1, sh - 1) * sw;
	uint32_t u = (uint32_t)fx >> 8 & 255, v = (uint32_t)fy >> 8 & 255;
	uint32_t q[4] = {row[x0], row[imin(x0 + 1, sw - 1)], next[x0], next[imin(x0 + 1, sw - 1)]};
	if (alpha && (q[0] & q[1] & q[2] & q[3]) >> 24 == 255) { /* solid, as most are: dividing is slow here */
		*alpha = 256;
		alpha = NULL;
	}
	if (!alpha)
		return over(over(q[0], q[1], u), over(q[2], q[3], u), v);
	uint32_t k[4] = {(256 - u) * (256 - v), u * (256 - v), (256 - u) * v, u * v}, sum = 0, rgb[3] = {0};
	for (int i = 0; i < 4; i++) { /* clear dots have no say in the colour */
		uint32_t m = (k[i] >> 8) * (q[i] >> 24);
		sum += m;
		for (int j = 0; j < 3; j++)
			rgb[j] += (q[i] >> (8 * j) & 0xFF) * m;
	}
	*alpha = imin((int)(sum / 254), 256);
	return sum ? rgb[0] / sum | rgb[1] / sum << 8 | rgb[2] / sum << 16 : 0;
}

/* ---- glass ---- */

#define RIM 16
#define STEP 4 /* the blurred copy has a quarter of the dots each way */
#define SOFT_W (MOST_W / STEP + 24)
#define SOFT_H (MOST_H / STEP + 24)
typedef struct { uint16_t c[3]; } Soft;

static void smear(Soft *p, int n, int stride, int r) {
	static Soft line[SOFT_W];
	unsigned sum[3] = {0}, part = 65536u / (unsigned)(2 * r + 1);
	for (int i = 0; i < n; i++)
		line[i] = p[i * stride];
	for (int i = -r; i <= r; i++)
		for (int c = 0; c < 3; c++)
			sum[c] += line[imin(imax(i, 0), n - 1)].c[c];
	for (int i = 0; i < n; i++)
		for (int c = 0; c < 3; c++) {
			p[i * stride].c[c] = (uint16_t)(sum[c] * part >> 16);
			sum[c] = sum[c] + line[imin(i + r + 1, n - 1)].c[c] - line[imax(i - r, 0)].c[c];
		}
}

void glass(Box b, int r, int milk) {
	static Soft soft[SOFT_W * SOFT_H];
	const int margin = 20;
	Box all = {b.x - margin, b.y - margin, b.w + 2 * margin, b.h + 2 * margin}, c = clip(b);
	int w = imin(all.w / STEP + 1, SOFT_W), h = imin(all.h / STEP + 1, SOFT_H), wide = milk > 128 ? 5 : 3;
	r = imin(r, imin(b.w, b.h) / 2);
	for (int j = 0; j < h; j++)
		for (int i = 0; i < w; i++) {
			unsigned s[3] = {0};
			for (int k = 0; k < 4; k++) {
				int x = imin(imax(all.x + i * STEP + (k & 1) * 2, 0), to.w - 1), y = imin(imax(all.y + j * STEP + (k >> 1) * 2, 0), to.h - 1);
				uint32_t p = to.px[y * to.w + x];
				s[0] += p & 0xFF, s[1] += p >> 8 & 0xFF, s[2] += p >> 16 & 0xFF;
			}
			for (int k = 0; k < 3; k++)
				soft[j * w + i].c[k] = (uint16_t)(s[k] * 16); /* 64 times */
		}
	for (int pass = 0; pass < 2; pass++) {
		for (int j = 0; j < h; j++)
			smear(soft + j * w, w, 1, wide);
		for (int i = 0; i < w; i++)
			smear(soft + i, h, w, wide);
	}
	static uint32_t thin[SOFT_W * SOFT_H], line[SOFT_W];
	for (int i = 0; i < w * h; i++)
		thin[i] = 0xFF000000u | soft[i].c[0] / 64u | soft[i].c[1] / 64u << 8 | soft[i].c[2] / 64u << 16;
	/* The rim bends the light; the flat middle is plainer, and most of it. */
	const Box flat = {b.x + RIM, b.y + RIM, b.w - 2 * RIM, b.h - 2 * RIM};
	const float cx = (float)b.x + (float)b.w / 2, cy = (float)b.y + (float)b.h / 2;
	for (int y = c.y; y < c.y + c.h; y++) {
		int white = milk + (b.h - (y - b.y)) * 16 / b.h, x0 = b.x + b.w, x1 = x0;
		uint32_t *row = to.px + y * to.w;
		if (y >= flat.y && y < flat.y + flat.h && flat.w > 0)
			sure(flat, imax(r - RIM, 0), y, &x0, &x1);
		for (int x = c.x; x < c.x + c.w; x++) {
			if (x == x0 && x1 > x0) {
				int fy = (y - all.y) * (256 / STEP), v = fy & 255;
				const uint32_t *a = thin + (fy >> 8) * w;
				for (int i = (x0 - all.x) / STEP; i <= (x1 - all.x) / STEP + 1 && i < w; i++)
					line[i] = over(over(a[i], a[i + w], (uint32_t)v), 0xFFFFFF, (uint32_t)white);
				for (; x < imin(x1, c.x + c.w); x++) {
					int fx = (x - all.x) * (256 / STEP);
					row[x] = over(line[fx >> 8], line[(fx >> 8) + 1], (uint32_t)fx & 255);
				}
				x--;
				continue;
			}
			float d = outside(b, r, x, y);
			int a = cover(d), lit = white;
			if (!a)
				continue;
			/* thick glass: its rim shows what lies further in */
			float in = d > -RIM ? (1 + d / RIM) * (1 + d / RIM) : 0;
			float ix = cx - (float)x, iy = cy - (float)y, nx = (float)b.w / 2 - (float)r, ny = (float)b.h / 2 - (float)r;
			ix = ix > nx ? ix - nx : ix < -nx ? ix + nx : 0;
			iy = iy > ny ? iy - ny : iy < -ny ? iy + ny : 0;
			float len = sqrtf(ix * ix + iy * iy) + 0.01f;
			/* light falls on it from the top left, and a little comes out at the other side */
			float sun = (ix + iy) / len * 0.7f;
			lit += d > -2.5f ? (int)((d + 2.5f) * 0.55f * (sun > 0 ? 70 + 130 * sun : 50 - 90 * sun)) : (int)(in * 26);
			int fx = (int)(((float)(x - all.x) + ix / len * in * 18) * (65536.0f / STEP));
			int fy = (int)(((float)(y - all.y) + iy / len * in * 18) * (65536.0f / STEP));
			uint32_t p = sample(thin, w, h, imin(imax(fx, 0), (w - 1) << 16), imin(imax(fy, 0), (h - 1) << 16), NULL);
			row[x] = over(row[x], over(p, 0xFFFFFF, (uint32_t)imin(lit, 256)), (uint32_t)a);
		}
	}
}

/* ---- signs ---- */

/* x, y pairs; -1 lifts the pen */
static const signed char CROSS[] = {5, 5, 19, 19, -1, 19, 5, 5, 19, -2};
static const signed char CIRCLE[] = {12, 4, 15, 5, 18, 7, 19, 9, 20, 12, 19, 15, 18, 17, 15, 19, 12, 20, 9, 19, 6, 17, 5, 15, 4, 12, 5, 9, 6, 7, 9, 5, 12, 4, -2};
static const signed char SQUARE[] = {5, 5, 19, 5, 19, 19, 5, 19, 5, 5, -2};
static const signed char DOTS[] = {4, 12, 4, 12, -1, 12, 12, 12, 12, -1, 20, 12, 20, 12, -2};
static const signed char HELP[] = {9, 9, 10, 7, 12, 6, 14, 7, 15, 9, 14, 11, 12, 12, 12, 14, -1, 12, 18, 12, 18, -2};
static const signed char UNDO[] = {4, 4, 4, 9, 9, 9, -1, 4, 9, 6, 6, 9, 4, 13, 4, 17, 6, 20, 10, 20, 14, 18, 18, 14, 20, 10, 20, 6, 18, 4, 15, -2};
static const signed char BIN[] = {4, 7, 20, 7, -1, 9, 7, 9, 4, 15, 4, 15, 7, -1, 6, 7, 7, 20, 17, 20, 18, 7, -2};
static const signed char CHECK[] = {4, 13, 9, 18, 20, 6, -2};
static const signed char WIFI[] = {2, 10, 5, 7, 9, 5, 12, 5, 15, 5, 19, 7, 22, 10, -1, 6, 14, 9, 12, 12, 11, 15, 12, 18, 14, -1, 12, 18, 12, 18, -2};
static const signed char BOOK[] = {12, 7, 9, 5, 4, 5, 4, 18, 9, 18, 12, 20, 15, 18, 20, 18, 20, 5, 15, 5, 12, 7, 12, 20, -2};
static const signed char MARK[] = {12, 5, 12, 13, -1, 12, 18, 12, 18, -2};
static const signed char TRIANGLE[] = {12, 5, 20, 19, 4, 19, 12, 5, -2};
static const signed char HEART[] = {12, 19, 5, 12, 4, 9, 6, 6, 9, 6, 12, 9, 15, 6, 18, 6, 20, 9, 19, 12, 12, 19, -2};
static const signed char *const ICONS[] = {CROSS, CIRCLE, SQUARE, DOTS, HELP, UNDO, BIN, CHECK, WIFI, BOOK, MARK, TRIANGLE, HEART};

static float from_line(float px, float py, float ax, float ay, float bx, float by) {
	float vx = bx - ax, vy = by - ay, n = vx * vx + vy * vy, t = n > 0 ? ((px - ax) * vx + (py - ay) * vy) / n : 0;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	float dx = px - ax - t * vx, dy = py - ay - t * vy;
	return dx * dx + dy * dy;
}

void icon(Icon i, int x, int y, int side, float thick, uint32_t rgb) {
	float scale = (float)side / 24;
	uint32_t s = swap(rgb);
	Box c = clip((Box){x - 1, y - 1, side + 2, side + 2});
	for (int py = c.y; py < c.y + c.h; py++)
		for (int px = c.x; px < c.x + c.w; px++) {
			float best = 1e9f, u = ((float)(px - x) + 0.5f) / scale, v = ((float)(py - y) + 0.5f) / scale;
			if (i == I_CIRCLE) { /* the one that must be quite round */
				float d = fabsf(sqrtf((u - 12) * (u - 12) + (v - 12) * (v - 12)) - 8);
				best = d * d;
			} else {
				for (const signed char *p = ICONS[i]; *p != -2;) {
					if (*p == -1) {
						p++;
						continue;
					}
					if (p[2] < 0) {
						p += 2;
						continue;
					}
					float d = from_line(u, v, p[0], p[1], p[2], p[3]);
					best = d < best ? d : best;
					p += 2;
				}
			}
			int a = cover(sqrtf(best) * scale - thick / 2);
			if (a)
				to.px[py * to.w + px] = over(to.px[py * to.w + px], s, (uint32_t)a);
		}
}

/* ---- pictures ---- */

void image(const uint32_t *src, int sw, int sh, Box b, int r, Way way) {
	Box c = clip(b);
	r = imin(r, imin(b.w, b.h) / 2);
	int step_x = sw * 65536 / b.w, step_y = sh * 65536 / b.h, same = sw == b.w && sh == b.h;
	for (int y = c.y; y < c.y + c.h; y++) {
		int fy = imax((y - b.y) * step_y + step_y / 2 - 32768, 0), x0, x1;
		uint32_t *row = to.px + y * to.w;
		sure(b, r, y, &x0, &x1);
		for (int x = c.x; x < c.x + c.w; x++) {
			int a = 256, clear = 256;
			if (x >= x0 && x < x1 && way != CLEARLY) { /* the bulk of it */
				int end = imin(x1, c.x + c.w), fx = imax((x - b.x) * step_x + step_x / 2 - 32768, 0);
				const uint32_t *from = src + (fy >> 16) * sw;
				if (same)
					memcpy(row + x, from + (x - b.x), (size_t)(end - x) * 4);
				else if (way == ROUGHLY)
					for (int i = x; i < end; i++, fx += step_x)
						row[i] = from[fx >> 16];
				else
					for (int i = x; i < end; i++, fx += step_x)
						row[i] = sample(src, sw, sh, fx, fy, NULL);
				x = end - 1;
				continue;
			}
			if (x < x0 || x >= x1)
				a = cover(outside(b, r, x, y));
			if (!a)
				continue;
			if (same && way == CLEARLY) {
				uint32_t p = src[(y - b.y) * sw + x - b.x], solid = p >> 24;
				row[x] = over(row[x], p, (uint32_t)a * (solid + (solid >> 7)) >> 8);
				continue;
			}
			uint32_t p = sample(src, sw, sh, imax((x - b.x) * step_x + step_x / 2 - 32768, 0), fy, way == CLEARLY ? &clear : NULL);
			row[x] = over(row[x], p, (uint32_t)(a * clear >> 8));
		}
	}
}

void shrink(uint32_t *out, int w, int h, const uint32_t *src, int sw, int sh) {
	short from[MOST_W + 1];
	for (int x = 0; x <= w; x++)
		from[x] = (short)(x * sw / w);
	for (int y = 0; y < h; y++) {
		/* One dot more each way, so that thin lines come out equally thick. */
		int y0 = y * sh / h, y1 = imin((y + 1) * sh / h + 1, sh);
		for (int x = 0; x < w; x++) {
			int x0 = from[x], x1 = imin(from[x + 1] + 1, sw), n = (x1 - x0) * (y1 - y0);
			uint32_t rb = 0, g = 0, part = n == 9 ? 7282 : n == 6 ? 10923 : n == 4 ? 16384 : 65536u / (uint32_t)n;
			for (int k = y0; k < y1; k++)
				for (int i = x0; i < x1; i++) {
					rb += src[k * sw + i] & 0xFF00FF;
					g += src[k * sw + i] >> 8 & 0xFF;
				}
			out[y * w + x] = 0xFF000000u | (rb & 0xFFFF) * part >> 16 | (g * part >> 16) << 8 | ((rb >> 16) * part >> 16) << 16;
		}
	}
}

/* ---- letters ---- */

static const Glyph *glyph_of(int font, char c) { return &FONTS[font].glyph[(c < 32 || c > 126 ? '?' : c) - 32]; }

int text(int font, int x, int y, uint32_t rgb, const char *s) {
	uint32_t ink = swap(rgb);
	int pen = x * 64;
	for (; *s && *s != '\n'; s++) {
		const Glyph *g = glyph_of(font, *s);
		const unsigned char *px = FONTS[font].px + g->at;
		int left = ((pen + 32) >> 6) + g->left;
		for (int j = 0; j < g->h; j++)
			for (int i = 0; i < g->w; i++) {
				int at = j * g->w + i, a = px[at / 2] >> (at % 2 * 4) & 15, dx = left + i, dy = y + g->top + j;
				if (a && dx >= window.x && dy >= window.y && dx < window.x + window.w && dy < window.y + window.h)
					to.px[dy * to.w + dx] = over(to.px[dy * to.w + dx], ink, (uint32_t)a * 17 + 1);
			}
		pen += g->advance;
	}
	return (pen + 32) >> 6;
}

int text_width(int font, const char *s, int n) {
	int w = 0;
	for (; n-- && *s && *s != '\n'; s++)
		w += glyph_of(font, *s)->advance;
	return (w + 63) >> 6;
}

int paragraph(int font, int x, int y, int w, uint32_t rgb, const char *s, int show) {
	int lines = 0;
	while (*s) {
		char line[160];
		int end = 0, i = 0;
		for (;; i++) {
			if (s[i] && s[i] != ' ' && s[i] != '\n')
				continue;
			if (i >= (int)sizeof(line) || text_width(font, s, i) > w)
				break;
			end = i;
			if (!s[i] || s[i] == '\n')
				break;
		}
		if (!end && s[0] != '\n') /* one endless word */
			end = imin(i, (int)sizeof(line) - 1);
		memcpy(line, s, (size_t)end);
		line[end] = 0;
		if (show)
			text(font, x, y + lines * FONTS[font].line, rgb, line);
		lines++;
		s += end;
		if (*s == ' ' || *s == '\n')
			s++;
	}
	return lines;
}
