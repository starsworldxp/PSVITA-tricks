/* Draws each screen to a .ppm in the folder given, and tries the buttons. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../app/ui.h"

static uint32_t px[SCREEN_W * SCREEN_H];
static Ui ui;

static void shot(const char *dir, const char *name) {
	char path[256];
	ui_draw(&ui, px, SCREEN_W);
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
	ui_init(&ui);
	strcpy(ui.message, "Saved. To test the clock colour: turn the Vita fully off, turn it on and run your hack. Wait a minute, then open this app. "
	       "If it freezes, hold power for 30 seconds and run the hack again: it is already switched off.");
	for (int i = 0; i < 40; i++) /* never off the palette */
		ui_key(&ui, (Key[]){K_UP, K_LEFT, K_DOWN, K_RIGHT}[i / 10]);
	assert(ui.at == PALETTE_N - 1 && ui.on[VC_SETTINGS] && !ui.on[VC_ICONS]);
	assert(ui_touch(&ui, 440 + 60 + 5, 178 + 5) == DO_NOTHING && ui.at == 1);
	uint32_t was = ui.colour[VC_SETTINGS];
	assert(ui_key(&ui, K_CROSS) == DO_SAVE);
	ui_key(&ui, K_R); /* each part has its own colour */
	ui_key(&ui, K_DOWN);
	assert(ui.part == VC_ICONS && ui.on[VC_ICONS] && ui.colour[VC_SETTINGS] == was);
	ui_key(&ui, K_CIRCLE);
	assert(!ui.on[VC_ICONS]);
	ui_key(&ui, K_R); /* round to the first */
	assert(ui.part == VC_SETTINGS);
	assert(ui_touch(&ui, 230, 70) == DO_NOTHING && ui.part == VC_ICONS);
	assert(ui_key(&ui, K_SELECT) == DO_NOTHING && ui.on[VC_ICONS] && ui.on[VC_SETTINGS]);
	shot(dir, "main");
	ui_touch(&ui, 40, 70);
	ui_key(&ui, K_SQUARE);
	for (int i = 0; i < 60; i++)
		ui_key(&ui, K_RIGHT);
	assert(ui.mode == TUNE && ui.colour[0] >> 16 == 0xFF);
	assert(ui_touch(&ui, 480, 250) == DO_NOTHING && !(ui.colour[0] & 0xFF00));
	shot(dir, "tune");
	ui_key(&ui, K_CIRCLE);
	assert(ui_touch(&ui, 700, 500) == DO_NOTHING && ui.mode == CONFIRM); /* asks first */
	shot(dir, "confirm");
	assert(ui_key(&ui, K_CIRCLE) == DO_NOTHING && ui.mode == MAIN);
	ui_key(&ui, K_TRIANGLE);
	assert(ui_key(&ui, K_CROSS) == DO_RESTORE);
	ui.mode = ASK;
	assert(ui_key(&ui, K_L) == DO_NOTHING && ui.mode == ASK);
	shot(dir, "ask");
	assert(ui_key(&ui, K_CROSS) == DO_KEEP && ui.mode == MAIN);
	ui.mode = ASK;
	assert(ui_key(&ui, K_CIRCLE) == DO_DROP);
	assert(ui_key(&ui, K_START) == DO_REPORT);
	strcpy(ui.report, "Vita Colours 0.3, home screen state W\n== home screen\nhalf a minute, all well: noted\n");
	shot(dir, "report");
	puts("all screen checks passed");
	return 0;
}
