#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "../third_party/qrcodegen.h"
#include "font.h"

static const uint32_t PALETTE[PALETTE_N] = {
	0xC62828, 0xD84315, 0xEF6C00, 0xB8860B, 0x558B2F, 0x2E7D32, 0x00695C, 0x00838F,
	0x0277BD, 0x1565C0, 0x283593, 0x4527A0, 0x6A1B9A, 0xAD1457, 0xE91E63, 0xE538B1,
	0xE647B6, 0xF06292, 0xF7A8D8, 0xEABEF3, 0xFFFFFF, 0x9AA3B5, 0x424242, 0x101014,
};
static const char *const PART_NAMES[PARTS] = {"Settings", "Clock & icons", "Top bar", "Battery", "Guide icon"};
static const char *const PART_HELP[PARTS] = {
	"The Settings app and its page on the home screen",
	"The time, battery percentage, Wi-Fi and Bluetooth",
	"The strip behind the clock. Best with a light theme",
	"The filling of the battery icon",
	"The picture next to User's Guide on the Settings page"};

#define BG 0x14161D
#define PANEL 0x222632
#define TEXT 0xF2F4F8
#define DIM 0x9AA3B5
#define GOOD 0x7BD88F
#define WARN 0xFFC66D
#define PINK 0xE538B1
#define BUTTON 0x343B4E

#define TAB_Y 64
#define TAB_W 150
#define TAB_H 40
#define GRID_X 440
#define GRID_Y 178
#define CELL 60
#define BAR_X 480
#define BAR_W 360
#define BAR_Y 190
#define BAR_STEP 60
#define ARROW_W 60
#define LINE 26

typedef struct { Key key; const char *label; } Button;
#define BUTTON_X 32
#define BUTTON_GAP 8
#define BUTTON_Y 488
#define BUTTON_H 44
static const Button ON_MAIN[] = {
	{K_CROSS, "Save"}, {K_SQUARE, "Fine-tune"}, {K_CIRCLE, "Original"},
	{K_SELECT, "Pink theme"}, {K_TRIANGLE, "Remove all"}, {K_START, "Help"}, {0}};
static const Button ON_TUNE[] = {{K_CROSS, "Save"}, {K_CIRCLE, "Back"}, {0}};
static const Button ON_CONFIRM[] = {{K_CROSS, "Yes, remove it"}, {K_CIRCLE, "Cancel"}, {0}};
static const Button ON_REPORT[] = {{K_CIRCLE, "Back"}, {K_START, "Read the log"}, {0}};
static const Button ON_READING[] = {
	{K_CIRCLE, "Back"}, {K_START, "Code"}, {K_UP, "Up"}, {K_DOWN, "Down"}, {0}};
static const Button ON_ASK[] = {{K_CROSS, "Yes, keep them"}, {K_CIRCLE, "No, turn them off"}, {0}};
static const Button *const BUTTONS[] = {ON_MAIN, ON_TUNE, ON_CONFIRM, ON_REPORT, ON_ASK};

static const Button *buttons(const Ui *ui) { return ui->mode == REPORT && ui->reading ? ON_READING : BUTTONS[ui->mode]; }

static int width_of(const char *s, size_t n) {
	int w = 0;
	for (; n--; s++)
		w += small.glyph[(*s < 32 || *s > 126 ? '?' : *s) - 32].advance;
	return w;
}

static const char *key_name(Key k) { return k == K_SELECT ? "SELECT" : k == K_START ? "START" : ""; }

/* The key's sign or name, then the label, with 10 dots around. */
static int label_at(const Button *b) {
	const char *name = key_name(b->key);
	return 10 + (name[0] ? width_of(name, strlen(name)) + 10 : b->key == K_UP || b->key == K_DOWN ? 4 : 30);
}
static int button_width(const Button *b) { return label_at(b) + width_of(b->label, strlen(b->label)) + 12; }

int ui_buttons_end(const Ui *ui) {
	int x = BUTTON_X - BUTTON_GAP;
	for (const Button *b = buttons(ui); b->label; b++)
		x += BUTTON_GAP + button_width(b);
	return x;
}

static int shift_of(int channel) { return 16 - 8 * channel; }

void ui_init(Ui *ui) {
	memset(ui, 0, sizeof(*ui));
	ui->at = 16;
	for (int i = 0; i < VC_PARTS; i++)
		ui->colour[i] = PALETTE[ui->at];
}

void ui_saved(Ui *ui) {
	memcpy(ui->saved.on, ui->on, sizeof(ui->on));
	memcpy(ui->saved.colour, ui->colour, sizeof(ui->colour));
	ui->saved.choice = ui->choice;
}

int ui_changed(const Ui *ui) {
	for (int i = 0; i < VC_PARTS; i++)
		if (ui->on[i] != ui->saved.on[i] || (ui->on[i] && ui->colour[i] != ui->saved.colour[i]))
			return 1;
	return ui->choice != ui->saved.choice;
}

void ui_code(Ui *ui, const char *s) {
	static uint8_t work[qrcodegen_BUFFER_LEN_MAX];
	_Static_assert(CODE_BYTES >= qrcodegen_BUFFER_LEN_MAX, "room for any code");
	memset(ui->code, 0, sizeof(ui->code));
	if (!qrcodegen_encodeText(s, work, ui->code, qrcodegen_Ecc_LOW, 1, CODE_VERSION, qrcodegen_Mask_AUTO, 0))
		ui->code[0] = 0;
}

static void pick(Ui *ui, int at) {
	ui->at = at;
	ui->colour[ui->part] = PALETTE[at];
	ui->on[ui->part] = 1;
}

static void go(Ui *ui, int part) {
	ui->part = part;
	for (int i = 0; part < VC_PARTS && i < PALETTE_N; i++)
		if (PALETTE[i] == ui->colour[part])
			ui->at = i;
}

static Action choose(Ui *ui, int by) {
	int n = CHOICE_FILE + ui->files;
	ui->choice = (ui->choice + by + n) % n;
	ui->bad = 0;
	return DO_PICTURE;
}

Action ui_key(Ui *ui, Key k) {
	int colours = ui->part < VC_PARTS;
	switch (ui->mode) {
	case MAIN: {
		int at = ui->at;
		if (k == K_L || k == K_R) {
			go(ui, (ui->part + (k == K_R ? 1 : PARTS - 1)) % PARTS);
			return DO_NOTHING;
		}
		if (!colours && (k == K_LEFT || k == K_RIGHT))
			return choose(ui, k == K_RIGHT ? 1 : -1);
		if (!colours && k == K_CIRCLE)
			return choose(ui, -ui->choice);
		if (colours) {
			if (k == K_LEFT && at % 8)
				at--;
			else if (k == K_RIGHT && at % 8 < 7)
				at++;
			else if (k == K_UP && at >= 8)
				at -= 8;
			else if (k == K_DOWN && at < PALETTE_N - 8)
				at += 8;
			if (at != ui->at || (!ui->on[ui->part] && (k & (K_LEFT | K_RIGHT | K_UP | K_DOWN))))
				pick(ui, at);
			if (k == K_CIRCLE)
				ui->on[ui->part] = 0;
			if (k == K_SQUARE) {
				ui->on[ui->part] = 1;
				ui->mode = TUNE;
			}
		}
		if (k == K_SELECT) {
			static const uint32_t SET[VC_PARTS] = {0xE647B6, 0xE538B1, 0xEABEF3, 0xE538B1};
			for (int i = 0; i < VC_PARTS; i++) {
				ui->colour[i] = SET[i];
				ui->on[i] = 1;
			}
			if (ui->choice == CHOICE_SONY)
				ui->choice = CHOICE_OURS;
			go(ui, ui->part);
			return DO_LOOK;
		}
		if (k == K_TRIANGLE)
			ui->mode = CONFIRM;
		if (k == K_START) {
			ui->mode = REPORT;
			ui->scroll = 0;
			ui->reading = 0;
			return DO_REPORT;
		}
		return k == K_CROSS ? DO_SAVE : DO_NOTHING;
	}
	case TUNE: {
		int s = shift_of(ui->channel), v = ui->colour[ui->part] >> s & 0xFF;
		if (k == K_UP && ui->channel)
			ui->channel--;
		if (k == K_DOWN && ui->channel < 2)
			ui->channel++;
		if (k == K_LEFT)
			v = v > 5 ? v - 5 : 0;
		if (k == K_RIGHT)
			v = v < 250 ? v + 5 : 255;
		ui->colour[ui->part] = (ui->colour[ui->part] & ~(0xFFu << s)) | (uint32_t)v << s;
		if (k == K_CIRCLE)
			ui->mode = MAIN;
		return k == K_CROSS ? DO_SAVE : DO_NOTHING;
	}
	case CONFIRM:
		if (k == K_CROSS || k == K_CIRCLE)
			ui->mode = MAIN;
		return k == K_CROSS ? DO_RESTORE : DO_NOTHING;
	case ASK:
		if (k != K_CROSS && k != K_CIRCLE)
			return DO_NOTHING;
		ui->mode = MAIN;
		return k == K_CROSS ? DO_KEEP : DO_DROP;
	case REPORT:
		if (k == K_CIRCLE)
			ui->mode = MAIN;
		if (k == K_START)
			ui->reading = !ui->reading;
		if (k == K_DOWN && ui->reading) {
			int lines = 0;
			for (const char *s = ui->report; *s; s++)
				lines += *s == '\n';
			if (ui->scroll + 6 < lines)
				ui->scroll += 6;
		}
		if (k == K_UP)
			ui->scroll = ui->scroll > 6 ? ui->scroll - 6 : 0;
	}
	return DO_NOTHING;
}

Action ui_touch(Ui *ui, int x, int y) {
	if (y >= BUTTON_Y - 6 && y < BUTTON_Y + BUTTON_H + 6) {
		int left = BUTTON_X;
		for (const Button *b = buttons(ui); b->label; left += button_width(b) + BUTTON_GAP, b++)
			if (x >= left && x < left + button_width(b))
				return ui_key(ui, b->key);
	}
	if (ui->mode == MAIN && y >= TAB_Y && y < TAB_Y + TAB_H && x >= 32 && x < 32 + PARTS * TAB_W)
		go(ui, (x - 32) / TAB_W);
	else if (ui->mode == MAIN && x >= GRID_X && y >= GRID_Y) {
		int c = (x - GRID_X) / CELL, r = (y - GRID_Y) / CELL;
		if (c < 8 && r < 3) {
			if (ui->part < VC_PARTS)
				pick(ui, r * 8 + c);
			else if (c == 0 || c == 7)
				return choose(ui, c ? 1 : -1);
		}
	}
	if (ui->mode == TUNE && x >= BAR_X - 20 && x <= BAR_X + BAR_W + 20 && y >= BAR_Y - 15 && y < BAR_Y - 15 + 3 * BAR_STEP) {
		int v = (x - BAR_X) * 255 / BAR_W;
		ui->channel = (y - BAR_Y + 15) / BAR_STEP;
		v = v < 0 ? 0 : v > 255 ? 255 : v;
		int s = shift_of(ui->channel);
		ui->colour[ui->part] = (ui->colour[ui->part] & ~(0xFFu << s)) | (uint32_t)v << s;
	}
	return DO_NOTHING;
}

/* ---- drawing ---- */

static uint32_t *to;
static int pitch;

static void dot(int x, int y, uint32_t rgb, int a) {
	if (!to || x < 0 || y < 0 || x >= SCREEN_W || y >= SCREEN_H)
		return;
	uint32_t *p = &to[y * pitch + x], old = *p, out = 0xFF000000u;
	for (int i = 0; i < 3; i++) {
		int o = old >> (8 * i) & 0xFF, n = rgb >> (16 - 8 * i) & 0xFF;
		out |= (uint32_t)(o + (n - o) * a / 255) << (8 * i);
	}
	*p = out;
}

static void rect(int x, int y, int w, int h, uint32_t rgb) {
	for (int j = y; j < y + h; j++)
		for (int i = x; i < x + w; i++)
			dot(i, j, rgb, 255);
}

static int text(const Font *f, int x, int y, uint32_t rgb, const char *s) {
	for (; *s && *s != '\n'; s++) {
		int c = *s < 32 || *s > 126 ? '?' : *s;
		const Glyph *g = &f->glyph[c - 32];
		for (int j = 0; j < g->h; j++)
			for (int i = 0; i < g->w; i++) {
				int a = f->px[g->at + j * g->w + i];
				if (a)
					dot(x + g->left + i, y + g->top + j, rgb, a);
			}
		x += g->advance;
	}
	return x;
}

static void picture(const unsigned char *c, int x, int y, int side) {
	for (int j = 0; j < side; j++)
		for (int i = 0; i < side; i++) {
			const unsigned char *p = c + (j * THUMB / side * THUMB + i * THUMB / side) * 4;
			if (p[3])
				dot(x + i, y + j, (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2], p[3]);
		}
}

static int wrap(int x, int y, int w, uint32_t rgb, const char *s) {
	while (*s) {
		size_t end = 0, i = 0;
		char line[160];
		for (;; i++) {
			if (!s[i] || s[i] == ' ' || s[i] == '\n') {
				if (width_of(s, i) > w || i >= sizeof(line))
					break;
				end = i;
				if (!s[i] || s[i] == '\n')
					break;
			}
		}
		if (!end)
			end = i < sizeof(line) - 1 ? i : sizeof(line) - 1;
		memcpy(line, s, end);
		line[end] = 0;
		text(&small, x, y, rgb, line);
		y += LINE;
		s += end;
		if (*s == ' ' || *s == '\n')
			s++;
	}
	return y;
}

/* A PlayStation button's sign, 20 dots across round x, y. */
static void sign(Key k, int cx, int cy) {
	for (int j = -11; j <= 11; j++)
		for (int i = -11; i <= 11; i++) {
			int ax = i < 0 ? -i : i, ay = j < 0 ? -j : j, in = 0;
			uint32_t rgb = 0;
			if (k == K_CROSS) {
				in = ax <= 8 && ay <= 8 && ax - ay <= 1 && ay - ax <= 1;
				rgb = 0x8FB4F5;
			} else if (k == K_CIRCLE) {
				int d = i * i + j * j;
				in = d <= 86 && d >= 50;
				rgb = 0xF58A8F;
			} else if (k == K_SQUARE) {
				in = ax <= 8 && ay <= 8 && (ax > 5 || ay > 5);
				rgb = 0xEDA0D8;
			} else if (k == K_TRIANGLE) { /* sides twice as steep as wide */
				int out = ay <= 8 && 2 * ax <= j + 9, hole = j <= 5 && 2 * ax <= j + 3;
				in = out && !hole;
				rgb = 0x7FD8B8;
			}
			if (in)
				dot(cx + i, cy + j, rgb, 255);
		}
}

/* Settings' page, roughly, as it will be. */
static void preview(const Ui *ui) {
	const int x = 32, y = 124, w = 368, h = 216;
	uint32_t page = ui->on[VC_SETTINGS] ? ui->colour[VC_SETTINGS] : 0x6FA800;
	uint32_t ink = ui->on[VC_ICONS] ? ui->colour[VC_ICONS] : 0xF6F6F6;
	rect(x - 3, y - 3, w + 6, h + 6, 0x3A4052);
	rect(x, y, w, h, 0xC9CBD6);
	rect(x, y, w, 26, ui->on[VC_BAR] ? ui->colour[VC_BAR] : 0x30323A);
	for (int j = 0; j < h - 34; j++)
		for (int i = 0; i < w - 48; i++) {
			int dx = i - 130, dy = j - 80, d = 100 - (dx * dx + dy * dy) / 1100;
			d = d < 45 ? 45 : d;
			uint32_t c = 0;
			for (int s = 0; s < 24; s += 8)
				c |= (page >> s & 0xFF) * (uint32_t)d / 100 << s;
			dot(x + 24 + i, y + 34 + j, c, 255);
		}
	text(&small, x + 8, y + 2, ink, "Wi-Fi");
	text(&small, x + 160, y + 2, ink, "7:00 PM 65%");
	rect(x + 280, y + 8, 3, 8, 0x1C1418);
	rect(x + 283, y + 5, 32, 15, 0x1C1418);
	rect(x + 285, y + 7, 28, 11, 0xFFFFFF);
	rect(x + 293, y + 8, 19, 9, ui->on[VC_BATTERY] ? ui->colour[VC_BATTERY] : 0x7DB81E);
	rect(x + w - 40, y, 40, 28, 0x38B6FF);
	text(&small, x + 34, y + 42, 0xFFFFFF, "Settings");
	rect(x + 130, y + 72, 108, 60, 0xE8E8E8);
	rect(x + 134, y + 76, 100, 52, page);
	rect(x + 154, y + 102, 60, 22, 0x1E96D8);
	text(&small, x + 163, y + 101, 0xFFFFFF, "Start");
	if (ui->choice == CHOICE_SONY || ui->bad)
		rect(x + 44, y + 142, 56, 56, 0xE8592A);
	else
		picture(ui->thumb, x + 38, y + 136, 68);
	text(&small, x + 120, y + 160, 0xFFFFFF, "User's Guide");
}

static void arrow(int x, int right) {
	rect(x, GRID_Y, ARROW_W, 176, BUTTON);
	text(&big, x + 20, GRID_Y + 70, TEXT, right ? ">" : "<");
}

int ui_lines(const char *message) {
	to = NULL;
	return wrap(0, 0, 860, 0, message) / LINE;
}

void ui_draw(const Ui *ui, uint32_t *px, int stride) {
	char b[200];
	to = px;
	pitch = stride;
	rect(0, 0, SCREEN_W, SCREEN_H, BG);
	text(&big, 32, 14, TEXT, "Vita Colours");
	if (ui->mode != REPORT)
		{
		int changed = ui_changed(ui), x = 250;
		uint32_t rgb = changed ? WARN : ui->installed ? GOOD : DIM;
		rect(x, 32, 10, 10, rgb);
		text(&small, x + 18, 26, rgb, changed ? "Not saved yet" : ui->installed ? "On" : "Off");
		text(&small, 928 - width_of("v" APP_VERSION, sizeof("v" APP_VERSION) - 1), 26, DIM, "v" APP_VERSION);
	}

	if (ui->mode == REPORT && !ui->reading) {
		int side = ui->code[0] ? qrcodegen_getSize(ui->code) : 0, dot_size = side ? SCREEN_H / (side + 8) : 0;
		int all = (side + 8) * dot_size, x = SCREEN_W - all, y = (SCREEN_H - all) / 2;
		if (side) {
			rect(x, 0, all, SCREEN_H, 0xFFFFFF);
			for (int j = 0; j < side; j++)
				for (int i = 0; i < side; i++)
					if (qrcodegen_getModule(ui->code, i, j))
						rect(x + (i + 4) * dot_size, y + (j + 4) * dot_size, dot_size, dot_size, 0);
		}
		int at = wrap(32, 66, 370, WARN, "Frozen Vita?");
		at = wrap(32, at, 370, TEXT, "Hold the power button for 30 seconds, then turn it on. Your colours stay off until your hack runs.");
		at = wrap(32, at + 10, 370, WARN, "Want to report a problem?");
		at = wrap(32, at, 370, TEXT, side ? "Say what happened and add one sharp photo of this square. It holds the log and your list of plugins. Post it at:"
		                                  : "Say what happened and add the log file below. Post it at:");
		at = wrap(32, at, 370, GOOD, HELP_AT);
		at = wrap(32, at + 10, 370, DIM, "The full log is saved here:");
		wrap(32, at, 370, DIM, ui->saved_to);
	} else if (ui->mode == REPORT) {
		const char *s = ui->report;
		for (int i = 0; i < ui->scroll && *s; i++) {
			const char *e = strchr(s, '\n');
			s = e ? e + 1 : s + strlen(s);
		}
		if (!*s)
			text(&small, 32, 96, DIM, "(end of the log)");
		for (int i = 0; i < 15 && *s; i++) {
			const char *e = strchr(s, '\n');
			text(&small, 32, 94 + i * 25, TEXT, s);
			s = e ? e + 1 : s + strlen(s);
		}
	} else {
		for (int i = 0; i < PARTS; i++) {
			int x = 32 + i * TAB_W, set = i < VC_PARTS ? ui->on[i] : ui->choice != CHOICE_SONY;
			rect(x, TAB_Y, TAB_W - 6, TAB_H, i == ui->part ? 0x4A5470 : PANEL);
			if (i < VC_PARTS && set)
				rect(x, TAB_Y + TAB_H - 4, TAB_W - 6, 4, ui->colour[i]);
			text(&small, x + 10, TAB_Y + 7, set ? TEXT : DIM, PART_NAMES[i]);
		}
		preview(ui);
	}

	if (ui->mode == MAIN)
		text(&small, 800, TAB_Y + 7, DIM, "L / R: switch");
	if (ui->mode == MAIN || ui->mode == TUNE)
		text(&small, GRID_X, 116, TEXT, PART_HELP[ui->part]);
	if (ui->mode == MAIN && ui->part < VC_PARTS) {
		text(&small, GRID_X, 144, DIM, ui->on[ui->part] ? "D-pad or touch: pick a colour" : "Now: the original colour. Pick one to change it");
		for (int i = 0; i < PALETTE_N; i++) {
			int x = GRID_X + i % 8 * CELL, y = GRID_Y + i / 8 * CELL;
			if (i == ui->at && ui->on[ui->part])
				rect(x, y, CELL - 4, CELL - 4, PALETTE[i] == 0xFFFFFF ? PINK : 0xFFFFFF);
			rect(x + 4, y + 4, CELL - 12, CELL - 12, PALETTE[i]);
		}
	} else if (ui->mode == MAIN) {
		int c = ui->choice;
		text(&small, GRID_X, 144, DIM, "Left / Right: pick a picture");
		arrow(GRID_X, 0);
		arrow(GRID_X + 7 * CELL, 1);
		rect(GRID_X + 70, GRID_Y, 340, 176, PANEL);
		if (c != CHOICE_SONY && !ui->bad)
			picture(ui->thumb, GRID_X + 192, GRID_Y + 12, THUMB);
		if (c == CHOICE_SONY)
			snprintf(b, sizeof(b), "The original");
		else if (c == CHOICE_OURS)
			snprintf(b, sizeof(b), "Plum the kitten");
		else {
			const char *name = strrchr(ui->file[c - CHOICE_FILE], '/');
			snprintf(b, sizeof(b), "%d of %d: %.24s", c - CHOICE_FILE + 1, ui->files, name ? name + 1 : ui->file[c - CHOICE_FILE]);
		}
		text(&small, GRID_X + 82, GRID_Y + 118, TEXT, b);
		text(&small, GRID_X + 82, GRID_Y + 144, ui->bad ? WARN : DIM,
		     ui->bad ? "Damaged, or over 4096 pixels" : ui->files ? "Press Right for your own pictures" : "Add yours to ux0:picture");
	} else if (ui->mode == TUNE) {
		static const char *const NAME[] = {"R", "G", "B"};
		text(&small, GRID_X, 144, DIM, "Up / Down: pick a bar.  Left / Right: change it");
		for (int c = 0; c < 3; c++) {
			int y = BAR_Y + c * BAR_STEP, v = ui->colour[ui->part] >> shift_of(c) & 0xFF;
			text(&small, GRID_X, y + 2, c == ui->channel ? TEXT : DIM, NAME[c]);
			rect(BAR_X, y + 4, BAR_W, 18, PANEL);
			rect(BAR_X, y + 4, v * BAR_W / 255, 18, 0xFFu << shift_of(c));
			rect(BAR_X + v * BAR_W / 255 - 4, y - 2, 8, 30, c == ui->channel ? 0xFFFFFF : DIM);
			snprintf(b, sizeof(b), "%d", v);
			text(&small, BAR_X + BAR_W + 20, y + 2, TEXT, b);
		}
	} else if (ui->mode == CONFIRM) {
		wrap(GRID_X, 124, 480, TEXT,
		     "Remove Vita Colours?\n \nYour Vita goes back to its original look after a restart.\n \n"
		     "Your own pictures and your other plugins stay.");
	} else if (ui->mode == ASK) {
		int y = wrap(GRID_X, 124, 480, TEXT, "Do you want to keep these?\n ");
		y = wrap(GRID_X, y, 480, GOOD, ui->asked);
		wrap(GRID_X, y, 480, TEXT, " \nThey stay on until you change them here.");
	}
	if (ui->mode != REPORT) {
		uint32_t rgb = ui->mood == GOOD_NEWS ? GOOD : ui->mood == PROBLEM ? WARN : TEXT;
		const char *rest = strchr(ui->message, '\n');
		rect(32, 362, 896, 116, PANEL);
		rect(32, 362, 4, 116, rgb);
		text(&small, 52, 368, rgb, ui->message);
		if (rest)
			wrap(52, 368 + LINE, 860, TEXT, rest + 1);
	}
	int x = BUTTON_X;
	for (const Button *k = buttons(ui); k->label; k++) {
		int w = button_width(k);
		rect(x, BUTTON_Y, w, BUTTON_H, k->key == K_CROSS ? 0x3B5B9A : BUTTON);
		sign(k->key, x + 20, BUTTON_Y + BUTTON_H / 2);
		text(&small, x + 10, BUTTON_Y + 11, DIM, key_name(k->key));
		text(&small, x + label_at(k), BUTTON_Y + 11, TEXT, k->label);
		x += w + BUTTON_GAP;
	}
}
