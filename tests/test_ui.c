/* Draws each screen to a .ppm in the folder given, and tries the buttons. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../app/ui.h"

static uint32_t px[SCREEN_W * SCREEN_H];

static void shot(const Ui *ui, const char *dir, const char *name) {
	char path[256];
	ui_draw(ui, px, SCREEN_W);
	snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
	FILE *f = fopen(path, "wb");
	assert(f);
	fprintf(f, "P6 %d %d 255\n", SCREEN_W, SCREEN_H);
	for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
		fwrite(&px[i], 1, 3, f);
	fclose(f);
}

int main(int argc, char **argv) {
	const char *dir = argc > 1 ? argv[1] : ".";
	Ui ui;
	ui_init(&ui);
	strcpy(ui.message, "Pick a colour, then press X to save it.");
	for (int i = 0; i < 40; i++) /* never off the palette */
		ui_key(&ui, (Key[]){K_UP, K_LEFT, K_DOWN, K_RIGHT}[i / 10]);
	assert(ui.at == PALETTE_N - 1);
	assert(ui_touch(&ui, 440 + 60 + 5, 124 + 5) == DO_NOTHING && ui.at == 1);
	shot(&ui, dir, "main");
	assert(ui_key(&ui, K_CROSS) == DO_SAVE);
	ui_key(&ui, K_SQUARE);
	for (int i = 0; i < 60; i++)
		ui_key(&ui, K_RIGHT);
	assert(ui.mode == TUNE && ui.colour >> 16 == 0xFF);
	assert(ui_touch(&ui, 480, 200) == DO_NOTHING && !(ui.colour & 0xFF00));
	shot(&ui, dir, "tune");
	ui_key(&ui, K_CIRCLE);
	assert(ui_touch(&ui, 500, 500) == DO_NOTHING && ui.mode == CONFIRM); /* asks first */
	shot(&ui, dir, "confirm");
	assert(ui_key(&ui, K_CIRCLE) == DO_NOTHING && ui.mode == MAIN);
	ui_key(&ui, K_TRIANGLE);
	assert(ui_key(&ui, K_CROSS) == DO_RESTORE);
	assert(ui_key(&ui, K_R) == DO_REPORT);
	strcpy(ui.report, "Vita Colours 0.1, colour 0277BD\npaf ready: 0x00040001\n0 5E9535B3 scene 960x544 col FFFFFFFF show 100\n");
	shot(&ui, dir, "report");
	puts("all screen checks passed");
	return 0;
}
