/* The pictures: green goes, everything else stays, and odd files do no harm. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../app/picture.h"
#include "../shared.h"

#define GUIDE_W 120
#define GUIDE_H 110
static int bad;
#define CHECK(c) do { if (!(c)) { bad++; printf("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

static unsigned char *load(const char *path, int *len) {
	FILE *f = fopen(path, "rb");
	if (!f) {
		printf("no %s\n", path);
		exit(1);
	}
	unsigned char *b = malloc(4 << 20);
	*len = (int)fread(b, 1, 4 << 20, f);
	fclose(f);
	return b;
}

static void keep(const char *dir, const char *name, const void *b, int len) {
	char path[256];
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	FILE *f = fopen(path, "wb");
	fwrite(b, 1, (size_t)len, f);
	fclose(f);
}

int main(int argc, char **argv) {
	const char *dir = argc > 1 ? argv[1] : ".";
	/* made by tests/make_samples.py */
	static const char *const NAMES[] = {"page8.png", "page24.png", "page32.png"};
	char path[256], out_name[64];
	for (int i = 0; i < 3; i++) {
		int len, out_len, w, h, w2, h2;
		snprintf(path, sizeof(path), "%s/%s", dir, NAMES[i]);
		unsigned char *in = load(path, &len);
		unsigned char *out = picture_recolour(in, len, 0xE647B6, &out_len);
		CHECK(out && picture_size(in, len, &w, &h) && picture_size(out, out_len, &w2, &h2) && w == w2 && h == h2);
		CHECK(out && out[25] == in[25]); /* the same kind of picture, so no more memory for the home screen */
		snprintf(out_name, sizeof(out_name), "pink_%s", NAMES[i]);
		if (out)
			keep(dir, out_name, out, out_len);
		/* cut short or damaged: no crash */
		for (int cut = 0; cut < len; cut += len / 40 + 1) {
			unsigned char *part = malloc((size_t)cut + 1);
			memcpy(part, in, (size_t)cut);
			free(picture_recolour(part, cut, 0x123456, &out_len));
			free(picture_open(part, cut, &w, &h));
			free(part);
		}
		srand(5);
		for (int k = 0; k < 60; k++) {
			unsigned char *hurt = malloc((size_t)len);
			memcpy(hurt, in, (size_t)len);
			for (int j = 0; j < 6; j++)
				hurt[8 + rand() % (len - 8)] = (unsigned char)rand();
			free(picture_recolour(hurt, len, 0x123456, &out_len));
			free(hurt);
		}
		free(out);
		free(in);
	}
	int len, w, h, out_len;
	unsigned char *in = load("app/art/kitty.png", &len), *cat = picture_open(in, len, &w, &h);
	CHECK(cat && w > 100 && w <= 160);
	free(in);
	snprintf(path, sizeof(path), "%s/sticker.jpg", dir);
	in = load(path, &len);
	unsigned char *own = picture_open(in, len, &w, &h); /* a white-backed JPEG */
	CHECK(own && w > 180 && w < 230 && own[3] == 0);       /* cut out and trimmed */
	CHECK(own && own[(h / 2 * w + w / 2) * 4 + 3] == 255); /* its white middle stays */
	unsigned char *to = calloc(GUIDE_W * GUIDE_H, 4);
	if (own)
		picture_fit(to, GUIDE_W, 34, 26, 76, 76, own, w, h);
	CHECK(to[(64 * GUIDE_W + 72) * 4 + 3] == 255 && to[3] == 0 && to[(64 * GUIDE_W + 20) * 4 + 3] == 0);
	unsigned char *png = picture_png(to, GUIDE_W, GUIDE_H, &out_len);
	CHECK(png && png[24] == 8 && png[25] == 3); /* a list of colours, as the home screen wants */
	keep(dir, "guide_own.png", png, out_len);
	keep(dir, "guide_own.raw", to, GUIDE_W * GUIDE_H * 4);
	free(png); free(own); free(in); free(cat); free(to);

	static const struct { const char *name; int opens; } BIG[] = {{"big.png", 1}, {"big.jpg", 1}, {"toobig.png", 0}};
	for (int i = 0; i < 3; i++) {
		snprintf(path, sizeof(path), "%s/%s", dir, BIG[i].name);
		in = load(path, &len);
		own = picture_open(in, len, &w, &h);
		CHECK(!own == !BIG[i].opens);
		/* a red disc half as wide as the picture, made smaller, cut out and trimmed */
		CHECK(!own || (w > 480 && w < 520 && h > 480 && h < 520 && own[3] < 30 && own[(h / 2 * w + w / 2) * 4] > 200 && own[(h / 2 * w + w / 2) * 4 + 1] < 60));
		free(own);
		free(in);
	}

	static unsigned char cells[VC_CELL_N * VC_CELL_W * VC_CELL_H * 4];
	for (int i = 0; i < VC_CELL_N; i++)
		picture_battery(cells + i * VC_CELL_W * VC_CELL_H * 4, 0xE538B1, i);
	png = picture_png(cells, VC_CELL_W, VC_CELL_H * VC_CELL_N, &out_len);
	keep(dir, "battery.png", png, out_len);
	free(png);
	png = picture_plain(0xE647B6, 840, 500, &out_len);
	CHECK(png && picture_size(png, out_len, &w, &h) && w == 840 && h == 500 && png[25] == 3);
	keep(dir, "plain.png", png, out_len);
	free(png);
	printf(bad ? "%d failed\n" : "all picture checks passed\n", bad);
	return bad != 0;
}
