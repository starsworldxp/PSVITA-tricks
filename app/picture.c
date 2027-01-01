#include "picture.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 4096
#include "../third_party/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include "../third_party/stb_image_write.h"
#pragma GCC diagnostic pop

#include "../shared.h"

static float ramp(float x, float lo, float hi) {
	x = (x - lo) / (hi - lo);
	return x < 0 ? 0 : x > 1 ? 1 : x;
}

static int top_of(const unsigned char *c) {
	int v = c[0] > c[1] ? c[0] : c[1];
	return v > c[2] ? v : c[2];
}

/* How green a colour is, 0 to 1. Cream, white, grey and red are not. */
static float green(const unsigned char *c) {
	int hi = top_of(c), lo = c[0] < c[1] ? c[0] : c[1];
	lo = lo < c[2] ? lo : c[2];
	if (hi == lo)
		return 0;
	float r = c[0], g = c[1], b = c[2], d = (float)(hi - lo), hue;
	if (hi == c[1])
		hue = 120 + 60 * (b - r) / d;
	else if (hi == c[0])
		hue = 60 * (g - b) / d;
	else
		hue = 240 + 60 * (r - g) / d;
	return ramp(d / (float)hi, 0.12f, 0.35f) * ramp(hue, 42, 56) * (1 - ramp(hue, 165, 180));
}

static void recolour(unsigned char *c, uint32_t rgb, float full) {
	float w = green(c), light = (float)top_of(c) / full;
	if (w <= 0)
		return;
	for (int i = 0; i < 3; i++) {
		float to = (float)(rgb >> (16 - 8 * i) & 0xFF), v = to * light;
		if (light > 1) /* brighter than the colour itself: towards white */
			v = to + (255 - to) * ramp(light, 1, 2);
		c[i] = (unsigned char)((float)c[i] + (v - (float)c[i]) * w + 0.5f);
	}
}

static uint32_t be32(const unsigned char *p) {
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

unsigned char *picture_recolour(const unsigned char *png, int len, uint32_t rgb, int *out_len) {
	int w, h, n;
	unsigned char *px = stbi_load_from_memory(png, len, &w, &h, &n, 4), *out = NULL;
	if (!px)
		return NULL;
	/* The brightness nine in ten green spots stay under gets the colour itself. */
	int count[256] = {0}, total = 0, seen = 0, full = 0;
	for (int i = 0; i < w * h; i++)
		if (px[i * 4 + 3] > 127 && green(px + i * 4) > 0.5f) {
			count[top_of(px + i * 4)]++;
			total++;
		}
	while (full < 255 && (seen += count[full]) < total - total / 10)
		full++;
	if (full < 64)
		full = 64;
	if (len > 33 && png[25] == 3) {
		/* A picture with a list of colours: only the list changes. */
		out = malloc((size_t)len);
		if (out)
			memcpy(out, png, (size_t)len);
		for (int at = 8; out && at + 12 <= len;) {
			uint32_t size = be32(png + at);
			if (size > (uint32_t)(len - at - 12))
				break;
			if (!memcmp(png + at + 4, "PLTE", 4)) {
				for (uint32_t i = 0; i + 3 <= size; i += 3)
					recolour(out + at + 8 + i, rgb, (float)full);
				uint32_t crc = stbiw__crc32(out + at + 4, (int)size + 4);
				for (int i = 0; i < 4; i++)
					out[at + 8 + size + (uint32_t)i] = (unsigned char)(crc >> (24 - 8 * i));
				break;
			}
			at += (int)size + 12;
		}
		*out_len = len;
	} else {
		for (int i = 0; i < w * h; i++)
			recolour(px + i * 4, rgb, (float)full);
		int clear = n == 2 || n == 4;
		if (!clear)
			for (int i = 0; i < w * h; i++)
				memmove(px + i * 3, px + i * 4, 3);
		out = stbi_write_png_to_mem(px, w * (clear ? 4 : 3), w, h, clear ? 4 : 3, out_len);
	}
	stbi_image_free(px);
	return out;
}

int picture_size(const unsigned char *png, int len, int *w, int *h) {
	int n;
	return stbi_info_from_memory(png, len, w, h, &n);
}

unsigned char *picture_plain(uint32_t rgb, int w, int h, int *out_len) {
	unsigned char *px = malloc((size_t)(w * h * 4)), *out = NULL;
	for (int y = 0; px && y < h; y++)
		for (int x = 0; x < w; x++) {
			float dx = ((float)x * 2 / (float)w - 0.8f), dy = ((float)y * 2 / (float)h - 0.8f);
			float light = 1 - 0.55f * ramp(sqrtf(dx * dx + dy * dy), 0.1f, 1.7f);
			for (int i = 0; i < 3; i++)
				px[(y * w + x) * 4 + i] = (unsigned char)((float)(rgb >> (16 - 8 * i) & 0xFF) * light);
			px[(y * w + x) * 4 + 3] = 255;
		}
	if (px)
		out = picture_png(px, w, h, out_len);
	free(px);
	return out;
}

/* Colours are first sorted into bins of nearly the same colour, then the bins into 256 groups. */
#define BINS (1 << 19)
typedef struct { uint32_t n, sum[4]; unsigned char at[4]; int group; } Bin;
typedef struct { int from, to; } Group;
static int sort_by;

static int bin_order(const void *a, const void *b) {
	const Bin *x = *(Bin *const *)a, *y = *(Bin *const *)b;
	int d = x->at[sort_by] - y->at[sort_by];
	return d ? d : x < y ? -1 : x > y;
}

/* How far apart the bins from..to are in the channel where that is most. */
static int spread(Bin **b, Group g, int *channel) {
	int most = -1;
	for (int c = 0; c < 4; c++) {
		int lo = 255, hi = 0;
		for (int i = g.from; i < g.to; i++) {
			lo = b[i]->at[c] < lo ? b[i]->at[c] : lo;
			hi = b[i]->at[c] > hi ? b[i]->at[c] : hi;
		}
		if (hi - lo > most) {
			most = hi - lo;
			*channel = c;
		}
	}
	return most;
}

static int bin_of(const unsigned char *c) {
	return c[3] < 4 ? 0 : (c[0] >> 3) << 14 | (c[1] >> 3) << 9 | (c[2] >> 3) << 4 | c[3] >> 4;
}

static unsigned char *put_chunk(unsigned char *o, const char *kind, const unsigned char *data, int size) {
	for (int i = 0; i < 4; i++)
		o[i] = (unsigned char)((unsigned)size >> (24 - 8 * i));
	memcpy(o + 4, kind, 4);
	if (size)
		memcpy(o + 8, data, (size_t)size);
	uint32_t crc = stbiw__crc32(o + 4, size + 4);
	for (int i = 0; i < 4; i++)
		o[8 + size + i] = (unsigned char)(crc >> (24 - 8 * i));
	return o + size + 12;
}

unsigned char *picture_png(const unsigned char *px, int w, int h, int *out_len) {
	Bin *bins = calloc(BINS, sizeof(Bin));
	Bin **used = malloc(BINS * sizeof(Bin *));
	unsigned char *lines = malloc((size_t)((w + 1) * h)), *packed = NULL, *out = NULL;
	Group g[256];
	int n = 0, groups = 1, packed_len = 0;
	if (!bins || !used || !lines)
		goto end;
	for (int i = 0; i < w * h; i++) {
		const unsigned char *c = px + i * 4;
		Bin *b = &bins[bin_of(c)];
		if (!b->n++)
			used[n++] = b;
		for (int j = 0; j < 4; j++)
			b->sum[j] += c[3] < 4 ? 0 : c[j];
	}
	for (int i = 0; i < n; i++)
		for (int j = 0; j < 4; j++)
			used[i]->at[j] = (unsigned char)(used[i]->sum[j] / used[i]->n);
	g[0].from = 0;
	g[0].to = n;
	while (groups < 256) { /* the widest group in two, until there are enough */
		int widest = -1, most = 0, by = 0, c = 0;
		for (int i = 0; i < groups; i++) {
			int s = g[i].to - g[i].from > 1 ? spread(used, g[i], &c) : 0;
			if (s > most) {
				most = s;
				widest = i;
				by = c;
			}
		}
		if (widest < 0)
			break;
		Group *a = &g[widest];
		sort_by = by;
		qsort(used + a->from, (size_t)(a->to - a->from), sizeof(Bin *), bin_order);
		int middle = a->from + (a->to - a->from) / 2;
		g[groups].from = middle;
		g[groups++].to = a->to;
		a->to = middle;
	}
	unsigned char list[256 * 3] = {0}, clear[256] = {0};
	for (int i = 0; i < groups; i++) {
		uint64_t sum[4] = {0}, count = 0;
		for (int k = g[i].from; k < g[i].to; k++) {
			used[k]->group = i;
			count += used[k]->n;
			for (int j = 0; j < 4; j++)
				sum[j] += used[k]->sum[j];
		}
		for (int j = 0; j < 3 && count; j++)
			list[i * 3 + j] = (unsigned char)(sum[j] / count);
		clear[i] = (unsigned char)(count ? sum[3] / count : 0);
	}
	for (int y = 0; y < h; y++) {
		lines[y * (w + 1)] = 0;
		for (int x = 0; x < w; x++)
			lines[y * (w + 1) + 1 + x] = (unsigned char)bins[bin_of(px + (y * w + x) * 4)].group;
	}
	packed = stbi_zlib_compress(lines, (w + 1) * h, &packed_len, 8);
	out = packed ? malloc((size_t)packed_len + 8 + 25 + 12 * 4 + sizeof(list) + sizeof(clear)) : NULL;
	if (out) {
		unsigned char head[13] = {0, 0, (unsigned char)(w >> 8), (unsigned char)w, 0, 0, (unsigned char)(h >> 8), (unsigned char)h, 8, 3, 0, 0, 0};
		unsigned char *o = out + 8;
		memcpy(out, "\x89PNG\r\n\x1a\n", 8);
		o = put_chunk(o, "IHDR", head, 13);
		o = put_chunk(o, "PLTE", list, sizeof(list));
		o = put_chunk(o, "tRNS", clear, sizeof(clear));
		o = put_chunk(o, "IDAT", packed, packed_len);
		o = put_chunk(o, "IEND", NULL, 0);
		*out_len = (int)(o - out);
	}
end:
	free(packed);
	free(lines);
	free(used);
	free(bins);
	return out;
}

static int near(const unsigned char *a, const unsigned char *b, int by) {
	return abs(a[0] - b[0]) <= by && abs(a[1] - b[1]) <= by && abs(a[2] - b[2]) <= by;
}

/* Clears the plain colour the corners share, inwards from the edges until something else. */
static void clear_background(unsigned char *px, int w, int h) {
	unsigned char back[4], *corner[4] = {px, px + (w - 1) * 4, px + (h - 1) * w * 4, px + (h * w - 1) * 4};
	memcpy(back, px, 4);
	for (int i = 0; i < 4; i++)
		if (corner[i][3] < 250 || !near(corner[i], back, 14))
			return;
	int n = w * h, head = 0, tail = 0, *line = malloc(sizeof(int) * (size_t)n);
	if (!line)
		return;
#define VISIT(at) do { int a_ = (at); if (px[a_ * 4 + 3] && near(px + a_ * 4, back, 26)) { px[a_ * 4 + 3] = 0; line[tail++] = a_; } } while (0)
	for (int x = 0; x < w; x++) {
		VISIT(x);
		VISIT((h - 1) * w + x);
	}
	for (int y = 0; y < h; y++) {
		VISIT(y * w);
		VISIT(y * w + w - 1);
	}
	while (head < tail) {
		int at = line[head++], x = at % w;
		if (x)
			VISIT(at - 1);
		if (x < w - 1)
			VISIT(at + 1);
		if (at >= w)
			VISIT(at - w);
		if (at < n - w)
			VISIT(at + w);
	}
	if (tail == n) /* nothing but background: leave it as it was */
		for (int i = 0; i < n; i++)
			px[i * 4 + 3] = 255;
	free(line);
}

/* No picture is shown larger than 200, so 1024 is plenty, and the rest of the work goes quicker. */
static unsigned char *smaller(unsigned char *px, int *w, int *h) {
	int by = ((*w > *h ? *w : *h) + 1023) / 1024, nw = *w / by, nh = *h / by;
	if (by < 2 || !nw || !nh)
		return px;
	for (int y = 0; y < nh; y++)
		for (int x = 0; x < nw; x++) {
			int sum[4] = {0};
			for (int j = 0; j < by * by; j++) {
				const unsigned char *c = px + ((y * by + j / by) * *w + x * by + j % by) * 4;
				for (int i = 0; i < 3; i++)
					sum[i] += c[i] * c[3];
				sum[3] += c[3];
			}
			unsigned char *c = px + (y * nw + x) * 4; /* never ahead of what is still to be read */
			for (int i = 0; i < 3; i++)
				c[i] = (unsigned char)(sum[3] ? sum[i] / sum[3] : 0);
			c[3] = (unsigned char)(sum[3] / (by * by));
		}
	*w = nw;
	*h = nh;
	unsigned char *less = realloc(px, (size_t)(nw * nh * 4));
	return less ? less : px;
}

unsigned char *picture_read(const unsigned char *file, int len, int *w, int *h) {
	int n;
	return stbi_load_from_memory(file, len, w, h, &n, 4);
}

unsigned char *picture_open(const unsigned char *file, int len, int *w, int *h) {
	int n;
	if (!stbi_info_from_memory(file, len, w, h, &n) || *w < 1 || *h < 1 || *w > 4096 || *h > 4096)
		return NULL;
	unsigned char *px = stbi_load_from_memory(file, len, w, h, &n, 4);
	if (!px)
		return NULL;
	px = smaller(px, w, h);
	clear_background(px, *w, *h);
	int l = *w, t = *h, r = -1, b = -1;
	for (int y = 0; y < *h; y++)
		for (int x = 0; x < *w; x++)
			if (px[(y * *w + x) * 4 + 3] > 8) {
				l = x < l ? x : l;
				r = x > r ? x : r;
				t = y < t ? y : t;
				b = y > b ? y : b;
			}
	if (r < 0) {
		stbi_image_free(px);
		return NULL;
	}
	int cw = r - l + 1, ch = b - t + 1;
	for (int y = 0; y < ch; y++)
		memmove(px + y * cw * 4, px + ((y + t) * *w + l) * 4, (size_t)cw * 4);
	*w = cw;
	*h = ch;
	return px;
}

void picture_fit(unsigned char *dst, int dw, int x0, int y0, int w, int h, const unsigned char *src, int sw, int sh) {
	float s = (float)sw / (float)w > (float)sh / (float)h ? (float)sw / (float)w : (float)sh / (float)h;
	float left = ((float)w - (float)sw / s) / 2, up = ((float)h - (float)sh / s) / 2;
	int k = s <= 4 ? 4 : s >= 16 ? 16 : (int)ceilf(s); /* looks inside each dot, each way */
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			int sum[4] = {0};
			for (int i = 0; i < k * k; i++) {
				float fx = ((float)x + ((float)(i % k) + 0.5f) / (float)k - left) * s;
				float fy = ((float)y + ((float)(i / k) + 0.5f) / (float)k - up) * s;
				if (fx < 0 || fy < 0 || fx >= (float)sw || fy >= (float)sh)
					continue;
				/* colours weighed by how solid they are */
				const unsigned char *c = src + ((int)fy * sw + (int)fx) * 4;
				for (int j = 0; j < 3; j++)
					sum[j] += c[j] * c[3];
				sum[3] += c[3];
			}
			unsigned char *c = dst + ((y0 + y) * dw + x0 + x) * 4;
			for (int j = 0; j < 3; j++)
				c[j] = (unsigned char)(sum[3] ? sum[j] / sum[3] : 0);
			c[3] = (unsigned char)(sum[3] / (k * k));
		}
}

/* ---- drawings ---- */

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
