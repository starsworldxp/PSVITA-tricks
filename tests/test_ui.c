/* Draws each screen to a .ppm in the folder given, and tries the buttons. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../app/picture.h"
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

static void thumbs(void) {
	static unsigned char file[200000];
	FILE *f = fopen("app/art/kitty.png", "rb");
	assert(f);
	int len = (int)fread(file, 1, sizeof(file), f), w, h;
	fclose(f);
	unsigned char *cat = picture_open(file, len, &w, &h);
	assert(cat);
	picture_fit(ui.thumb, THUMB, 0, 0, THUMB, THUMB, cat, w, h);
	free(cat);
}

int main(int argc, char **argv) {
	const char *dir = argc > 1 ? argv[1] : ".";
	ui_init(&ui);
	strcpy(ui.message, "Saved. Now turn the Vita fully off, turn it on and run your hack. New parts are tried one after the other: wait two minutes "
	       "on the home screen, then open this app. If it freezes, hold power for 30 seconds and run the hack again: that part is off then.");
	shot(dir, "first");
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
	ui_key(&ui, K_L);
	ui_key(&ui, K_L); /* round to the last */
	assert(ui.part == P_GUIDE);
	assert(ui_key(&ui, K_SQUARE) == DO_NOTHING && ui.mode == MAIN); /* no colour to tune */
	strcpy(ui.file[0], "ux0:picture/SCREENSHOT/a_really_long_name_of_a_picture_file.png");
	strcpy(ui.file[1], "nofolder.jpg");
	ui.files = 2;
	assert(ui_key(&ui, K_LEFT) == DO_PICTURE && ui.choice == CHOICE_FILE + 1);
	assert(ui_key(&ui, K_RIGHT) == DO_PICTURE && ui.choice == CHOICE_SONY);
	assert(ui_touch(&ui, 440 + 430, 200) == DO_PICTURE && ui.choice == CHOICE_OURS);
	assert(ui_key(&ui, K_SELECT) == DO_LOOK && ui.on[VC_BAR]);
	thumbs();
	shot(dir, "guide");
	ui.choice = CHOICE_FILE;
	ui.bad = 1;
	shot(dir, "badfile");
	assert(ui_key(&ui, K_SELECT) == DO_LOOK && ui.choice == CHOICE_FILE); /* keeps someone's own */
	assert(ui_key(&ui, K_CIRCLE) == DO_PICTURE && ui.choice == CHOICE_SONY);
	assert(ui_touch(&ui, 40, 70) == DO_NOTHING && ui.part == VC_SETTINGS);
	shot(dir, "main");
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
	strcpy(ui.asked, "Clock & icons, Top bar, Battery, Settings' page");
	assert(ui_key(&ui, K_L) == DO_NOTHING && ui.mode == ASK);
	shot(dir, "ask");
	assert(ui_key(&ui, K_CROSS) == DO_KEEP && ui.mode == MAIN);
	ui.mode = ASK;
	assert(ui_key(&ui, K_CIRCLE) == DO_DROP);
	assert(ui_key(&ui, K_START) == DO_REPORT && !ui.reading);
	strcpy(ui.report, "Vita Colours 0.8, parts WWWK-, start 0\n== home screen\nstarting: battery\n");
	strcpy(ui.saved_to, "ux0:data/VitaColours/log.txt");
	char full[CODE_TEXT + 1], over[CODE_TEXT + 40];
	int n = 0;
	while (n < CODE_TEXT)
		n += snprintf(full + n, sizeof(full) - (size_t)n, "open bg%d.png: ours\n", n);
	ui_code(&ui, full); /* the most there can be */
	assert(ui.code[0]);
	shot(dir, "code");
	FILE *f = fopen(strcat(strcpy(over, dir), "/code.txt"), "wb");
	assert(f && fwrite(full, 1, CODE_TEXT, f) == CODE_TEXT);
	fclose(f);
	memset(over, 'a', sizeof(over) - 1);
	over[sizeof(over) - 1] = 0;
	ui_code(&ui, over); /* too much: no code, no harm */
	assert(!ui.code[0]);
	shot(dir, "nocode");
	assert(ui_key(&ui, K_START) == DO_NOTHING && ui.reading);
	for (int i = 0; i < 9; i++)
		ui_key(&ui, K_DOWN);
	assert(ui.scroll < 6); /* not past the end */
	shot(dir, "report");
	ui_key(&ui, K_CIRCLE);
	assert(ui.mode == MAIN);
	puts("all screen checks passed");
	return 0;
}
