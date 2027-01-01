#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/qrcodegen.h"
#include "draw.h"
#include "picture.h"

#define INK 0x1C1017
#define GREY 0x4A3843
#define ACCENT 0xE62E98
#define RED 0xD9203F
#define WHITE 0xFFFFFF

static const char *const PART_NAMES[PARTS] = {"Page", "Clock", "Top bar", "Battery", "Picture"};

/* The order on the screen, from Settings' own look to the last theme. */
static const struct { const char *name; uint32_t colour[VC_PARTS]; } THEME[THEMES] = {
	{"Blossom", {0xE647B6, 0xC2208F, 0xF6D3F2, 0xE538B1}},
	{"Ember", {0xF26A2E, 0x9E3208, 0xFFE0CE, 0xF0632D}},
	{"Mint", {0x1FAF8B, 0x0B6B54, 0xCFF3E7, 0x1FAF8B}},
	{"Sky", {0x2F95F0, 0x0A5AA8, 0xD6ECFF, 0x2F95F0}},
	{"Lavender", {0x8E62E0, 0x5A2FB0, 0xE6DAFF, 0x8E5BE8}},
	{"Midnight", {0x3F49C8, 0xD5D8FF, 0x1B1D4D, 0x8C92FF}},
	{"Graphite", {0x4A4A52, 0xFFFFFF, 0x1C1C1E, 0x9AA3B5}},
};
static const uint32_t ORIGINAL[VC_PARTS] = {0x6FA800, 0xF6F6F6, 0x30323A, 0x7DB81E};

enum { S_ORIGINAL, S_WHITE = 10, S_BLACK, S_OWN };
static const uint32_t SWATCH[SWATCHES] = {0, 0xFF4D57, 0xFF8C32, 0xFFCC1F, 0x3ECF6A, 0x16BFA6, 0x2F9DFF, 0x5B5FF0, 0xA35BF2, 0xEE62B8, 0xFFFFFF, 0x1C1C1E, 0};

/* ---- colours ---- */

static uint32_t of_hue(int h) {
	static const uint32_t RIM[7] = {0xFF4040, 0xFFE040, 0x40E060, 0x30D0F0, 0x4060FF, 0xF040F0, 0xFF4040};
	h = h < 0 ? 0 : h > 359 ? 359 : h;
	return mix(RIM[h / 60], RIM[h / 60 + 1], h % 60 * 256 / 60);
}

static int is_grey(int swatch) { return swatch == S_WHITE || swatch == S_BLACK; }

/* shade: 0 light to 100 dark, with the colour itself in the middle. */
static uint32_t shaded(int swatch, int hue, int shade) {
	if (is_grey(swatch))
		return mix(0xFFFFFF, 0x101012, shade * 256 / 100);
	uint32_t c = swatch == S_OWN ? of_hue(hue) : SWATCH[swatch];
	return shade < 50 ? mix(0xFFFFFF, c, shade * 256 / 50) : mix(c, mix(c, 0x080008, 200), (shade - 50) * 256 / 50);
}

static int apart(uint32_t a, uint32_t b) {
	int sum = 0;
	for (int s = 0; s < 24; s += 8)
		sum += abs((int)(a >> s & 0xFF) - (int)(b >> s & 0xFF));
	return sum;
}

/* Puts the panel where the colours are, or as near as it gets. The colours stay as they are. */
static void find_picks(Ui *ui) {
	for (int p = 0; p < VC_PARTS; p++) {
		int best = 1000;
		ui->pick[p].swatch = S_ORIGINAL;
		ui->pick[p].shade = 50;
		ui->pick[p].hue = 320;
		for (int s = 1; ui->on[p] && s < S_OWN; s++)
			for (int k = 0; k <= 100; k += 2) {
				int d = apart(shaded(s, 0, k), ui->colour[p]) + (s < S_WHITE ? 0 : 6);
				if (d < best) {
					best = d;
					ui->pick[p].swatch = s;
					ui->pick[p].shade = k;
				}
			}
		if (best <= 45 || !ui->on[p])
			continue;
		for (int h = 0; h < 360; h += 4)
			for (int k = 0; k <= 100; k += 4) {
				int d = apart(shaded(S_OWN, h, k), ui->colour[p]) + 6;
				if (d < best) {
					best = d;
					ui->pick[p].swatch = S_OWN;
					ui->pick[p].shade = k;
					ui->pick[p].hue = h;
				}
			}
	}
}

static void use_pick(Ui *ui) {
	int p = ui->part, s = ui->pick[p].swatch;
	ui->on[p] = s != S_ORIGINAL;
	if (ui->on[p])
		ui->colour[p] = shaded(s, ui->pick[p].hue, ui->pick[p].shade);
}

static void pick(Ui *ui, int swatch) {
	if (swatch < 0 || swatch >= SWATCHES)
		return;
	ui->pick[ui->part].swatch = swatch;
	ui->pick[ui->part].shade = swatch == S_WHITE ? 0 : swatch == S_BLACK ? 95 : 50;
	use_pick(ui);
}

/* ---- the row of themes ---- */

static int same_look(const Look *a, const Look *b) {
	for (int i = 0; i < VC_PARTS; i++)
		if (a->on[i] != b->on[i] || (a->on[i] && a->colour[i] != b->colour[i]))
			return 0;
	return 1;
}

static Look theme_look(int t) {
	Look l;
	for (int i = 0; i < VC_PARTS; i++) {
		l.on[i] = 1;
		l.colour[i] = THEME[t].colour[i];
	}
	return l;
}

/* The theme that is saved; THEMES if it is one of their own, -1 if there is none. */
static int saved_theme(const Ui *ui) {
	int any = ui->installed && ui->saved.choice != CHOICE_SONY;
	for (int i = 0; i < VC_PARTS; i++)
		any |= ui->saved.look.on[i];
	if (!any)
		return -1;
	for (int t = 0; t < THEMES; t++) {
		Look l = theme_look(t);
		if (same_look(&l, &ui->saved.look))
			return t;
	}
	return THEMES;
}

static int own_card(const Ui *ui) { return saved_theme(ui) == THEMES; }
static int cards(const Ui *ui) { return THEMES + own_card(ui); }
static Look card_look(const Ui *ui, int card) { return own_card(ui) && !card ? ui->saved.look : theme_look(card - own_card(ui)); }
static const char *card_name(const Ui *ui, int card) { return own_card(ui) && !card ? "Your colours" : THEME[card - own_card(ui)].name; }
static int in_use(const Ui *ui, int card) {
	int t = saved_theme(ui);
	return ui->installed && t >= 0 && card == (t == THEMES ? 0 : t);
}

static void take_card(Ui *ui) {
	Look l = card_look(ui, ui->card);
	memcpy(ui->on, l.on, sizeof(ui->on));
	memcpy(ui->colour, l.colour, sizeof(ui->colour));
}

static void take_back(Ui *ui) {
	memcpy(ui->on, ui->saved.look.on, sizeof(ui->on));
	memcpy(ui->colour, ui->saved.look.colour, sizeof(ui->colour));
	ui->choice = ui->saved.choice;
}

void ui_init(Ui *ui) {
	memset(ui, 0, sizeof(*ui));
	ui->slider = -1;
}

void ui_saved(Ui *ui) {
	memcpy(ui->saved.look.on, ui->on, sizeof(ui->on));
	memcpy(ui->saved.look.colour, ui->colour, sizeof(ui->colour));
	ui->saved.choice = ui->choice;
	int t = saved_theme(ui);
	ui->mode = THEMED;
	ui->card = t < 0 || t == THEMES ? 0 : t;
	ui->pos = ui->card * 256;
}

void ui_say(Ui *ui, const Words *w, const char *names) {
	ui->words = w;
	snprintf(ui->text, sizeof(ui->text), w->text, names);
	ui->above = ALERT;
}

void ui_code(Ui *ui, const char *s) {
	static uint8_t work[qrcodegen_BUFFER_LEN_MAX];
	_Static_assert(CODE_BYTES >= qrcodegen_BUFFER_LEN_MAX, "room for any code");
	memset(ui->code, 0, sizeof(ui->code));
	if (!qrcodegen_encodeText(s, work, ui->code, qrcodegen_Ecc_LOW, 1, CODE_VERSION, qrcodegen_Mask_AUTO, 0))
		ui->code[0] = 0;
}

/* ---- where things are ---- */

typedef enum { SOLID, CLEAR, PINK, PALE, DANGER, FLAT } Kind;
typedef struct { Box at; Key key; const char *label; Kind kind; } Button;

static const Box SHEET = {24, 370, 912, 156};
#define SWATCH_SIZE 42
static Box swatch_box(int i) { return (Box){50 + i * (860 - SWATCH_SIZE) / (SWATCHES - 1), 416, SWATCH_SIZE, SWATCH_SIZE}; }
#define TILE 88
#define TILE_STEP 104
/* The short row of pictures: Sony's, ours, the way to all of them, favourites, then the last ones used. */
#define ALL (-1)
static int short_row(const Ui *ui, int *list) {
	int n = 0, hearts = 0;
	list[n++] = CHOICE_SONY;
	list[n++] = CHOICE_OURS;
	if (ui->files)
		list[n++] = ALL;
	for (int i = 0; i < ui->files && hearts < SHORTCUTS; i++)
		if (ui->favourite[i]) {
			list[n++] = CHOICE_FILE + i;
			hearts++;
		}
	const int first = n - hearts;
	for (int i = 0; i < ui->recents; i++) {
		int there = 0;
		for (int k = first; k < n; k++)
			there |= list[k] == ui->recent[i];
		if (!there)
			list[n++] = ui->recent[i];
	}
	return n;
}
#define ROW_MOST (3 + SHORTCUTS + RECENTS)

/* GRID */
#define COLUMNS 8
#define CELL_STEP 114
#define GRID_TOP 84
static Box cell_box(const Ui *ui, int i) { return (Box){29 + i % COLUMNS * CELL_STEP, GRID_TOP + 8 + i / COLUMNS * CELL_STEP - ui->down, THUMB, THUMB}; }
static int cell_choice(const Ui *ui, int i) { return CHOICE_FILE + (ui->oldest_first ? ui->files - 1 - i : i); }

static Box tile_box(const Ui *ui, int i) { return (Box){50 + i * TILE_STEP - ui->scroll, 422, TILE, TILE}; }
static const Box LR[2] = {{340, 382, 44, 30}, {576, 382, 44, 30}};
/* The parts on the page as it is drawn in EDIT. */
static const Box PART_AT[PARTS] = {{6, 46, 948, 520}, {732, 3, 152, 34}, {4, 3, 952, 34}, {888, 3, 58, 34}, {64, 230, 324, 124}};

static int own_colour(const Ui *ui) { return ui->part < VC_PARTS && ui->pick[ui->part].swatch == S_OWN; }
static int sliders(const Ui *ui) { return ui->part == P_GUIDE || !ui->on[ui->part] ? 0 : own_colour(ui) ? 2 : 1; }
/* The last slider is the shade; before it, for a colour of their own, the hue. */
static Box slider_box(const Ui *ui, int i) {
	return sliders(ui) == 2 ? (Box){50 + i * 440, 482, 420, 22} : (Box){50, 482, 860, 22};
}

static int menu_y(int i) { return 353 + i * 52; }
static const Box MENU_BOX = {614, 342, 322, 178};
static const char *const MENU_ITEMS[3] = {"Help", "Original colours", "Remove Vita Colours"};

#define ALERT_W 440
#define ALERT_IN (ALERT_W - 56)
int ui_alert_lines(const Ui *ui) { return paragraph(BODY, 0, 0, ALERT_IN, 0, ui->text, 0); }
static Box alert_box(const Ui *ui) {
	int h = 30 + 36 + 8 + ui_alert_lines(ui) * 26 + 24 + 56 + 28;
	return (Box){(SCREEN_W - ALERT_W) / 2, (SCREEN_H - h) / 2 - 16, ALERT_W, h};
}

#define BUTTONS_MOST 4
static int buttons(const Ui *ui, Button *b) {
	int n = 0;
	if (ui->above == BUSY)
		return 0;
	if (ui->above == ALERT) {
		Box a = alert_box(ui);
		int y = a.y + a.h - 84, two = ui->words->other != NULL, w = two ? (ALERT_IN - 12) / 2 : ALERT_IN;
		if (two)
			b[n++] = (Button){{a.x + 28, y, w, 56}, K_CIRCLE, ui->words->other, PALE};
		b[n++] = (Button){{a.x + 28 + (two ? w + 12 : 0), y, w, 56}, K_CROSS, ui->words->ok ? ui->words->ok : "OK",
		                  ui->words->ok_does == DO_RESTORE ? DANGER : PINK};
		return n;
	}
	if (ui->mode == THEMED) {
		b[n++] = (Button){{258, 464, 212, 56}, K_CROSS, in_use(ui, ui->card) ? "In use" : "Use theme", SOLID};
		b[n++] = (Button){{484, 464, 212, 56}, K_SQUARE, "Customise", CLEAR};
		b[n++] = (Button){{782, 464, 154, 56}, K_START, "Menu", CLEAR};
	} else if (ui->mode == EDIT) {
		b[n++] = (Button){{24, 58, 142, 50}, K_CIRCLE, "Cancel", CLEAR};
		b[n++] = (Button){{806, 58, 130, 50}, K_CROSS, "Done", SOLID};
	} else if (ui->mode == GRID) {
		b[n++] = (Button){{24, 17, 118, 50}, K_CIRCLE, "Back", FLAT};
		b[n++] = (Button){{398, 17, 196, 50}, K_TRIANGLE, ui->oldest_first ? "Oldest first" : "Newest first", FLAT};
		b[n++] = (Button){{604, 17, 184, 50}, K_SQUARE, ui->favourite[cell_choice(ui, ui->cell) - CHOICE_FILE] ? "Unfavourite" : "Favourite", FLAT};
		b[n++] = (Button){{798, 17, 138, 50}, K_CROSS, "Choose", SOLID};
	} else if (ui->mode == HELP) {
		b[n++] = (Button){{28, 468, 124, 52}, K_CIRCLE, "Back", SOLID};
		b[n++] = (Button){{164, 468, 176, 52}, K_SQUARE, "Read the log", CLEAR};
	} else {
		b[n++] = (Button){{24, 468, 124, 52}, K_CIRCLE, "Back", SOLID};
		b[n++] = (Button){{704, 468, 110, 52}, K_UP, "Up", CLEAR};
		b[n++] = (Button){{826, 468, 110, 52}, K_DOWN, "Down", CLEAR};
	}
	return n;
}

static int inside(Box b, int x, int y, int more) { return x >= b.x - more && x < b.x + b.w + more && y >= b.y - more && y < b.y + b.h + more; }

/* ---- the buttons ---- */

static int limit(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

static void move_card(Ui *ui, int by) { ui->card = limit(ui->card + by, 0, cards(ui) - 1); }

static void scroll_to(Ui *ui, int to) {
	int list[ROW_MOST], most = short_row(ui, list) * TILE_STEP - 16 - 860;
	ui->scroll = limit(to, 0, most > 0 ? most : 0);
}

/* So that the picture in use is in sight. */
static void find_choice(Ui *ui) {
	int list[ROW_MOST], n = short_row(ui, list);
	for (int i = 0; i < n; i++) {
		int x = tile_box(ui, i).x;
		if (list[i] == ui->choice && x < 50)
			scroll_to(ui, ui->scroll + x - 50 - TILE_STEP / 2);
		else if (list[i] == ui->choice && x + TILE > 910)
			scroll_to(ui, ui->scroll + x + TILE - 910 + TILE_STEP / 2);
	}
	scroll_to(ui, ui->scroll);
}

static void step_choice(Ui *ui, int by) {
	int list[ROW_MOST], n = short_row(ui, list), at = 0;
	for (int i = 0; i < n; i++)
		at = list[i] == ui->choice ? i : at;
	at += by;
	if (at > 0 && at < n && list[at] == ALL)
		at += by;
	if (at < 0 || at >= n)
		return;
	ui->choice = list[at];
	find_choice(ui);
}

void ui_used(Ui *ui, int choice) {
	int at = 0;
	if (choice < CHOICE_FILE)
		return;
	while (at < ui->recents && ui->recent[at] != choice)
		at++;
	if (at == ui->recents && ui->recents < RECENTS)
		ui->recents++;
	for (at = at < RECENTS ? at : RECENTS - 1; at > 0; at--)
		ui->recent[at] = ui->recent[at - 1];
	ui->recent[0] = choice;
}

/* ---- all pictures ---- */

static void glide_to(Ui *ui, int down) {
	int rows = (ui->files + COLUMNS - 1) / COLUMNS, most = GRID_TOP + 8 + rows * CELL_STEP + 14 - SCREEN_H;
	ui->down = limit(down, 0, most > 0 ? most : 0);
}

static void to_cell(Ui *ui, int cell) {
	ui->cell = limit(cell, 0, ui->files - 1);
	ui->speed = 0;
	Box b = cell_box(ui, ui->cell);
	if (b.y < GRID_TOP + 8)
		glide_to(ui, ui->down + b.y - GRID_TOP - 8);
	else if (b.y + b.h > SCREEN_H - 14)
		glide_to(ui, ui->down + b.y + b.h - SCREEN_H + 14);
}

static void open_grid(Ui *ui) {
	if (!ui->files)
		return;
	ui->mode = GRID;
	ui->down = ui->speed = ui->finger = 0;
	ui->cell = 0;
	for (int i = 0; i < ui->files; i++)
		if (cell_choice(ui, i) == ui->choice)
			to_cell(ui, i);
}

static Action grid_key(Ui *ui, Key k) {
	int c = cell_choice(ui, ui->cell), by = 0;
	switch (k) {
	case K_LEFT: by = -1; break;
	case K_RIGHT: by = 1; break;
	case K_UP: by = ui->cell >= COLUMNS ? -COLUMNS : 0; break;
	case K_DOWN: by = ui->cell / COLUMNS < (ui->files - 1) / COLUMNS ? COLUMNS : 0; break;
	case K_L: by = -4 * COLUMNS; break;
	case K_R: by = 4 * COLUMNS; break;
	case K_CIRCLE:
		ui->mode = EDIT;
		find_choice(ui);
		return DO_NOTHING;
	case K_TRIANGLE:
		ui->oldest_first = !ui->oldest_first;
		ui->down = 0;
		to_cell(ui, 0);
		return DO_LISTS;
	case K_SQUARE:
		ui->favourite[c - CHOICE_FILE] = !ui->favourite[c - CHOICE_FILE];
		return DO_LISTS;
	case K_CROSS:
		if (ui->broken[c]) {
			ui_say(ui, &BAD_PICTURE, "");
			return DO_NOTHING;
		}
		ui->choice = c;
		ui_used(ui, c);
		ui->mode = EDIT;
		find_choice(ui);
		return DO_LISTS;
	default:
		return DO_NOTHING;
	}
	if (by)
		to_cell(ui, ui->cell + by);
	return DO_NOTHING;
}

static void go(Ui *ui, int part) {
	ui->part = part;
	ui->row = 0;
	if (part == P_GUIDE)
		find_choice(ui);
}

static void slide(Ui *ui, int i, int value) { /* value: of 100 */
	value = limit(value, 0, 100);
	if (sliders(ui) == 2 && !i)
		ui->pick[ui->part].hue = value * 359 / 100;
	else
		ui->pick[ui->part].shade = value;
	use_pick(ui);
}
static int slid(const Ui *ui, int i) {
	return sliders(ui) == 2 && !i ? (ui->pick[ui->part].hue * 100 + 358) / 359 : ui->pick[ui->part].shade;
}

static Action from_menu(Ui *ui) {
	ui->above = NOTHING;
	if (ui->item == 0) {
		ui->mode = HELP;
		return DO_REPORT;
	}
	if (ui->item == 1)
		return DO_ORIGINAL;
	ui_say(ui, &ASK_REMOVE, "");
	return DO_NOTHING;
}

static Action save(Ui *ui) {
	if (ui->broken[ui->choice]) {
		ui_say(ui, &BAD_PICTURE, "");
		return DO_NOTHING;
	}
	return DO_SAVE;
}

static void scroll_log(Ui *ui, int by) {
	int lines = 0;
	for (const char *s = ui->report; *s; s++)
		lines += *s == '\n';
	ui->line = limit(ui->line + by, 0, lines > 8 ? lines - 8 : 0);
}

Action ui_key(Ui *ui, Key k) {
	if (ui->above == BUSY)
		return DO_NOTHING;
	if (ui->above == ALERT) {
		if (k != K_CROSS && k != K_CIRCLE)
			return DO_NOTHING;
		ui->above = NOTHING;
		return k == K_CROSS ? ui->words->ok_does : ui->words->other ? ui->words->other_does : DO_NOTHING;
	}
	if (ui->above == MENU) {
		if (k == K_UP || k == K_DOWN)
			ui->item = limit(ui->item + (k == K_UP ? -1 : 1), 0, 2);
		if (k == K_CIRCLE || k == K_START)
			ui->above = NOTHING;
		return k == K_CROSS ? from_menu(ui) : DO_NOTHING;
	}
	switch (ui->mode) {
	case THEMED:
		if (k == K_LEFT || k == K_L)
			move_card(ui, -1);
		if (k == K_RIGHT || k == K_R)
			move_card(ui, 1);
		if (k == K_START) {
			ui->above = MENU;
			ui->item = 0;
		}
		if (k == K_CROSS || k == K_SQUARE) {
			take_card(ui);
			if (k == K_CROSS)
				return save(ui);
			find_picks(ui);
			go(ui, 0);
			ui->mode = EDIT;
		}
		return DO_NOTHING;
	case EDIT: {
		int by = k == K_LEFT ? -1 : k == K_RIGHT ? 1 : 0;
		if (k == K_L || k == K_R)
			go(ui, (ui->part + (k == K_R ? 1 : PARTS - 1)) % PARTS);
		if (k == K_CIRCLE) {
			take_back(ui);
			ui->mode = THEMED;
		}
		if (k == K_CROSS)
			return save(ui);
		if (ui->part == P_GUIDE) {
			if (by)
				step_choice(ui, by);
			if (k == K_SQUARE)
				open_grid(ui);
			return DO_NOTHING;
		}
		if (k == K_UP || k == K_DOWN)
			ui->row = limit(ui->row + (k == K_DOWN ? 1 : -1), 0, sliders(ui));
		if (by && !ui->row)
			pick(ui, ui->pick[ui->part].swatch + by);
		else if (by)
			slide(ui, ui->row - 1, slid(ui, ui->row - 1) + 2 * by);
		return DO_NOTHING;
	}
	case GRID:
		return grid_key(ui, k);
	case HELP:
		if (k == K_CIRCLE)
			ui->mode = THEMED;
		if (k == K_SQUARE) {
			ui->mode = LOG;
			ui->line = 0;
		}
		return DO_NOTHING;
	case LOG:
		if (k == K_CIRCLE)
			ui->mode = HELP;
		if (k == K_UP || k == K_DOWN)
			scroll_log(ui, k == K_DOWN ? 8 : -8);
	}
	return DO_NOTHING;
}

static Action tap(Ui *ui, int x, int y) {
	Button b[BUTTONS_MOST];
	int n = buttons(ui, b);
	for (int i = 0; i < n; i++)
		if (inside(b[i].at, x, y, 6))
			return ui_key(ui, b[i].key);
	if (ui->above == MENU) {
		if (!inside(MENU_BOX, x, y, 0)) {
			ui->above = NOTHING;
			return DO_NOTHING;
		}
		ui->item = limit((y - menu_y(0)) / 52, 0, 2);
		return from_menu(ui);
	}
	if (ui->above != NOTHING)
		return DO_NOTHING;
	if (ui->mode == THEMED && y > 36 && y < 366) {
		if (x < 150 || x > 810)
			move_card(ui, x < 150 ? -1 : 1);
		else if (x >= 190 && x < 770)
			return ui_key(ui, K_SQUARE);
	} else if (ui->mode == GRID && y >= GRID_TOP) {
		for (int i = 0; i < ui->files; i++)
			if (inside(cell_box(ui, i), x, y, 4)) {
				if (i == ui->cell) /* once to mark it, once more to take it */
					return grid_key(ui, K_CROSS);
				to_cell(ui, i);
				break;
			}
	} else if (ui->mode == EDIT && y >= SHEET.y) {
		for (int i = 0; i < 2; i++)
			if (inside(LR[i], x, y, 12) && y < 416)
				return ui_key(ui, i ? K_R : K_L);
		if (ui->part == P_GUIDE) {
			int list[ROW_MOST], count = short_row(ui, list);
			for (int i = 0; i < count; i++)
				if (inside(tile_box(ui, i), x, y, 6)) {
					if (list[i] == ALL) {
						open_grid(ui);
						break;
					}
					ui->choice = list[i];
					find_choice(ui);
					break;
				}
		} else {
			for (int i = 0; i < SWATCHES; i++)
				if (inside(swatch_box(i), x, y, 9)) {
					ui->row = 0;
					pick(ui, i);
					break;
				}
		}
	} else if (ui->mode == EDIT) {
		static const int FIRST[PARTS] = {P_GUIDE, VC_BATTERY, VC_ICONS, VC_BAR, VC_SETTINGS};
		for (int i = 0; i < PARTS; i++)
			if (inside(PART_AT[FIRST[i]], x, y, 0)) {
				go(ui, FIRST[i]);
				break;
			}
	}
	return DO_NOTHING;
}

Action ui_touch(Ui *ui, Finger f, int x, int y) {
	int dx = x - ui->touch_x, dy = y - ui->touch_y;
	if (f == DOWN) {
		ui->touch_x = x;
		ui->touch_y = y;
		ui->scroll_from = ui->mode == GRID ? ui->down : ui->scroll;
		ui->down_then = ui->down;
		ui->finger = 1;
		ui->stopped = ui->speed != 0; /* a touch stops it; that is no tap */
		ui->speed = 0;
		ui->slider = -1;
		for (int i = 0; ui->mode == EDIT && !ui->above && i < sliders(ui); i++)
			if (inside(slider_box(ui, i), x, y, 11))
				ui->slider = i;
	}
	if (ui->slider >= 0) {
		if (ui->mode == EDIT && !ui->above && ui->slider < sliders(ui)) {
			Box s = slider_box(ui, ui->slider);
			ui->row = ui->slider + 1;
			slide(ui, ui->slider, (x - s.x - 23) * 100 / (s.w - 46));
		}
		if (f == UP)
			ui->slider = -1;
		return DO_NOTHING;
	}
	if (f == MOVE && ui->mode == EDIT && ui->part == P_GUIDE && !ui->above && ui->touch_y >= 416 && abs(dx) > 14)
		scroll_to(ui, ui->scroll_from - dx);
	if (f == MOVE && ui->mode == GRID && !ui->above && ui->touch_y >= GRID_TOP && (abs(dy) > 14 || ui->down != ui->scroll_from))
		glide_to(ui, ui->scroll_from - dy);
	if (f != UP)
		return DO_NOTHING;
	ui->finger = 0;
	if (ui->stopped)
		return DO_NOTHING;
	if (abs(dx) <= 14 && abs(dy) <= 14)
		return tap(ui, ui->touch_x, ui->touch_y);
	if (ui->mode == THEMED && !ui->above && abs(dx) > 50 && abs(dx) > abs(dy))
		move_card(ui, dx > 0 ? -1 : 1);
	if (ui->mode == LOG && abs(dy) > 30)
		scroll_log(ui, dy > 0 ? -8 : 8);
	return DO_NOTHING;
}

/* The pictures follow the finger, and glide on when it lets go. */
static int tick_grid(Ui *ui, int ms) {
	if (ui->finger) {
		ui->speed = (ui->speed + (ui->down - ui->down_then) * 1000 / ms) / 2;
		ui->down_then = ui->down;
		return 0;
	}
	if (abs(ui->speed) < 60) {
		ui->speed = 0;
		return 0;
	}
	int was = ui->down;
	glide_to(ui, was + ui->speed * ms / 1000);
	ui->speed -= ui->speed * ms / 500;
	if (ui->down == was)
		ui->speed = 0;
	return 1;
}

int ui_tick(Ui *ui, int ms) {
	if (ui->mode == GRID)
		return tick_grid(ui, ms);
	ms = ms > 60 ? 60 : ms; /* with slow frames, still a slide and not a jump */
	int target = ui->card * 256, left = target - ui->pos, step = left * ms / 90;
	if (!left)
		return 0;
	if (!step)
		step = left > 0 ? 1 : -1;
	ui->pos = abs(step) >= abs(left) || abs(left) < 4 ? target : ui->pos + step;
	return 1;
}

int ui_shows(const Ui *ui, int choice) {
	int list[ROW_MOST], n = short_row(ui, list);
	if (choice == ui->choice || choice == ui->saved.choice)
		return 1;
	for (int i = 0; i < n; i++)
		if (list[i] == choice)
			return 1;
	if (ui->mode != GRID || choice < CHOICE_FILE)
		return 0;
	int i = choice - CHOICE_FILE;
	int y = cell_box(ui, ui->oldest_first ? ui->files - 1 - i : i).y;
	return y > GRID_TOP - THUMB && y < SCREEN_H;
}

static int wanted(const Ui *ui, int c) { return c >= CHOICE_OURS && !ui->thumb[c] && !ui->broken[c]; }

int ui_wants(const Ui *ui) {
	if (wanted(ui, ui->choice))
		return ui->choice;
	if (ui->mode == EDIT && ui->part == P_GUIDE) {
		int list[ROW_MOST], n = short_row(ui, list);
		for (int i = 0; i < n; i++) {
			int x = tile_box(ui, i).x;
			if (x > 24 - TILE && x < 936 && wanted(ui, list[i]))
				return list[i];
		}
	}
	if (ui->mode == GRID)
		for (int i = ui->down / CELL_STEP * COLUMNS; i < ui->files && cell_box(ui, i).y < SCREEN_H; i++)
			if (wanted(ui, cell_choice(ui, i)))
				return cell_choice(ui, i);
	return -1;
}

/* ---- drawing ---- */

static void guide(const Ui *ui, int choice, Box b) {
	if (choice != CHOICE_SONY && ui->thumb[choice] && !ui->broken[choice]) {
		image(ui->thumb[choice], THUMB, THUMB, b, 0, CLEARLY);
		return;
	}
	round_box((Box){b.x + b.w / 10, b.y + b.h / 10, b.w * 8 / 10, b.h * 8 / 10}, b.w / 6, 0xF26A35, 0xDE5222, 256);
	icon(I_BOOK, b.x + b.w / 4, b.y + b.h / 4, b.w / 2, 3, WHITE);
}

/* Settings' page on the home screen, roughly, as it will be. wide: as large as the screen. */
static void vita(const Ui *ui, const Look *l, int wide) {
	static uint32_t cell[VC_CELL_W * VC_CELL_H];
	uint32_t c[VC_PARTS];
	const int top = wide ? 36 : 54, left = wide ? 90 : 140, side = wide ? 104 : 126, low = wide ? 240 : 306;
	for (int i = 0; i < VC_PARTS; i++)
		c[i] = l->on[i] ? l->colour[i] : ORIGINAL[i];
	fill((Box){0, 0, SCREEN_W, SCREEN_H}, 0xE4E0EA);
	fill((Box){0, 0, SCREEN_W, 40}, c[VC_BAR]);
	icon(I_WIFI, 18, 6, 28, 2.8f, c[VC_ICONS]);
	text(LABEL, 744, 7, c[VC_ICONS], "7:00 PM");
	text(LABEL, 836, 7, c[VC_ICONS], "65%");
	picture_battery((unsigned char *)cell, c[VC_BATTERY], 3);
	image(cell, VC_CELL_W, VC_CELL_H, (Box){893, 6, VC_CELL_W, VC_CELL_H}, 0, CLEARLY);
	page(wide ? (Box){0, 40, SCREEN_W, SCREEN_H - 40} : (Box){56, 62, SCREEN_W - 112, SCREEN_H - 62}, wide ? 0 : 12, c[VC_SETTINGS]);
	int y = (wide ? 40 : 62) + top;
	round_box((Box){350, y, 260, 146}, 14, WHITE, WHITE, 44);
	ring((Box){350, y, 260, 146}, 14, 3, WHITE, 210);
	round_box((Box){422, y + 96, 116, 34}, 7, 0x1E96D8, 0x1E96D8, 256);
	text(LABEL, 480 - text_width(LABEL, "Start", 5) / 2, y + 100, WHITE, "Start");
	guide(ui, ui->choice, (Box){left, low, side, side});
	text(SUB, left + side + 20, low + side / 2 - 15, WHITE, "User's Guide");
}

/* The themes as small pictures, kept until something in them changes. */
#define CARD_W 580
#define CARD_H 329
static struct { uint32_t *px; Look look; const uint32_t *guide; int choice, used; } kept[THEMES + 1];

static int is_kept(const Ui *ui, int card) {
	Look l = card_look(ui, card);
	return kept[card].used && same_look(&kept[card].look, &l) && kept[card].guide == ui->thumb[ui->choice] && kept[card].choice == ui->choice;
}

static uint32_t *card_picture(const Ui *ui, int card) {
	static uint32_t *large;
	Look l = card_look(ui, card);
	const uint32_t *thumb = ui->thumb[ui->choice];
	if (!kept[card].px)
		kept[card].px = malloc(CARD_W * CARD_H * 4);
	if (!large)
		large = malloc(SCREEN_W * SCREEN_H * 4);
	if (!kept[card].px || !large)
		return NULL;
	if (is_kept(ui, card))
		return kept[card].px;
	kept[card].used = 1;
	kept[card].look = l;
	kept[card].guide = thumb;
	kept[card].choice = ui->choice;
	draw_to((Canvas){large, SCREEN_W, SCREEN_H});
	vita(ui, &l, 0);
	shrink(kept[card].px, CARD_W, CARD_H, large, SCREEN_W, SCREEN_H);
	return kept[card].px;
}

int ui_idle(const Ui *ui) {
	for (int i = 0; ui->mode == THEMED && i < cards(ui); i++)
		if (!is_kept(ui, i))
			return card_picture(ui, i) != NULL;
	return 0;
}

/* A soft backdrop in a theme's colours. */
static void backdrop_of(const Look *l, uint32_t to[WASH_H][WASH_W]) {
	uint32_t base = l->on[VC_SETTINGS] ? l->colour[VC_SETTINGS] : ORIGINAL[VC_SETTINGS], turned;
	/* Its neighbour on the colour wheel, for depth: red and green swapped a little towards blue. */
	turned = mix(base, (base & 0xFF) << 16 | (base >> 9 & 0x7F) << 8 | 0xD0, 90);
	for (int y = 0; y < WASH_H; y++)
		for (int x = 0; x < WASH_W; x++) {
			int a = 190 - ((x - 7) * (x - 7) * 3 + (y - 3) * (y - 3) * 5) * 190 / 400;
			int b = 256 - ((x - 28) * (x - 28) * 2 + (y - 17) * (y - 17) * 4) * 256 / 420;
			uint32_t c = mix(base, 0x201020, 26);
			c = mix(c, mix(base, WHITE, 120), limit(a, 0, 190));
			to[y][x] = mix(c, mix(turned, 0x180828, 50), limit(b, 0, 256));
		}
}

static void backdrop(const Ui *ui, int dark) { /* of 256 */
	uint32_t a[WASH_H][WASH_W], b[WASH_H][WASH_W];
	int from = limit(ui->pos / 256, 0, cards(ui) - 1), t = ui->pos & 255;
	Look l = card_look(ui, from);
	backdrop_of(&l, a);
	if (t && from + 1 < cards(ui)) {
		l = card_look(ui, from + 1);
		backdrop_of(&l, b);
		for (int y = 0; y < WASH_H; y++)
			for (int x = 0; x < WASH_W; x++)
				a[y][x] = mix(a[y][x], b[y][x], t);
	}
	for (int y = 0; y < WASH_H; y++)
		for (int x = 0; x < WASH_W; x++)
			a[y][x] = mix(a[y][x], 0x180412, dark);
	wash((const uint32_t(*)[WASH_W])a);
}

static void middle(int font, int y, uint32_t rgb, const char *s) { text(font, (SCREEN_W - text_width(font, s, 999)) / 2, y, rgb, s); }

static void themes(const Ui *ui, uint32_t *px) {
	int n = cards(ui), at = (ui->pos + 128) / 256;
	for (int i = 0; i < n; i++)
		if (abs(i * 256 - ui->pos) < 400)
			card_picture(ui, i);
	draw_to((Canvas){px, SCREEN_W, SCREEN_H});
	backdrop(ui, 0);
	for (int near = 1; near >= 0; near--) /* the one in front last */
		for (int i = 0; i < n; i++) {
			int off = i * 256 - ui->pos, far = limit(abs(off), 0, 256);
			if ((i != at) != near || abs(off) >= 400)
				continue;
			int w = CARD_W - 180 * far / 256, h = w * CARD_H / CARD_W, r = 34 - 8 * far / 256;
			Box b = {480 + off * 572 / 256 - w / 2, 200 + 17 * far / 256 - h / 2, w, h};
			shadow(b, r, 30, 14, 0x200518, 110);
			uint32_t *small = card_picture(ui, i);
			if (small)
				image(small, CARD_W, CARD_H, b, r, ui->pos & 255 ? ROUGHLY : FINELY);
			ring(b, r, 2, WHITE, 150 - 90 * far / 256);
		}
	middle(TITLE, 376, WHITE, card_name(ui, limit(at, 0, n - 1)));
	for (int i = 0; i < n; i++)
		round_box((Box){480 - n * 17 / 2 + i * 17, 434, 8, 8}, 4, WHITE, WHITE, i == at ? 256 : 110);
}

static void choice_ring(Box b, int r) {
	Box o = {b.x - 6, b.y - 6, b.w + 12, b.h + 12};
	round_box(o, r + 6, ACCENT, ACCENT, 256);
	o = (Box){b.x - 3, b.y - 3, b.w + 6, b.h + 6};
	round_box(o, r + 3, WHITE, WHITE, 256);
}

static void badge(Box b, const char *s, uint32_t rgb, uint32_t back, int a) {
	round_box(b, 9, back, back, a);
	text(TINY, b.x + (b.w - text_width(TINY, s, 9)) / 2, b.y + b.h / 2 - 10, rgb, s);
}

static void slider(const Ui *ui, int i) {
	Box b = slider_box(ui, i);
	int hue = sliders(ui) == 2 && !i, s = ui->pick[ui->part].swatch, x = b.x + (b.w - 46) * slid(ui, i) / 100;
	round_box(b, 11, WHITE, WHITE, 256);
	for (int k = 0; k < b.w; k += 2) { /* in strips, each as round as the whole */
		int v = k * 100 / b.w;
		uint32_t c = hue ? of_hue(v * 359 / 100) : shaded(s, ui->pick[ui->part].hue, v);
		draw_within((Box){b.x + k, b.y, 2, b.h});
		round_box(b, 11, c, c, 256);
	}
	draw_within((Box){0, 0, 0, 0});
	ring(b, 11, 1, 0, 34);
	Box knob = {x, b.y - 4, 46, 30};
	shadow(knob, 15, 9, 3, 0, 90);
	round_box(knob, 15, WHITE, WHITE, 256);
	if (ui->row == i + 1)
		ring(knob, 15, 3, ACCENT, 256);
}

static void rainbow(Box b) {
	for (int k = 0; k < b.w; k++) {
		uint32_t c = of_hue(k * 359 / b.w);
		draw_within((Box){b.x + k, b.y, 1, b.h});
		round_box(b, b.w / 2, mix(c, WHITE, 70), c, 256);
	}
	draw_within((Box){0, 0, 0, 0});
}

static void tile(const Ui *ui, int c, Box b, int r) {
	const int mid = b.w / 2;
	round_box(b, r, 0xF8F0FD, 0xEADDF6, 256);
	if (ui->broken[c])
		icon(I_MARK, b.x + mid - 20, b.y + mid - 20, 40, 4, 0x9A86A6);
	else if (ui->thumb[c])
		image(ui->thumb[c], THUMB, THUMB, b, r, CLEARLY);
	else
		icon(I_DOTS, b.x + mid - 15, b.y + mid - 15, 30, 5, 0xB9A6C6);
	if (c >= CHOICE_FILE && ui->favourite[c - CHOICE_FILE]) {
		round_box((Box){b.x + b.w - 30, b.y + b.h - 30, 26, 26}, 13, ACCENT, ACCENT, 256);
		icon(I_HEART, b.x + b.w - 26, b.y + b.h - 26, 18, 4, WHITE);
	}
}

static void grid(const Ui *ui) {
	char many[40];
	text(SUB, 160, 15, WHITE, "All pictures");
	snprintf(many, sizeof(many), "%d of %d", ui->cell + 1, ui->files);
	text(TINY, 160, 44, 0xE8D6E2, many);
	draw_within((Box){0, GRID_TOP, SCREEN_W, SCREEN_H - GRID_TOP});
	for (int i = ui->down / CELL_STEP * COLUMNS; i < ui->files && cell_box(ui, i).y < SCREEN_H; i++) {
		Box b = cell_box(ui, i);
		if (i == ui->cell)
			round_box((Box){b.x - 5, b.y - 5, b.w + 10, b.h + 10}, 23, WHITE, WHITE, 256);
		tile(ui, cell_choice(ui, i), b, 18);
	}
	draw_within((Box){0, 0, 0, 0});
}

static void edit(const Ui *ui) {
	Look l;
	memcpy(l.on, ui->on, sizeof(l.on));
	memcpy(l.colour, ui->colour, sizeof(l.colour));
	vita(ui, &l, 1);
	for (int i = PARTS - 1; i >= 0; i--)
		if (i != ui->part && i != VC_SETTINGS && i != VC_BAR)
			ring(PART_AT[i], i == P_GUIDE ? 30 : 12, 2, i == P_GUIDE ? WHITE : 0x909090, 90);
	Box p = PART_AT[ui->part];
	int r = ui->part == P_GUIDE ? 30 : ui->part == VC_SETTINGS ? 24 : 14;
	ring((Box){p.x - 2, p.y - 2, p.w + 4, p.h + 4}, r + 2, 2, ACCENT, 256);
	ring(p, r, 3, WHITE, 256);

	shadow(SHEET, 40, 36, 10, 0x200518, 110);
	glass(SHEET, 40, 200);
	badge(LR[0], "L", INK, 0, 26);
	badge(LR[1], "R", INK, 0, 26);
	middle(SUB, 381, INK, PART_NAMES[ui->part]);
	if (ui->part == P_GUIDE) {
		draw_within((Box){34, SHEET.y, SHEET.w - 20, SHEET.h});
		int list[ROW_MOST], n = short_row(ui, list);
		for (int i = 0; i < n; i++) {
			Box b = tile_box(ui, i);
			if (b.x > 940 || b.x + b.w < 20)
				continue;
			if (list[i] == ui->choice)
				choice_ring(b, 22);
			if (list[i] == CHOICE_SONY) {
				round_box(b, 22, 0xF26A35, 0xDE5222, 256);
				text(TINY, b.x + (b.w - text_width(TINY, "Original", 8)) / 2, b.y + 34, WHITE, "Original");
			} else if (list[i] == ALL) {
				round_box(b, 22, WHITE, WHITE, 256);
				icon(I_SQUARE, b.x + 32, b.y + 18, 24, 2.6f, INK);
				text(TINY, b.x + (b.w - text_width(TINY, "See all", 7)) / 2, b.y + 50, INK, "See all");
			} else
				tile(ui, list[i], b, 22);
		}
		draw_within((Box){0, 0, 0, 0});
		return;
	}
	for (int i = 0; i < SWATCHES; i++) {
		Box b = swatch_box(i);
		if (i == ui->pick[ui->part].swatch)
			choice_ring(b, b.w / 2);
		if (i == S_OWN) {
			rainbow(b);
		} else if (i == S_ORIGINAL) {
			round_box(b, b.w / 2, 0xFFFFFF, 0xEFE8F2, 256);
			icon(I_UNDO, b.x + 9, b.y + 8, 24, 2.6f, GREY);
		} else
			round_box(b, b.w / 2, SWATCH[i], SWATCH[i], 256);
		ring(b, b.w / 2, 1, 0, 34);
	}
	for (int i = 0; i < sliders(ui); i++)
		slider(ui, i);
	if (!ui->on[ui->part])
		middle(BODY, 481, GREY, "The original colour");
}

static void menu(const Ui *ui) {
	static const Icon SIGNS[3] = {I_HELP, I_UNDO, I_BIN};
	shadow(MENU_BOX, 34, 36, 12, 0x200518, 120);
	glass(MENU_BOX, 34, 190);
	round_box((Box){MENU_BOX.x + 10, menu_y(ui->item), MENU_BOX.w - 20, 52}, 24, 0, 0, 20);
	for (int i = 0; i < 3; i++) {
		uint32_t c = i == 2 ? RED : INK;
		icon(SIGNS[i], MENU_BOX.x + 24, menu_y(i) + 13, 26, 2.4f, c);
		text(LABEL, MENU_BOX.x + 66, menu_y(i) + 12, c, MENU_ITEMS[i]);
	}
}

static void dim(int a) { round_box((Box){0, 0, SCREEN_W, SCREEN_H}, 0, 0x180412, 0x180412, a); }

static void alert(const Ui *ui) {
	Box b = alert_box(ui);
	dim(70);
	shadow(b, 40, 40, 16, 0x200518, 130);
	glass(b, 40, 196);
	text(HEAD, b.x + 28, b.y + 28, INK, ui->words->title);
	paragraph(BODY, b.x + 28, b.y + 74, ALERT_IN, GREY, ui->text, 1);
}

static void help(const Ui *ui) {
	int side = ui->code[0] ? qrcodegen_getSize(ui->code) : 0, dot = side ? 524 / (side + 8) : 0, all = (side + 8) * dot;
	if (side) {
		Box b = {SCREEN_W - all - 10, (SCREEN_H - all) / 2, all, all};
		round_box(b, 24, WHITE, WHITE, 256);
		for (int j = 0; j < side; j++)
			for (int i = 0; i < side; i++)
				if (qrcodegen_getModule(ui->code, i, j))
					fill((Box){b.x + (i + 4) * dot, b.y + (j + 4) * dot, dot, dot}, 0);
	}
	const int line = FONTS[BODY].line;
	int y = 24;
	text(SUB, 32, y, WHITE, "If your Vita freezes");
	y += 32;
	y += line * paragraph(BODY, 32, y, 374, 0xF6E6F1, "Hold the power button for 30 seconds, then turn it on. Your colours stay off until you run your hack.", 1);
	y += 18;
	text(SUB, 32, y, WHITE, "Report a problem");
	y += 32;
	y += line * paragraph(BODY, 32, y, 374, 0xF6E6F1,
	                      side ? "Say what happened and add a sharp photo of this code. It holds the log and the names of your plugins. Post it at:"
	                           : "Say what happened and add the log, which is the file below. Post it at:", 1);
	y += line * paragraph(LABEL, 32, y, 374, WHITE, HELP_AT, 1);
	y += 14;
	paragraph(TINY, 32, y, 374, 0xF6E6F1, ui->saved_to, 1);
	text(TINY, 32, 442, 0xF6E6F1, "Version " APP_VERSION);
}

static void reading(const Ui *ui) {
	const Box b = {24, 24, 912, 428};
	const char *s = ui->report;
	glass(b, 34, 200);
	for (int i = 0; i < ui->line && *s; i++) {
		const char *e = strchr(s, '\n');
		s = e ? e + 1 : s + strlen(s);
	}
	draw_within((Box){b.x + 24, b.y, b.w - 48, b.h});
	for (int i = 0; i < 18 && *s; i++) {
		const char *e = strchr(s, '\n');
		text(TINY, b.x + 24, b.y + 14 + i * 22, INK, s);
		s = e ? e + 1 : s + strlen(s);
	}
	draw_within((Box){0, 0, 0, 0});
}

static void button(const Ui *ui, const Button *b) {
	static const uint32_t INKS[] = {INK, WHITE, WHITE, INK, WHITE, WHITE};
	uint32_t ink = INKS[b->kind];
	const int r = b->at.h / 2;
	int sign = b->key == K_CROSS ? I_CROSS : b->key == K_CIRCLE ? I_CIRCLE : b->key == K_SQUARE ? I_SQUARE : b->key == K_TRIANGLE ? I_TRIANGLE : -1;
	int start = b->key == K_START, lead = sign >= 0 ? 30 : start ? 64 : 0;
	if (b->kind == CLEAR) {
		shadow(b->at, r, 18, 7, 0x200518, 70);
		glass(b->at, r, 44);
	} else if (b->kind == SOLID) {
		shadow(b->at, r, 18, 7, 0x200518, 90);
		round_box(b->at, r, WHITE, WHITE, 256);
	} else if (b->kind == FLAT)
		round_box(b->at, r, WHITE, WHITE, 50);
	else if (b->kind == PALE)
		round_box(b->at, r, 0, 0, 26);
	else
		round_box(b->at, r, b->kind == PINK ? ACCENT : RED, b->kind == PINK ? ACCENT : RED, 256);
	if (b->key == K_CROSS && ui->mode == THEMED && !ui->above && in_use(ui, ui->card))
		sign = I_CHECK;
	int x = b->at.x + (b->at.w - lead - text_width(LABEL, b->label, 99)) / 2, y = b->at.y + r;
	if (sign >= 0)
		icon((Icon)sign, x, y - 11, 22, 2.6f, ink);
	if (start)
		badge((Box){x, y - 12, 56, 24}, "START", ink, WHITE, 60);
	text(LABEL, x + lead, y - 14, ink, b->label);
}

void ui_draw(Ui *ui, uint32_t *px) {
	Button b[BUTTONS_MOST];
	Above above = ui->above;
	draw_to((Canvas){px, SCREEN_W, SCREEN_H});
	if (ui->mode == THEMED)
		themes(ui, px);
	else if (ui->mode == EDIT)
		edit(ui);
	else {
		backdrop(ui, ui->mode == HELP ? 60 : ui->mode == GRID ? 110 : 0);
		if (ui->mode == GRID)
			grid(ui);
		else if (ui->mode == HELP)
			help(ui);
		else
			reading(ui);
	}
	if (above == NOTHING || above == MENU) {
		int n = buttons(ui, b);
		for (int i = 0; i < n; i++)
			if (above == NOTHING || i < n - 1)
				button(ui, &b[i]);
	}
	if (above == MENU)
		menu(ui);
	if (above == ALERT) {
		alert(ui);
		int n = buttons(ui, b);
		for (int i = 0; i < n; i++)
			button(ui, &b[i]);
	}
	if (above == BUSY) {
		Box a = {380, 236, 200, 64};
		dim(70);
		shadow(a, 32, 30, 10, 0x200518, 120);
		glass(a, 32, 196);
		middle(LABEL, 254, INK, "One moment...");
	}
}
