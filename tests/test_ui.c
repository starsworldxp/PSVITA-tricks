/* Draws each screen to a .ppm in the folder given, and tries the buttons and touch. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../app/draw.h"
#include "../app/gpu.h"
#include "../app/picture.h"
#include "../app/ui.h"

static uint32_t px[SCREEN_W * SCREEN_H];
static Ui ui;
static const char *dir = ".";

/* Until all has come to rest. */
static void ui_draw(void) {
	int n = 0;
	while (ui_frame(&ui, n ? 100 : 16)) {
		gpu_show();
		assert(++n < 60);
	}
	gpu_read(px);
}

static void shot(const char *name) {
	char path[256];
	ui_draw();
	snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
	FILE *f = fopen(path, "wb");
	assert(f);
	fprintf(f, "P6 %d %d 255\n", SCREEN_W, SCREEN_H);
	for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
		assert(px[i] >> 24 == 0xFF);
		fwrite(&px[i], 1, 3, f);
	}
	fclose(f);
}

static void own_pictures(void) {
	static const char *const FILES[OURS] = {"star", "heart", "heart-left", "heart-pair", "heart-ring",
		"heart-chrome", "heart-sticker", "planet", "sparkles"};
	static unsigned char file[200000];
	for (int i = 0; i < OURS; i++) {
		char path[64];
		snprintf(path, sizeof(path), "app/art/%s.png", FILES[i]);
		FILE *f = fopen(path, "rb");
		assert(f);
		int len = (int)fread(file, 1, sizeof(file), f), w, h;
		fclose(f);
		unsigned char *px = picture_open(file, len, &w, &h);
		ui.thumb[CHOICE_OURS + i] = calloc(THUMB * THUMB, 4);
		assert(px && ui.thumb[CHOICE_OURS + i]);
		picture_fit((unsigned char *)ui.thumb[CHOICE_OURS + i], THUMB, 0, 0, THUMB, THUMB, px, w, h);
		free(px);
	}
}

static Action tap(int x, int y) {
	assert(ui_touch(&ui, DOWN, x, y) == DO_NOTHING);
	return ui_touch(&ui, UP, x + 3, y - 2);
}

static void drag(int x, int y, int to_x, int to_y) {
	ui_touch(&ui, DOWN, x, y);
	ui_touch(&ui, MOVE, (x + to_x) / 2, (y + to_y) / 2);
	ui_touch(&ui, MOVE, to_x, to_y);
	assert(ui_touch(&ui, UP, to_x, to_y) == DO_NOTHING);
}

/* Every message fits, with the longest names in it, and so do the words on its buttons. */
static void words(void) {
	const Words *all[] = {&SAVED_RESTART, &SAVED_RESTART_OPEN, &SAVED_LIVE, &SAVED_ORIGINAL, &OPEN_PAGE, &STILL_TRYING, &ALREADY_ORIGINAL,
	                      &ASK_REMOVE, &REMOVED, &PART_LEFT, &UPDATED, &FROZE, &BOOT_FAILED, &SETTINGS_FAILED, &BAD_PICTURE, &SOME_PICTURES, &NO_PICTURE, &KEPT_THEME, &ALREADY_KEPT, &NO_ROOM, &ASK_FORGET, &PICTURE_GONE,
	                      &NO_PLUGIN, &NO_SPACE, &NO_LIST, &NOT_REMOVED};
	for (unsigned i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
		const Words *w = all[i];
		ui_say(&ui, w, "Clock, Top bar, Battery, Settings page");
		assert(strlen(ui.text) < sizeof(ui.text) - 1 && ui_alert_lines(&ui) <= 7);
		assert(text_width(HEAD, w->title, 99) <= 384);
		assert(!w->ok || text_width(LABEL, w->ok, 99) <= 130);
		assert(!w->other || text_width(LABEL, w->other, 99) <= 130);
		ui_draw();
		ui.above = NOTHING;
	}
}

static void settle(void) {
	int n = 0;
	while (ui_tick(&ui, 16))
		assert(++n < 200);
	assert(ui.pos == ui.card * 256);
}

int main(int argc, char **argv) {
	dir = argc > 1 ? argv[1] : dir;
	ui_init(&ui);
	ui.choice = ui.saved.choice = CHOICE_OURS;
	assert(ui_wants(&ui) == CHOICE_OURS);
	own_pictures();
	assert(ui_wants(&ui) < 0);
	words();
	for (int i = 0; ui_idle(&ui); i++)
		assert(i <= THEMES + 6);
	shot("themes");

	/* the row of themes: never past its ends, by button and by finger */
	for (int i = 0; i < 20; i++) {
		ui_key(&ui, K_RIGHT);
		ui_tick(&ui, 16);
		ui_draw();
	}
	assert(ui.card == THEMES - 1);
	settle();
	for (int i = 0; i < 20; i++)
		ui_key(&ui, K_L);
	assert(ui.card == 0);
	drag(700, 200, 300, 210);
	assert(ui.card == 1);
	drag(300, 200, 700, 210);
	assert(tap(900, 200) == DO_NOTHING && ui.card == 1);
	assert(tap(60, 200) == DO_NOTHING && ui.card == 0);
	ui_key(&ui, K_LEFT);
	settle();

	/* using one */
	assert(ui_key(&ui, K_CROSS) == DO_SAVE && ui.on[VC_BAR]);
	ui.installed = 1;
	ui_key(&ui, K_RIGHT);
	ui_saved(&ui);
	assert(ui.card == 0 && ui.pos == 0);
	ui.above = BUSY;
	assert(ui_key(&ui, K_CROSS) == DO_NOTHING);
	shot("busy");
	ui_say(&ui, &SAVED_RESTART, "");
	shot("saved");
	assert(ui_key(&ui, K_L) == DO_NOTHING && ui.above == ALERT && ui.card == 0);
	assert(tap(20, 20) == DO_NOTHING && ui.above == ALERT);
	assert(ui_key(&ui, K_CROSS) == DO_NOTHING && ui.above == NOTHING);

	/* one's own colours */
	assert(ui_key(&ui, K_SQUARE) == DO_NOTHING && ui.mode == EDIT && ui.part == VC_SETTINGS);
	{ /* shuffle: all four parts, different each time, and Cancel takes it back */
		static Ui s;
		s = ui;
		uint32_t before = s.colour[VC_SETTINGS];
		assert(ui_key(&s, K_TRIANGLE) == DO_NOTHING && s.mode == EDIT);
		for (int i = 0; i < VC_PARTS; i++)
			assert(s.on[i] && s.colour[i] <= 0xFFFFFF);
		uint32_t first = s.colour[VC_SETTINGS];
		assert(first != before);
		ui_key(&s, K_TRIANGLE);
		assert(s.colour[VC_SETTINGS] != first);
		assert(ui_key(&s, K_CIRCLE) == DO_NOTHING && s.colour[VC_SETTINGS] == before);
	}
	{ /* keeping themes: three at most, first in the row, and removed again */
		static Ui s;
		s = ui;
		assert(ui_key(&s, K_START) == DO_LISTS && s.mines == 1 && s.above == ALERT);
		ui_key(&s, K_CROSS);
		assert(ui_key(&s, K_START) == DO_NOTHING && s.mines == 1);
		ui_key(&s, K_CROSS);
		for (int i = 0; i < 3; i++) {
			ui_key(&s, K_TRIANGLE);
			ui_key(&s, K_START);
			ui_key(&s, K_CROSS);
		}
		assert(s.mines == MINE);
		ui_key(&s, K_CIRCLE);
		for (int i = 0; i < 20; i++)
			ui_key(&s, K_LEFT);
		assert(s.card == 0);
		assert(ui_key(&s, K_TRIANGLE) == DO_NOTHING && s.above == ALERT);
		assert(ui_key(&s, K_CROSS) == DO_FORGET);
		uint32_t second = s.mine[1].look.colour[VC_SETTINGS];
		ui_forget(&s);
		assert(s.mines == MINE - 1 && s.mine[0].look.colour[VC_SETTINGS] == second);
		assert(ui_key(&s, K_CROSS) == DO_SAVE && s.colour[VC_SETTINGS] == second);
		ui_saved(&s);
		assert(s.card == 0);
		ui = s;
		shot("mine");
		ui.mines = 0;
		ui = s;
		ui.mines = 0;
		ui_saved(&ui);
		ui_key(&ui, K_SQUARE);
	}
	ui_key(&ui, K_TRIANGLE);
	shot("shuffle");
	ui_key(&ui, K_CIRCLE);
	ui_key(&ui, K_SQUARE);
	uint32_t was = ui.colour[VC_SETTINGS];
	assert(was == ui.saved.look.colour[VC_SETTINGS]); /* opening it changes nothing */
	for (int i = 0; i < 20; i++)
		ui_key(&ui, K_LEFT);
	assert(!ui.on[VC_SETTINGS]); /* the first is Sony's own */
	shot("original");
	ui_key(&ui, K_DOWN);
	assert(ui.row == 0); /* which has no shades */
	for (int i = 0; i < 20; i++)
		ui_key(&ui, K_RIGHT);
	assert(ui.on[VC_SETTINGS] && ui.pick[VC_SETTINGS].swatch == SWATCHES - 1);
	ui_key(&ui, K_DOWN);
	for (int i = 0; i < 80; i++)
		ui_key(&ui, K_LEFT);
	assert(ui.pick[VC_SETTINGS].hue == 0);
	ui_key(&ui, K_RIGHT);
	assert(ui.pick[VC_SETTINGS].hue > 0);
	ui_key(&ui, K_LEFT);
	assert(ui.pick[VC_SETTINGS].hue == 0);
	drag(500, 493, 940, 493);
	assert(ui.pick[VC_SETTINGS].shade == 100 && ui.slider < 0);
	shot("own");
	assert(tap(806, 20) == DO_NOTHING && ui.part == VC_ICONS);
	assert(tap(915, 20) == DO_NOTHING && ui.part == VC_BATTERY);
	assert(tap(300, 20) == DO_NOTHING && ui.part == VC_BAR);
	assert(tap(700, 300) == DO_NOTHING && ui.part == VC_SETTINGS);
	assert(tap(598, 397) == DO_NOTHING && ui.part == VC_ICONS);
	assert(tap(50 + 54 + 21, 437) == DO_NOTHING && ui.colour[VC_ICONS] == 0xE647B6);
	ui_key(&ui, K_R);
	shot("customise");

	/* cancelled: as it was */
	assert(tap(90, 82) == DO_NOTHING && ui.mode == THEMED && ui.colour[VC_SETTINGS] == was);
	ui_key(&ui, K_SQUARE);

	/* pictures */
	assert(tap(200, 290) == DO_NOTHING && ui.part == P_GUIDE);
	strcpy(ui.file[0], "ux0:picture/SCREENSHOT/a_really_long_name_of_a_picture_file.png");
	ui.files = 30;
	ui.broken[CHOICE_FILE] = 1;
	assert(ui_wants(&ui) < 0); /* none of them in the short row yet */
	ui_key(&ui, K_LEFT);
	assert(ui.choice == CHOICE_SONY);
	ui_key(&ui, K_LEFT);
	assert(ui.choice == CHOICE_SONY);
	for (int i = 0; i < OURS + 3; i++)
		ui_key(&ui, K_RIGHT);
	assert(ui.choice == CHOICE_SPARKLES); /* each of ours in turn; past the way to all of them is nothing yet */
	ui.choice = CHOICE_OURS;
	ui.files = 0;
	ui_key(&ui, K_SQUARE);
	assert(ui.mode == EDIT); /* no pictures, nothing to open */

	/* all pictures */
	ui.files = 1000;
	for (int i = CHOICE_FILE + 1; i < CHOICE_FILE + 40; i++)
		ui.thumb[i] = ui.thumb[CHOICE_OURS];
	ui.scroll = 0; /* See all is second in the row */
	assert(tap(50 + 1 * 104 + 40, 460) == DO_NOTHING && ui.mode == GRID && ui.cell == 0);
	assert(ui_wants(&ui) < 0);
	assert(ui_key(&ui, K_CROSS) == DO_NOTHING && !strcmp(ui.words->title, BAD_PICTURE.title)); /* a damaged one isn't taken */
	ui_key(&ui, K_CROSS);
	ui_key(&ui, K_UP);
	ui_key(&ui, K_LEFT);
	assert(ui.cell == 0 && ui.down == 0);
	ui_key(&ui, K_RIGHT);
	assert(ui_key(&ui, K_SQUARE) == DO_LISTS && ui.favourite[1]);
	shot("grid");
	ui_key(&ui, K_DOWN);
	assert(ui.cell == 9);
	for (int i = 0; i < 300; i++)
		ui_key(&ui, K_DOWN);
	assert(ui.cell / 8 == 124);
	shot("gridend");
	ui_key(&ui, K_R);
	assert(ui.cell == 999);
	assert(ui_wants(&ui) >= CHOICE_FILE + 900 && ui_shows(&ui, CHOICE_FILE + 999) && !ui_shows(&ui, CHOICE_FILE + 500));
	assert(ui_key(&ui, K_TRIANGLE) == DO_LISTS && ui.oldest_first && ui.cell == 0 && ui.down == 0);
	assert(ui_wants(&ui) == CHOICE_FILE + 999 && ui_shows(&ui, CHOICE_FILE + 999));
	assert(tap(29 + 114 * 2 + 50, 92 + 114 + 50) == DO_NOTHING && ui.cell == 10);
	assert(tap(29 + 114 * 2 + 50, 92 + 114 + 50) == DO_LISTS && ui.mode == EDIT && ui.choice == CHOICE_FILE + 989);
	assert(ui.recents == 1 && ui.recent[0] == ui.choice);
	ui_key(&ui, K_SQUARE);
	assert(ui.mode == GRID && ui.cell == 10); /* opens where the chosen one is */
	ui_key(&ui, K_TRIANGLE);

	/* it follows a finger, glides on, and stops at a touch or at the end */
	ui_touch(&ui, DOWN, 400, 500);
	for (int i = 1; i <= 10; i++) {
		ui_touch(&ui, MOVE, 400, 500 - i * 30);
		ui_tick(&ui, 50);
	}
	assert(ui.down == 300 && ui.speed > 300);
	ui_touch(&ui, UP, 400, 200);
	assert(ui.cell == 0);
	for (int i = 0; i < 5; i++)
		assert(ui_tick(&ui, 50));
	assert(ui.down > 350);
	assert(tap(400, 300) == DO_NOTHING && ui.cell == 0 && !ui_tick(&ui, 16) && ui.speed == 0);
	for (int i = 0; i < 2000; i++)
		ui_touch(&ui, DOWN, 400, 100), ui_touch(&ui, MOVE, 400, 540), ui_touch(&ui, UP, 400, 540);
	assert(ui.down == 0);
	ui.speed = 3000; /* slow frames: it still comes to rest */
	for (int i = 0; i < 60; i++)
		ui_tick(&ui, 200);
	assert(ui.speed == 0 && ui.down > 0);
	ui_key(&ui, K_CIRCLE);
	assert(ui.mode == EDIT);

	/* the short row: favourites, then the last ones used, each once */
	for (int i = 10; i < 20; i++)
		ui_used(&ui, CHOICE_FILE + i);
	ui_used(&ui, CHOICE_FILE + 15);
	ui_used(&ui, CHOICE_FILE + 1);
	ui_used(&ui, CHOICE_OURS);
	assert(ui.recents == RECENTS && ui.recent[0] == CHOICE_FILE + 1 && ui.recent[1] == CHOICE_FILE + 15 && ui.recent[2] == CHOICE_FILE + 19);
	ui.choice = CHOICE_SPARKLES; /* the last of ours */
	ui_key(&ui, K_RIGHT);
	assert(ui.choice == CHOICE_FILE + 1);
	ui_key(&ui, K_RIGHT);
	assert(ui.choice == CHOICE_FILE + 15);
	shot("picture");
	for (int i = 0; i < 20; i++)
		ui_key(&ui, K_RIGHT);
	assert(ui.choice == ui.recent[RECENTS - 1]);
	memset(ui.favourite, 1, 1000);
	for (int i = 0; i < 60; i++)
		ui_key(&ui, K_RIGHT);
	assert(ui.choice == CHOICE_FILE + SHORTCUTS - 1 && ui.scroll > 1000);
	ui_draw();
	drag(100, 460, 950, 460);
	drag(100, 460, 950, 460);
	drag(100, 460, 950, 460);
	for (int i = 0; i < 4; i++)
		drag(100, 460, 950, 460);
	assert(ui.scroll == 0);
	ui.broken[ui.choice] = 1;
	assert(ui_key(&ui, K_CROSS) == DO_NOTHING && !strcmp(ui.words->title, BAD_PICTURE.title)); /* nor saved */
	ui_key(&ui, K_CROSS);
	memset(ui.favourite, 0, sizeof(ui.favourite));
	ui.files = ui.recents = 0;
	ui.choice = CHOICE_OURS;

	/* their own, saved, comes first */
	ui_key(&ui, K_L);
	ui_key(&ui, K_LEFT);
	assert(tap(870, 82) == DO_SAVE);
	ui_saved(&ui);
	assert(ui.mode == THEMED && ui.card == 0);
	shot("yours");
	ui_key(&ui, K_SQUARE);
	assert(ui.colour[VC_BATTERY] == ui.saved.look.colour[VC_BATTERY]);
	ui_key(&ui, K_CIRCLE);

	/* the menu */
	assert(ui_key(&ui, K_START) == DO_NOTHING && ui.above == MENU);
	shot("menu");
	assert(tap(100, 100) == DO_NOTHING && ui.above == NOTHING && ui.card == 0);
	assert(tap(860, 490) == DO_NOTHING && ui.above == MENU);
	assert(tap(700, 430) == DO_ORIGINAL && ui.above == NOTHING);
	ui_key(&ui, K_START);
	for (int i = 0; i < 5; i++)
		ui_key(&ui, K_DOWN);
	assert(ui_key(&ui, K_CROSS) == DO_NOTHING && !strcmp(ui.words->title, ASK_REMOVE.title)); /* asks first */
	shot("remove");
	assert(ui_key(&ui, K_CIRCLE) == DO_NOTHING && ui.above == NOTHING);
	ui_say(&ui, &ASK_REMOVE, "");
	assert(ui_key(&ui, K_CROSS) == DO_RESTORE);
	ui_say(&ui, &FROZE, "Clock, Top bar");
	shot("froze");
	assert(ui_key(&ui, K_CIRCLE) == DO_RETRY);
	ui_say(&ui, &SAVED_LIVE, "");
	assert(ui_key(&ui, K_CIRCLE) == DO_NOTHING && ui.above == NOTHING);

	/* help and the log */
	ui_key(&ui, K_START);
	assert(ui_key(&ui, K_CROSS) == DO_REPORT && ui.mode == HELP);
	strcpy(ui.saved_to, "ux0:data/VitaColours/log.txt");
	char full[CODE_TEXT + 1], over[CODE_TEXT + 40];
	int n = 0;
	while (n < CODE_TEXT)
		n += snprintf(full + n, sizeof(full) - (size_t)n, "open bg%d.png: ours\n", n);
	ui_code(&ui, full); /* the most there can be */
	assert(ui.code[0]);
	shot("code");
	FILE *f = fopen(strcat(strcpy(over, dir), "/code.txt"), "wb");
	assert(f && fwrite(full, 1, CODE_TEXT, f) == CODE_TEXT);
	fclose(f);
	memset(over, 'a', sizeof(over) - 1);
	over[sizeof(over) - 1] = 0;
	ui_code(&ui, over); /* too much: no code, no harm */
	assert(!ui.code[0]);
	shot("nocode");
	assert(ui_key(&ui, K_SQUARE) == DO_NOTHING && ui.mode == LOG);
	strcpy(ui.report, full);
	strcat(ui.report, "and a line that goes on for far longer than there is room for on this screen, as the lines in logs will do when a path is in them, on and on\n");
	shot("log");
	for (int i = 0; i < 30; i++)
		ui_key(&ui, K_DOWN);
	shot("logend");
	assert(ui.line > 0 && ui.line < 60); /* not past the end */
	ui_key(&ui, K_CIRCLE);
	ui_key(&ui, K_CIRCLE);
	assert(ui.mode == THEMED);

	/* and taken out again: no card of their own, nothing in use */
	memset(ui.on, 0, sizeof(ui.on));
	ui.installed = 0;
	ui_saved(&ui);
	shot("first");
	puts("all screen checks passed");
	return 0;
}
