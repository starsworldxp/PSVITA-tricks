#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../third_party/qrcodegen.h"
#include "draw.h"
#include "gpu.h"
#include "picture.h"

#define INK 0x1C1017
#define GREY 0x4A3843
#define ACCENT 0xE62E98
#define RED 0xD9203F
#define WHITE 0xFFFFFF

static const char *const PART_NAMES[PARTS] = {"Page", "Clock", "Top bar", "Battery", "Picture"};

/* In their order on the screen. Each: the page, a darker clock, a pale top bar and the battery, all of one colour. */
static const struct { const char *name; uint32_t colour[VC_PARTS]; } THEME[THEMES] = {
	{"Blossom", {0xE647B6, 0xC2208F, 0xF6D3F2, 0xE538B1}},
	{"Mint", {0x1FAF8B, 0x0B6B54, 0xCFF3E7, 0x1FAF8B}},
	{"Aqua", {0x22B8D6, 0x08667A, 0xD5F5FB, 0x22B8D6}},
	{"Sky", {0x2F95F0, 0x0A5AA8, 0xD6ECFF, 0x2F95F0}},
	{"Midnight", {0x3F49C8, 0x252C8A, 0xD9DCFF, 0x3F49C8}},
	{"Lavender", {0x8E62E0, 0x5A2FB0, 0xE6DAFF, 0x8E5BE8}},
	{"Berry", {0x9E2A5E, 0x7A1C46, 0xF7D9E6, 0x9E2A5E}},
	{"Gold", {0xB7A871, 0x5F552E, 0xF0E9CF, 0xB7A871}},
	{"Sand", {0xCEC4A0, 0x6E6445, 0xF6F1E1, 0xC2B58A}},
	{"Frost", {0xD6E2EC, 0x4A6076, 0xF4F8FC, 0x9DB8CF}},
	{"Graphite", {0x4A4A52, 0x2C2C30, 0xE3E3E8, 0x6A6A74}},
};
static const uint32_t ORIGINAL[VC_PARTS] = {0x6FA800, 0xF6F6F6, 0x30323A, 0x7DB81E};

enum { S_ORIGINAL, S_WHITE = 13, S_BLACK, S_OWN };
/* The themes' pages in the same order (black is near enough to Graphite), then a red, a yellow, white and black. */
static const uint32_t SWATCH[SWATCHES] = {0, 0xE647B6, 0x1FAF8B, 0x22B8D6, 0x2F95F0, 0x3F49C8, 0x8E62E0, 0x9E2A5E, 0xB7A871, 0xCEC4A0, 0xD6E2EC,
	0xFF4D57, 0xFFCC1F, 0xFFFFFF, 0x1C1C1E, 0};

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

/* The row: the themes they kept, then what is saved if it is none of those or ours, then ours. */
static int kept_like(const Ui *ui, const Look *l, int choice) {
	for (int i = 0; i < ui->mines; i++)
		if (same_look(&ui->mine[i].look, l) && ui->mine[i].choice == choice)
			return i;
	return -1;
}
static int own_card(const Ui *ui) { return saved_theme(ui) == THEMES && kept_like(ui, &ui->saved.look, ui->saved.choice) < 0; }
static int before(const Ui *ui) { return ui->mines + own_card(ui); } /* the first of ours */
static int cards(const Ui *ui) { return before(ui) + THEMES; }
static Look card_look(const Ui *ui, int card) {
	return card < ui->mines ? ui->mine[card].look : card < before(ui) ? ui->saved.look : theme_look(card - before(ui));
}
static int card_choice(const Ui *ui, int card) { return card < ui->mines ? ui->mine[card].choice : ui->saved.choice; }
static const char *card_name(const Ui *ui, int card) {
	static const char *const MY[MINE] = {"My theme 1", "My theme 2", "My theme 3"};
	return card < ui->mines ? MY[card] : card < before(ui) ? "Your colors" : THEME[card - before(ui)].name;
}
static int saved_card(const Ui *ui) {
	int t = saved_theme(ui), k = t < 0 ? -1 : kept_like(ui, &ui->saved.look, ui->saved.choice);
	return t < 0 ? -1 : k >= 0 ? k : t == THEMES ? ui->mines : before(ui) + t;
}
static int in_use(const Ui *ui, int card) { return ui->installed && card == saved_card(ui); }

static void take_card(Ui *ui) {
	Look l = card_look(ui, ui->card);
	memcpy(ui->on, l.on, sizeof(ui->on));
	memcpy(ui->colour, l.colour, sizeof(ui->colour));
	ui->choice = card_choice(ui, ui->card);
}

static void keep_theme(Ui *ui) {
	Look l;
	memcpy(l.on, ui->on, sizeof(l.on));
	memcpy(l.colour, ui->colour, sizeof(l.colour));
	if (kept_like(ui, &l, ui->choice) >= 0)
		ui_say(ui, &ALREADY_KEPT, "");
	else if (ui->mines == MINE)
		ui_say(ui, &NO_ROOM, "");
	else {
		ui->mine[ui->mines].look = l;
		ui->mine[ui->mines++].choice = ui->choice;
		ui_say(ui, &KEPT_THEME, "");
	}
}

void ui_forget(Ui *ui) {
	if (ui->card >= ui->mines)
		return;
	for (int i = ui->card; i + 1 < ui->mines; i++)
		ui->mine[i] = ui->mine[i + 1];
	ui->mines--;
	ui->card = ui->card < cards(ui) ? ui->card : cards(ui) - 1;
	ui->pos = ui->card * 256;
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
	int c = saved_card(ui);
	ui->mode = THEMED;
	ui->card = c < 0 ? ui->mines : c; /* nothing in use: the first of ours */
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
	ui->reports++;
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
/* The short row of pictures: Sony's, the way to all of theirs, ours, favourites, then the last ones used. */
#define ALL (-1)
static int short_row(const Ui *ui, int *list) {
	int n = 0, hearts = 0;
	list[n++] = CHOICE_SONY;
	if (ui->files)
		list[n++] = ALL;
	for (int c = CHOICE_OURS; c < CHOICE_FILE; c++)
		list[n++] = c;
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
#define ROW_MOST (2 + OURS + SHORTCUTS + RECENTS)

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
static const char *const MENU_ITEMS[3] = {"Help", "Original colors", "Remove Vita Colors"};

#define ALERT_W 440
#define ALERT_IN (ALERT_W - 56)
int ui_alert_lines(const Ui *ui) { return paragraph(BODY, 0, 0, ALERT_IN, 0, ui->text, 0); }
static Box alert_box(const Ui *ui) {
	int h = 30 + 36 + 8 + ui_alert_lines(ui) * 26 + 24 + 56 + 28;
	return (Box){(SCREEN_W - ALERT_W) / 2, (SCREEN_H - h) / 2 - 16, ALERT_W, h};
}

#define BUTTONS_MOST 4
static int mode_buttons(const Ui *ui, Button *b);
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
	return mode_buttons(ui, b);
}

static int mode_buttons(const Ui *ui, Button *b) {
	int n = 0;
	if (ui->mode == THEMED) {
		b[n++] = (Button){{258, 464, 212, 56}, K_CROSS, in_use(ui, ui->card) ? "In use" : "Use theme", SOLID};
		b[n++] = (Button){{484, 464, 212, 56}, K_SQUARE, "Customize", CLEAR};
		b[n++] = (Button){{782, 464, 154, 56}, K_START, "Menu", CLEAR};
		if (ui->card < ui->mines)
			b[n++] = (Button){{24, 464, 184, 56}, K_TRIANGLE, "Remove", CLEAR};
	} else if (ui->mode == EDIT) {
		b[n++] = (Button){{24, 58, 142, 50}, K_CIRCLE, "Cancel", CLEAR};
		b[n++] = (Button){{806, 58, 130, 50}, K_CROSS, "Done", SOLID};
		b[n++] = (Button){{630, 58, 164, 50}, K_TRIANGLE, "Shuffle", CLEAR};
		b[n++] = (Button){{178, 58, 160, 50}, K_START, "Keep", CLEAR};
	} else if (ui->mode == GRID) {
		b[n++] = (Button){{24, 17, 118, 50}, K_CIRCLE, "Back", FLAT};
		b[n++] = (Button){{398, 17, 196, 50}, K_TRIANGLE, ui->oldest_first ? "Oldest first" : "Newest first", FLAT};
		b[n++] = (Button){{604, 17, 184, 50}, K_SQUARE, ui->favourite[cell_choice(ui, ui->cell) - CHOICE_FILE] ? "Unfavorite" : "Favorite", FLAT};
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

/* A new matching look: a bright page, a darker clock and a pale top bar in one colour.
 * Each press moves far round the wheel, so the next one is never much like the last. */
static void shuffle(Ui *ui) {
	static const int SHADE[VC_PARTS] = {50, 68, 12, 55};
	int hue = (ui->pick[VC_SETTINGS].hue + 137) % 360;
	for (int p = 0; p < VC_PARTS; p++) {
		ui->pick[p].swatch = S_OWN;
		ui->pick[p].hue = hue;
		ui->pick[p].shade = SHADE[p];
		ui->on[p] = 1;
		ui->colour[p] = shaded(S_OWN, hue, SHADE[p]);
	}
	ui->row = 0;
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
		if (k == K_TRIANGLE && ui->card < ui->mines)
			ui_say(ui, &ASK_FORGET, "");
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
		if (k == K_TRIANGLE)
			shuffle(ui);
		if (k == K_START) {
			int had = ui->mines;
			keep_theme(ui);
			return ui->mines > had ? DO_LISTS : DO_NOTHING;
		}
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
				if (inside(swatch_box(i), x, y, 6)) {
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
	ms = ms > 40 ? 40 : ms; /* with slow frames, still a slide and not a jump */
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
	for (int i = 0; i < ui->mines; i++)
		if (ui->mine[i].choice == choice)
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
	for (int i = 0; i < ui->mines; i++)
		if (wanted(ui, ui->mine[i].choice))
			return ui->mine[i].choice;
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

/* Everything is painted once, in pieces, and kept by the graphics chip (gpu.h),
 * which puts them together for each frame. */

static void guide(const Ui *ui, int choice, Box b) {
	if (choice != CHOICE_SONY && ui->thumb[choice] && !ui->broken[choice]) {
		if (choice < CHOICE_FILE) /* ours, smaller, as on the Vita's page */
			b = (Box){b.x + b.w * 15 / 100, b.y + b.h * 15 / 100, b.w * 70 / 100, b.h * 70 / 100};
		image(ui->thumb[choice], THUMB, THUMB, b, 0, CLEARLY);
		return;
	}
	round_box((Box){b.x + b.w / 10, b.y + b.h / 10, b.w * 8 / 10, b.h * 8 / 10}, b.w / 6, 0xF26A35, 0xDE5222, 256);
	icon(I_BOOK, b.x + b.w / 4, b.y + b.h / 4, b.w / 2, 3, WHITE);
}

/* How bright it looks, of 255. */
static int bright(uint32_t c) { return (int)((c >> 16 & 0xFF) * 77 + (c >> 8 & 0xFF) * 150 + (c & 0xFF) * 29) >> 8; }
/* So pale that white words on it can hardly be read. */
static int pale(uint32_t c) { return bright(c) > 180; }

static uint32_t shown_colour(const Ui *ui, int part) { return ui->on[part] ? ui->colour[part] : ORIGINAL[part]; }

/* The Vita writes it in white, on a page with more shade in it than ours: on a pale one, dark here. */
static void guide_words(int x, int y, int dark) { text(SUB, x, y, dark ? 0x4C5864 : WHITE, "User's Guide"); }

static void gate(int y) {
	round_box((Box){350, y, 260, 146}, 14, WHITE, WHITE, 44);
	ring((Box){350, y, 260, 146}, 14, 3, WHITE, 210);
	round_box((Box){422, y + 96, 116, 34}, 7, 0x1E96D8, 0x1E96D8, 256);
	text(LABEL, 480 - text_width(LABEL, "Start", 5) / 2, y + 100, WHITE, "Start");
}

/* Settings' page on the home screen, roughly, as a theme makes it. */
static void vita(const Ui *ui, const Look *l, int choice) {
	static uint32_t cell[VC_CELL_W * VC_CELL_H];
	uint32_t c[VC_PARTS];
	for (int i = 0; i < VC_PARTS; i++)
		c[i] = l->on[i] ? l->colour[i] : ORIGINAL[i];
	fill((Box){0, 0, SCREEN_W, SCREEN_H}, 0xE4E0EA);
	fill((Box){0, 0, SCREEN_W, 40}, c[VC_BAR]);
	icon(I_WIFI, 18, 6, 28, 2.8f, c[VC_ICONS]);
	text(LABEL, 744, 7, c[VC_ICONS], "7:00 PM");
	text(LABEL, 836, 7, c[VC_ICONS], "65%");
	picture_battery((unsigned char *)cell, c[VC_BATTERY], 3);
	image(cell, VC_CELL_W, VC_CELL_H, (Box){893, 6, VC_CELL_W, VC_CELL_H}, 0, CLEARLY);
	page((Box){56, 62, SCREEN_W - 112, SCREEN_H - 62}, 12, c[VC_SETTINGS]);
	gate(116);
	guide(ui, choice, (Box){140, 306, 126, 126});
	guide_words(286, 354, pale(c[VC_SETTINGS]));
}

/* ---- pieces ---- */

/* Whatever can be drawn can become a see-through piece: drawn on black and on white,
 * the difference tells how clear each dot is. */
typedef void (*Paint)(const Ui *ui, const int *a);
static uint32_t under; /* black or white, while that is done */
static uint32_t *canvas[2];

static int canvases(void) {
	for (int i = 0; i < 2; i++)
		if (!canvas[i] && !(canvas[i] = malloc(SCREEN_W * SCREEN_H * 4)))
			return 0;
	return 1;
}

static void cut(const Ui *ui, Layer *l, int lx, int ly, Box at, Paint paint, const int *a) {
	static uint32_t whole[256]; /* 65536 * 255 / i: no dividing per dot */
	for (int i = 1; !whole[255] && i < 256; i++)
		whole[i] = 65536u * 255 / (unsigned)i;
	for (int i = 0; i < 2; i++) {
		under = i ? WHITE : 0;
		draw_to((Canvas){canvas[i], SCREEN_W, SCREEN_H});
		int x = limit(at.x - 24, 0, SCREEN_W), y = limit(at.y - 24, 0, SCREEN_H);
		draw_within((Box){0, 0, 0, 0});
		fill((Box){x, y, limit(at.x + at.w + 24, 0, SCREEN_W) - x, limit(at.y + at.h + 24, 0, SCREEN_H) - y}, under);
		draw_within(at);
		paint(ui, a);
	}
	for (int y = at.y; y < at.y + at.h; y++) {
		uint32_t *b = canvas[0] + y * SCREEN_W, *w = canvas[1] + y * SCREEN_W;
		for (int x = at.x; x < at.x + at.w; x++) {
			int solid = 255 - (int)(w[x] >> 8 & 255) + (int)(b[x] >> 8 & 255);
			if (solid >= 255)
				continue;
			uint32_t p = b[x], k = whole[solid > 0 ? solid : 0], c[3];
			for (int i = 0; i < 3; i++) {
				c[i] = (p >> 8 * i & 255) * k >> 16;
				c[i] = c[i] > 255 ? 255 : c[i];
			}
			b[x] = (uint32_t)(solid > 0 ? solid : 0) << 24 | c[2] << 16 | c[1] << 8 | c[0];
		}
	}
	layer_put(l, lx, ly, at.w, at.h, canvas[0] + at.y * SCREEN_W + at.x, SCREEN_W);
}

/* A piece is known by what paints it and which one of those it is (a[0]); it is
 * painted again only when the rest of a changes. */
#define ABOUT 7
typedef struct { Paint paint; int a[ABOUT]; Box at; Layer *l; unsigned used; } Piece;
static Piece pieces[80];
static unsigned frame = 1;
static int painted; /* since ui_idle asked */

static const Piece *piece(const Ui *ui, Paint paint, Box at, const int *about) {
	int a[ABOUT] = {0};
	Piece *p = NULL, *old = &pieces[0];
	if (about)
		memcpy(a, about, sizeof(a));
	for (unsigned i = 0; i < sizeof(pieces) / sizeof(pieces[0]) && !p; i++) {
		if (pieces[i].paint == paint && pieces[i].a[0] == a[0])
			p = &pieces[i];
		if (pieces[i].used < old->used)
			old = &pieces[i];
	}
	if (p && !memcmp(p->a, a, sizeof(a))) {
		p->used = frame;
		return p->l ? p : NULL;
	}
	p = p ? p : old;
	if (!p->l || p->at.w != at.w || p->at.h != at.h) {
		layer_free(p->l);
		p->l = layer_new(at.w, at.h);
	}
	p->paint = paint;
	p->at = at;
	p->used = frame;
	memcpy(p->a, a, sizeof(a));
	if (!p->l || !canvases())
		return NULL;
	cut(ui, p->l, 0, 0, at, paint, a);
	painted = 1;
	return p;
}

static uint32_t faded(int a) { return (uint32_t)limit(a, 0, 255) << 24 | 0xFFFFFF; }
static uint32_t solid(uint32_t rgb) { return 0xFF000000u | (rgb & 0xFF) << 16 | (rgb & 0xFF00) | (rgb >> 16 & 0xFF); }

/* Moved by x, y from where it was painted. */
static void put(const Piece *p, float x, float y, uint32_t tint) {
	if (p && tint >> 24)
		layer_draw(p->l, (Place){0, 0, (float)p->at.w, (float)p->at.h}, (Place){(float)p->at.x + x, (float)p->at.y + y, (float)p->at.w, (float)p->at.h}, tint);
}

/* Goes most of the way at once and the rest more slowly; whether it is still on its way. */
static int ease(float *v, float to, int ms) {
	float left = to - *v, part = (float)ms / 70;
	if (left < 0.4f && left > -0.4f) {
		*v = to;
		return 0;
	}
	*v += left * (part > 1 ? 1 : part);
	return 1;
}

/* ---- choosing a theme ---- */

/* The themes as small pictures with their shadows. */
#define CARD_W 580
#define CARD_H 329
#define EDGE 44 /* room for the shadow */
static const Box CARD = {190, 60, CARD_W, CARD_H};
static struct { Layer *l; Look look; const uint32_t *guide; int choice, used; } kept[THEMES + 1 + MINE];
static uint32_t *card_px;

static void paint_card(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	shadow(CARD, 34, 30, 14, 0x200518, 110);
	image(card_px, CARD_W, CARD_H, CARD, 34, FINELY);
	ring(CARD, 34, 2, WHITE, 150);
}

static int is_kept(const Ui *ui, int card) {
	Look l = card_look(ui, card);
	return kept[card].used && same_look(&kept[card].look, &l) && kept[card].guide == ui->thumb[card_choice(ui, card)] && kept[card].choice == card_choice(ui, card);
}

static const Layer *card_layer(const Ui *ui, int card) {
	if (is_kept(ui, card))
		return kept[card].l;
	if (!kept[card].l)
		kept[card].l = layer_new(CARD_W + 2 * EDGE, CARD_H + 2 * EDGE);
	if (!card_px)
		card_px = malloc(CARD_W * CARD_H * 4);
	if (!kept[card].l || !card_px || !canvases())
		return NULL;
	kept[card].used = 1;
	kept[card].look = card_look(ui, card);
	kept[card].choice = card_choice(ui, card);
	kept[card].guide = ui->thumb[kept[card].choice];
	draw_to((Canvas){canvas[0], SCREEN_W, SCREEN_H});
	vita(ui, &kept[card].look, kept[card].choice);
	shrink(card_px, CARD_W, CARD_H, canvas[0], SCREEN_W, SCREEN_H);
	cut(ui, kept[card].l, 0, 0, (Box){CARD.x - EDGE, CARD.y - EDGE, CARD_W + 2 * EDGE, CARD_H + 2 * EDGE}, paint_card, NULL);
	return kept[card].l;
}

/* A soft backdrop in a theme's colours: a few dots, which the graphics chip spreads over the screen. */
#define WASH_W 31
#define WASH_H 18
static void backdrop_of(const Look *l, uint32_t to[WASH_H][WASH_W]) {
	uint32_t base = l->on[VC_SETTINGS] ? l->colour[VC_SETTINGS] : ORIGINAL[VC_SETTINGS], turned;
	if (pale(base)) /* deeper, for the white words on it */
		base = mix(base, 0x2C3A4C, (bright(base) - 130) * 256 / 200);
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
	static Layer *l;
	static uint32_t was[WASH_H][WASH_W];
	uint32_t a[WASH_H][WASH_W], b[WASH_H][WASH_W];
	int from = limit(ui->pos / 256, 0, cards(ui) - 1), t = ui->pos & 255;
	Look look = card_look(ui, from);
	backdrop_of(&look, a);
	if (t && from + 1 < cards(ui)) {
		look = card_look(ui, from + 1);
		backdrop_of(&look, b);
		for (int y = 0; y < WASH_H; y++)
			for (int x = 0; x < WASH_W; x++)
				a[y][x] = mix(a[y][x], b[y][x], t);
	}
	for (int y = 0; y < WASH_H; y++)
		for (int x = 0; x < WASH_W; x++)
			a[y][x] = solid(mix(a[y][x], 0x180412, dark));
	if (!l)
		memset(was, 0, sizeof(was));
	if (!l && !(l = layer_new(WASH_W, WASH_H)))
		return;
	if (memcmp(a, was, sizeof(a))) {
		memcpy(was, a, sizeof(a));
		layer_put(l, 0, 0, WASH_W, WASH_H, a[0], WASH_W);
	}
	layer_draw(l, (Place){0.5f, 0.5f, WASH_W - 1, WASH_H - 1}, (Place){0, 0, SCREEN_W, SCREEN_H}, 0xFFFFFFFF);
}

static void middle(int font, int y, uint32_t rgb, const char *s) { text(font, (SCREEN_W - text_width(font, s, 999)) / 2, y, rgb, s); }

static void paint_name(const Ui *ui, const int *a) { middle(TITLE, 376, WHITE, card_name(ui, a[0])); }
static void paint_dot(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	round_box((Box){4, 4, 8, 8}, 4, WHITE, WHITE, 256);
}

static void themes(const Ui *ui) {
	int n = cards(ui), at = limit((ui->pos + 128) / 256, 0, n - 1);
	backdrop(ui, 0);
	for (int near = 1; near >= 0; near--) /* the one in front last */
		for (int i = 0; i < n; i++) {
			float off = (float)(i * 256 - ui->pos) / 256, far = off < 0 ? -off : off;
			far = far > 1 ? 1 : far;
			if ((i != at) != near || off > 1.6f || off < -1.6f)
				continue;
			const Layer *l = card_layer(ui, i);
			float s = 1 - 0.31f * far, w = (CARD_W + 2 * EDGE) * s, h = (CARD_H + 2 * EDGE) * s;
			if (l)
				layer_draw(l, (Place){0, 0, CARD_W + 2 * EDGE, CARD_H + 2 * EDGE},
				           (Place){480 + off * 572 - w / 2, 200.5f + 17 * far - h / 2, w, h}, 0xFFFFFFFF);
		}
	int away = abs(at * 256 - ui->pos);
	put(piece(ui, paint_name, (Box){180, 370, 600, 60}, (const int[ABOUT]){at, before(ui), ui->mines}), 0, 0, faded(255 - away * 2));
	for (int i = 0; i < n; i++)
		put(piece(ui, paint_dot, (Box){0, 0, 16, 16}, NULL), (float)(480 - n * 17 / 2 + i * 17 - 4), 430, faded(i == at ? 255 : 110));
}

/* ---- pictures ---- */

static void paint_ring(const Ui *ui, const int *a) { /* around what is chosen: a[0] wide, corners a[1] */
	(void)ui;
	ring((Box){4, 4, a[0], a[0]}, a[1], 3, ACCENT, 256);
	ring((Box){7, 7, a[0] - 6, a[0] - 6}, a[1] - 3, 3, WHITE, 256);
}
static void chosen(const Ui *ui, float x, float y, int w, int r) {
	put(piece(ui, paint_ring, (Box){0, 0, w + 20, w + 20}, (const int[ABOUT]){w + 12, r + 6}), x - 10, y - 10, 0xFFFFFFFF);
}

#define ROUND 24
static void paint_tile(const Ui *ui, const int *a) { /* a[0]: the picture, or -1 waiting, -2 damaged */
	const Box b = {0, 0, THUMB, THUMB};
	round_box(b, ROUND, 0xF8F0FD, 0xEADDF6, 256);
	if (a[0] == -2)
		icon(I_MARK, 32, 32, 40, 4, 0x9A86A6);
	else if (a[0] == -1)
		icon(I_DOTS, 37, 37, 30, 5, 0xB9A6C6);
	else
		image(ui->thumb[a[0]], THUMB, THUMB, b, ROUND, CLEARLY);
}
static void paint_heart(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	round_box((Box){2, 2, 26, 26}, 13, ACCENT, ACCENT, 256);
	icon(I_HEART, 6, 6, 18, 4, WHITE);
}

/* The pictures seen lately, all in one layer. */
#define SHEET_X 9
#define SHEET_Y 9
#define SHEET_STEP (THUMB + 2)
static int unpainted; /* some had to wait for the next frame */

static void tile(const Ui *ui, int c, Place to) {
	static Layer *all;
	static struct { int choice; unsigned used; } slot[SHEET_X * SHEET_Y];
	static unsigned at_frame;
	static int now;
	int found = -1, old = 0;
	if (!all && !(all = layer_new(SHEET_X * SHEET_STEP, SHEET_Y * SHEET_STEP)))
		return;
	if (at_frame != frame) {
		at_frame = frame;
		now = 0;
	}
	for (int i = 0; i < SHEET_X * SHEET_Y && found < 0; i++) {
		if (slot[i].used && slot[i].choice == c)
			found = i;
		if (slot[i].used < slot[old].used)
			old = i;
	}
	if (found < 0 && ui->thumb[c] && !ui->broken[c] && canvases()) {
		if (now++ < 6) {
			static const uint32_t none[SHEET_STEP * SHEET_STEP];
			found = old;
			slot[found].choice = c;
			layer_put(all, found % SHEET_X * SHEET_STEP, found / SHEET_X * SHEET_STEP, SHEET_STEP, SHEET_STEP, none, SHEET_STEP);
			cut(ui, all, found % SHEET_X * SHEET_STEP + 1, found / SHEET_X * SHEET_STEP + 1, (Box){0, 0, THUMB, THUMB}, paint_tile, &c);
		} else
			unpainted = 1;
	}
	if (found >= 0) {
		slot[found].used = frame;
		layer_draw(all, (Place){(float)(found % SHEET_X * SHEET_STEP + 1), (float)(found / SHEET_X * SHEET_STEP + 1), THUMB, THUMB}, to, 0xFFFFFFFF);
	} else {
		const Piece *p = piece(ui, paint_tile, (Box){0, 0, THUMB, THUMB}, (const int[ABOUT]){ui->broken[c] ? -2 : -1});
		if (p)
			layer_draw(p->l, (Place){0, 0, THUMB, THUMB}, to, 0xFFFFFFFF);
	}
	if (c >= CHOICE_FILE && ui->favourite[c - CHOICE_FILE])
		put(piece(ui, paint_heart, (Box){0, 0, 30, 30}, NULL), to.x + to.w - 32, to.y + to.h - 32, 0xFFFFFFFF);
}

static void paint_many(const Ui *ui, const int *a) {
	char many[40];
	(void)ui;
	text(SUB, 160, 15, WHITE, "All pictures");
	snprintf(many, sizeof(many), "%d of %d", a[1] + 1, a[2]);
	text(TINY, 160, 44, 0xE8D6E2, many);
}
static void paint_frame(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	ring((Box){1, 1, THUMB + 12, THUMB + 12}, ROUND + 6, 5, WHITE, 256);
}

static float seen_down, seen_scroll, frame_x, frame_y, ring_x; /* where things are on their way */

static int grid(const Ui *ui, int ms) {
	int moving = 0;
	if (ui->finger || ui->speed)
		seen_down = (float)ui->down;
	else
		moving |= ease(&seen_down, (float)ui->down, ms);
	float shift = (float)ui->down - seen_down;
	Box c = cell_box(ui, ui->cell);
	moving |= ease(&frame_x, (float)c.x, ms);
	moving |= ease(&frame_y, (float)(c.y + ui->down), ms);
	backdrop(ui, 110);
	put(piece(ui, paint_many, (Box){150, 8, 240, 62}, (const int[ABOUT]){0, ui->cell, ui->files}), 0, 0, 0xFFFFFFFF);
	gpu_within((Box){0, GRID_TOP, SCREEN_W, SCREEN_H - GRID_TOP});
	for (int i = limit((int)seen_down / CELL_STEP, 0, PICTURES) * COLUMNS; i < ui->files; i++) {
		Box b = cell_box(ui, i);
		if ((float)b.y + shift >= SCREEN_H)
			break;
		tile(ui, cell_choice(ui, i), (Place){(float)b.x, (float)b.y + shift, THUMB, THUMB});
	}
	put(piece(ui, paint_frame, (Box){0, 0, THUMB + 14, THUMB + 14}, NULL), frame_x - 7, frame_y - seen_down - 7, 0xFFFFFFFF);
	gpu_within((Box){0, 0, 0, 0});
	return moving;
}

/* ---- their own colours ---- */

static const Box PAGE = {0, 40, SCREEN_W, SCREEN_H - 40};
/* The light on the page is the same on any colour. */
static void paint_light(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	page(PAGE, 0, under);
}
/* White, to be tinted. */
static void paint_bar(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	icon(I_WIFI, 18, 6, 28, 2.8f, WHITE);
	text(LABEL, 744, 7, WHITE, "7:00 PM");
	text(LABEL, 836, 7, WHITE, "65%");
}
static void paint_battery(const Ui *ui, const int *a) {
	static uint32_t cell[VC_CELL_W * VC_CELL_H];
	(void)ui;
	picture_battery((unsigned char *)cell, (uint32_t)a[1], 3);
	image(cell, VC_CELL_W, VC_CELL_H, (Box){893, 6, VC_CELL_W, VC_CELL_H}, 0, CLEARLY);
}
static void paint_gate(const Ui *ui, const int *a) {
	(void)ui;
	gate(76);
	guide_words(214, 277, a[1]);
}
static void paint_guide(const Ui *ui, const int *a) { guide(ui, a[1], (Box){90, 240, THUMB, THUMB}); }

static int part_round(int part) { return part == P_GUIDE ? 30 : part == VC_SETTINGS ? 24 : 14; }
static void paint_part(const Ui *ui, const int *a) { /* which one; a[0] & 8: chosen */
	int part = a[0] & 7, r = part_round(part);
	Box p = PART_AT[part];
	(void)ui;
	if (a[0] & 8) {
		ring((Box){p.x - 2, p.y - 2, p.w + 4, p.h + 4}, r + 2, 2, ACCENT, 256);
		ring(p, r, 3, WHITE, 256);
	} else
		ring(p, r, 2, part == P_GUIDE ? WHITE : 0x909090, 90);
}
static void show_part(const Ui *ui, int part, int is_chosen) {
	Box p = PART_AT[part];
	int x = limit(p.x - 3, 0, SCREEN_W), y = limit(p.y - 3, 0, SCREEN_H);
	Box at = {x, y, limit(p.x + p.w + 3, 0, SCREEN_W) - x, limit(p.y + p.h + 3, 0, SCREEN_H) - y};
	put(piece(ui, paint_part, at, (const int[ABOUT]){part | is_chosen << 3}), 0, 0, 0xFFFFFFFF);
}

static void badge(Box b, const char *s, uint32_t rgb, uint32_t back, int a) {
	round_box(b, 9, back, back, a);
	text(TINY, b.x + (b.w - text_width(TINY, s, 9)) / 2, b.y + b.h / 2 - 10, rgb, s);
}

static void paint_sheet(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	shadow(SHEET, 40, 36, 10, 0x200518, 110);
	glass(SHEET, 40, 206);
	badge(LR[0], "L", INK, 0, 26);
	badge(LR[1], "R", INK, 0, 26);
}
static void paint_title(const Ui *ui, const int *a) {
	(void)ui;
	middle(SUB, 381, INK, PART_NAMES[a[0]]);
}
static void paint_same(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	middle(BODY, 481, GREY, "The original color");
}

static void rainbow(Box b) {
	for (int k = 0; k < b.w; k++) {
		uint32_t c = of_hue(k * 359 / b.w);
		draw_within((Box){b.x + k, b.y, 1, b.h});
		round_box(b, b.w / 2, mix(c, WHITE, 70), c, 256);
	}
	draw_within((Box){0, 0, 0, 0});
}

static void paint_swatches(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	for (int i = 0; i < SWATCHES; i++) {
		Box b = swatch_box(i);
		if (i == S_OWN) {
			rainbow(b);
		} else if (i == S_ORIGINAL) {
			round_box(b, b.w / 2, 0xFFFFFF, 0xEFE8F2, 256);
			icon(I_UNDO, b.x + 9, b.y + 8, 24, 2.6f, GREY);
		} else
			round_box(b, b.w / 2, SWATCH[i], SWATCH[i], 256);
		ring(b, b.w / 2, 1, 0, 34);
	}
}

static void paint_track(const Ui *ui, const int *a) { /* a: which of how many, the colour and the hue it is made of */
	Box b = {8, 8, a[2], 22};
	(void)ui;
	round_box(b, 11, WHITE, WHITE, 256);
	for (int k = 0; k < b.w; k += 2) { /* in strips, each as round as the whole */
		int v = k * 100 / b.w;
		uint32_t c = a[1] ? of_hue(v * 359 / 100) : shaded(a[3], a[4], v);
		draw_within((Box){b.x + k, b.y, 2, b.h});
		round_box(b, 11, c, c, 256);
	}
	draw_within((Box){0, 0, 0, 0});
	ring(b, 11, 1, 0, 34);
}
static void paint_knob(const Ui *ui, const int *a) {
	const Box knob = {12, 12, 46, 30};
	(void)ui;
	shadow(knob, 15, 9, 3, 0, 90);
	round_box(knob, 15, WHITE, WHITE, 256);
	if (a[0])
		ring(knob, 15, 3, ACCENT, 256);
}
static void slider(const Ui *ui, int i) {
	Box b = slider_box(ui, i);
	int hue = sliders(ui) == 2 && !i, s = ui->pick[ui->part].swatch;
	put(piece(ui, paint_track, (Box){0, 0, b.w + 16, 38}, (const int[ABOUT]){b.w * 2 + hue, hue, b.w, hue ? 0 : s, !hue && s == S_OWN ? ui->pick[ui->part].hue : 0}),
	    (float)(b.x - 8), (float)(b.y - 8), 0xFFFFFFFF);
	put(piece(ui, paint_knob, (Box){0, 0, 70, 56}, (const int[ABOUT]){ui->row == i + 1}),
	    (float)b.x + (float)((b.w - 46) * slid(ui, i)) / 100 - 12, (float)(b.y - 16), 0xFFFFFFFF);
}

static void paint_special(const Ui *ui, const int *a) { /* Sony's picture, and the way to all of them */
	const Box b = {0, 0, TILE, TILE};
	(void)ui;
	if (a[0]) {
		round_box(b, 20, WHITE, WHITE, 256);
		icon(I_SQUARE, 32, 18, 24, 2.6f, INK);
		text(TINY, (TILE - text_width(TINY, "See all", 7)) / 2, 50, INK, "See all");
	} else {
		round_box(b, 20, 0xF26A35, 0xDE5222, 256);
		text(TINY, (TILE - text_width(TINY, "Original", 8)) / 2, 34, WHITE, "Original");
	}
}

static int short_pictures(const Ui *ui, int ms) {
	int list[ROW_MOST], n = short_row(ui, list), moving = 0;
	if (ui->finger)
		seen_scroll = (float)ui->scroll;
	else
		moving = ease(&seen_scroll, (float)ui->scroll, ms);
	gpu_within((Box){34, SHEET.y, SHEET.w - 20, SHEET.h});
	for (int i = 0; i < n; i++) {
		Box b = tile_box(ui, i);
		float x = (float)(b.x + ui->scroll) - seen_scroll;
		if (x > 940 || x + TILE < 20)
			continue;
		if (list[i] == CHOICE_SONY || list[i] == ALL)
			put(piece(ui, paint_special, (Box){0, 0, TILE, TILE}, (const int[ABOUT]){list[i] == ALL}), x, (float)b.y, 0xFFFFFFFF);
		else
			tile(ui, list[i], (Place){x, (float)b.y, TILE, TILE});
		if (list[i] == ui->choice)
			chosen(ui, x, (float)b.y, TILE, 20);
	}
	gpu_within((Box){0, 0, 0, 0});
	return moving;
}

static int edit(const Ui *ui, int ms) {
	const Box half = {0, 330, SCREEN_W, SCREEN_H - 330};
	gpu_fill((Place){0, 0, SCREEN_W, 40}, solid(shown_colour(ui, VC_BAR)));
	gpu_fill((Place){0, 40, SCREEN_W, SCREEN_H - 40}, solid(shown_colour(ui, VC_SETTINGS)));
	put(piece(ui, paint_light, PAGE, NULL), 0, 0, 0xFFFFFFFF);
	put(piece(ui, paint_bar, (Box){0, 0, 892, 40}, NULL), 0, 0, solid(shown_colour(ui, VC_ICONS)));
	put(piece(ui, paint_battery, (Box){893, 6, VC_CELL_W, VC_CELL_H}, (const int[ABOUT]){0, (int)shown_colour(ui, VC_BATTERY)}), 0, 0, 0xFFFFFFFF);
	put(piece(ui, paint_gate, (Box){200, 70, 420, 250}, (const int[ABOUT]){0, pale(shown_colour(ui, VC_SETTINGS))}), 0, 0, 0xFFFFFFFF);
	put(piece(ui, paint_guide, (Box){90, 240, THUMB, THUMB}, (const int[ABOUT]){0, ui->choice, ui->thumb[ui->choice] != NULL}), 0, 0, 0xFFFFFFFF);
	for (int i = PARTS - 1; i >= 0; i--)
		if (i != ui->part && i != VC_SETTINGS && i != VC_BAR)
			show_part(ui, i, 0);
	show_part(ui, ui->part, 1);
	put(piece(ui, paint_sheet, half, NULL), 0, 0, 0xFFFFFFFF);
	put(piece(ui, paint_title, (Box){390, 374, 180, 40}, (const int[ABOUT]){ui->part}), 0, 0, 0xFFFFFFFF);
	if (ui->part == P_GUIDE)
		return short_pictures(ui, ms);
	Box at = swatch_box(ui->pick[ui->part].swatch);
	int moving = ease(&ring_x, (float)at.x, ms);
	put(piece(ui, paint_swatches, (Box){40, 410, 880, 54}, NULL), 0, 0, 0xFFFFFFFF);
	chosen(ui, ring_x, (float)at.y, at.w, at.w / 2);
	for (int i = 0; i < sliders(ui); i++)
		slider(ui, i);
	if (!ui->on[ui->part])
		put(piece(ui, paint_same, (Box){330, 476, 300, 40}, NULL), 0, 0, 0xFFFFFFFF);
	return moving;
}

/* ---- the other screens ---- */

static void paint_help(const Ui *ui, const int *a) {
	(void)a;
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
	y += line * paragraph(BODY, 32, y, 374, 0xF6E6F1, "Hold the power button for 30 seconds, then turn it on. With Enso, hold L while it starts to skip plugins.", 1);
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

static void paint_pane(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	glass((Box){24, 24, 912, 428}, 34, 206);
}
static void paint_log(const Ui *ui, const int *a) {
	const Box b = {24, 24, 912, 428};
	const char *s = ui->report;
	for (int i = 0; i < a[1] && *s; i++) {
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

static void button(const Button *b, int check, int dark) {
	static const uint32_t INKS[] = {INK, WHITE, WHITE, INK, WHITE, WHITE};
	uint32_t ink = dark ? INK : INKS[b->kind];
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
	if (check)
		sign = I_CHECK;
	int x = b->at.x + (b->at.w - lead - text_width(LABEL, b->label, 99)) / 2, y = b->at.y + r;
	if (sign >= 0)
		icon((Icon)sign, x, y - 11, 22, 2.6f, ink);
	if (start)
		badge((Box){x, y - 12, 56, 24}, "START", ink, WHITE, 60);
	text(LABEL, x + lead, y - 14, ink, b->label);
}

static const Button *painting;
static void paint_button(const Ui *ui, const int *a) {
	(void)ui;
	button(painting, a[6] & 1, a[6] >> 1);
}
static void put_button(const Ui *ui, const Button *b) {
	int check = b->key == K_CROSS && ui->mode == THEMED && in_use(ui, ui->card);
	int dark = b->kind == CLEAR && ui->mode == EDIT && pale(shown_colour(ui, VC_SETTINGS));
	int x = limit(b->at.x - 20, 0, SCREEN_W), y = limit(b->at.y - 14, 0, SCREEN_H), which = 0;
	Box at = {x, y, limit(b->at.x + b->at.w + 20, 0, SCREEN_W) - x, limit(b->at.y + b->at.h + 26, 0, SCREEN_H) - y};
	for (const char *s = b->label; *s; s++)
		which = (which * 31 + *s) & 0xFFFFFF;
	painting = b;
	put(piece(ui, paint_button, at, (const int[ABOUT]){which + b->at.x + b->at.y * 1024, b->at.x, b->at.y, b->at.w, b->kind, (int)b->key, check | dark << 1}), 0, 0, 0xFFFFFFFF);
}

static int scene(const Ui *ui, int ms) {
	Button b[BUTTONS_MOST];
	int moving = 0;
	if (ui->mode == THEMED)
		themes(ui);
	else if (ui->mode == EDIT)
		moving = edit(ui, ms);
	else if (ui->mode == GRID)
		moving = grid(ui, ms);
	else
		backdrop(ui, ui->mode == HELP ? 60 : 0);
	if (ui->mode == HELP)
		put(piece(ui, paint_help, (Box){0, 0, SCREEN_W, SCREEN_H}, (const int[ABOUT]){0, ui->reports}), 0, 0, 0xFFFFFFFF);
	if (ui->mode == LOG) {
		put(piece(ui, paint_pane, (Box){20, 20, 920, 436}, NULL), 0, 0, 0xFFFFFFFF);
		put(piece(ui, paint_log, (Box){24, 24, 912, 428}, (const int[ABOUT]){0, ui->line, ui->reports}), 0, 0, 0xFFFFFFFF);
	}
	int n = mode_buttons(ui, b);
	for (int i = 0; i < n; i++)
		if (ui->above != MENU || i < n - 1) /* the menu opens where its button was */
			put_button(ui, &b[i]);
	return moving;
}

/* ---- what is in front ---- */

static void menu(void) {
	static const Icon SIGNS[3] = {I_HELP, I_UNDO, I_BIN};
	shadow(MENU_BOX, 34, 36, 12, 0x200518, 120);
	glass(MENU_BOX, 34, 190);
	for (int i = 0; i < 3; i++) {
		uint32_t c = i == 2 ? RED : INK;
		icon(SIGNS[i], MENU_BOX.x + 24, menu_y(i) + 13, 26, 2.4f, c);
		text(LABEL, MENU_BOX.x + 66, menu_y(i) + 12, c, MENU_ITEMS[i]);
	}
}
static void paint_item(const Ui *ui, const int *a) {
	(void)ui, (void)a;
	round_box((Box){MENU_BOX.x + 10, menu_y(0), MENU_BOX.w - 20, 52}, 24, 0, 0, 20);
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

static void in_front(const Ui *ui) {
	Button b[BUTTONS_MOST];
	if (ui->above == MENU)
		menu();
	if (ui->above == ALERT) {
		alert(ui);
		int n = buttons(ui, b);
		for (int i = 0; i < n; i++)
			button(&b[i], 0, 0);
	}
	if (ui->above == BUSY) {
		const Box a = {380, 236, 200, 64};
		dim(70);
		shadow(a, 32, 30, 10, 0x200518, 120);
		glass(a, 32, 196);
		middle(LABEL, 254, INK, "One moment...");
	}
}

#define FADE 170 /* milliseconds */

int ui_frame(const Ui *ui, int ms) {
	static Layer *front, *last;
	static struct { Mode mode; Above above; const Words *words; } was;
	static int fade = -1; /* what is left of it; less than 0 before the first frame */
	static float item_y;
	int moving = 0;
	frame++;
	unpainted = 0;
	if (!front)
		front = layer_new(SCREEN_W, SCREEN_H);
	if (!last)
		last = layer_new(SCREEN_W, SCREEN_H);
	int covered = ui->above != NOTHING && front && canvases();
	if (fade < 0 || was.mode != ui->mode || was.above != ui->above || (ui->above == ALERT && was.words != ui->words)) {
		if (fade >= 0 && last && canvases()) { /* what was there fades away */
			gpu_read(canvas[0]);
			layer_put(last, 0, 0, SCREEN_W, SCREEN_H, canvas[0], SCREEN_W);
			fade = FADE;
		} else
			fade = 0;
		if (was.mode != ui->mode) {
			Box c = cell_box(ui, ui->cell);
			seen_down = (float)ui->down;
			seen_scroll = (float)ui->scroll;
			frame_x = (float)c.x;
			frame_y = (float)(c.y + ui->down);
			ring_x = (float)swatch_box(ui->part < VC_PARTS ? ui->pick[ui->part].swatch : 0).x;
		}
		was.mode = ui->mode;
		was.above = ui->above;
		was.words = ui->words;
		item_y = (float)(menu_y(ui->item) - menu_y(0));
		if (covered) { /* the glass needs what is behind it */
			gpu_start_aside();
			scene(ui, 0);
			gpu_end();
			gpu_read_aside(canvas[1]);
			for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
				canvas[1][i] |= 0xFF000000u;
			draw_to((Canvas){canvas[1], SCREEN_W, SCREEN_H});
			in_front(ui);
			layer_put(front, 0, 0, SCREEN_W, SCREEN_H, canvas[1], SCREEN_W);
		}
		ms = 0;
	}
	gpu_start();
	if (covered) {
		const Place all = {0, 0, SCREEN_W, SCREEN_H};
		layer_draw(front, all, all, 0xFFFFFFFF);
		if (ui->above == MENU) {
			moving |= ease(&item_y, (float)(menu_y(ui->item) - menu_y(0)), ms);
			put(piece(ui, paint_item, (Box){MENU_BOX.x + 10, menu_y(0), MENU_BOX.w - 20, 52}, NULL), 0, item_y, 0xFFFFFFFF);
		}
	} else
		moving |= scene(ui, ms);
	fade = limit(fade - ms, 0, FADE);
	if (fade && last) {
		const Place all = {0, 0, SCREEN_W, SCREEN_H};
		layer_draw(last, all, all, faded(fade * 255 / FADE));
		moving = 1;
	}
	gpu_end();
	return moving || unpainted;
}

int ui_idle(const Ui *ui) {
	if (ui->above)
		return 0;
	for (int i = 0; ui->mode == THEMED && i < cards(ui); i++)
		if (!is_kept(ui, i))
			return card_layer(ui, i) != NULL;
	/* then the largest pieces of the next screen */
	static const struct { Paint paint; Box at; } NEXT[] = {
		{paint_light, {0, 40, SCREEN_W, SCREEN_H - 40}}, {paint_sheet, {0, 330, SCREEN_W, SCREEN_H - 330}},
		{paint_swatches, {40, 410, 880, 54}}, {paint_gate, {200, 70, 420, 250}}, {paint_bar, {0, 0, 892, 40}}};
	painted = 0;
	for (unsigned i = 0; i < sizeof(NEXT) / sizeof(NEXT[0]) && !painted; i++)
		piece(ui, NEXT[i].paint, NEXT[i].at, NULL);
	return painted;
}
