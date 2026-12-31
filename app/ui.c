#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "../shared.h"
#include "font.h"

static const uint32_t PALETTE[PALETTE_N] = {
	0xC62828, 0xD84315, 0xEF6C00, 0xB8860B, 0x827717, 0x558B2F, 0x2E7D32, 0x00695C,
	0x00838F, 0x0277BD, 0x1565C0, 0x283593, 0x4527A0, 0x6A1B9A, 0x9C27B0, 0xAD1457,
	0xE91E63, 0xF06292, 0x795548, 0x4E342E, 0x546E7A, 0x37474F, 0x424242, 0x101014,
};

#define BG 0x14161D
#define PANEL 0x222632
#define TEXT 0xF2F4F8
#define DIM 0x9AA3B5
#define GOOD 0x7BD88F
#define WARN 0xFFC66D

#define GRID_X 440
#define GRID_Y 124
#define CELL 60
#define BAR_X 480
#define BAR_W 360
#define BAR_Y 140
#define BAR_STEP 60

typedef struct { int x, w; Key key; const char *label; } Button;
#define BUTTON_Y 484
#define BUTTON_H 44
static const Button ON_MAIN[] = {
	{32, 200, K_CROSS, "X  Save colour"}, {244, 180, K_SQUARE, "[]  Fine-tune"},
	{436, 264, K_TRIANGLE, "/\\  Back to normal"}, {712, 216, K_R, "R  Show report"}, {0}};
static const Button ON_TUNE[] = {{32, 200, K_CROSS, "X  Save colour"}, {244, 180, K_CIRCLE, "O  Back"}, {0}};
static const Button ON_CONFIRM[] = {{32, 300, K_CROSS, "X  Yes, undo it all"}, {344, 180, K_CIRCLE, "O  Cancel"}, {0}};
static const Button ON_REPORT[] = {{32, 180, K_CIRCLE, "O  Back"}, {224, 140, K_UP, "Up"}, {376, 140, K_DOWN, "Down"}, {0}};
static const Button *const BUTTONS[] = {ON_MAIN, ON_TUNE, ON_CONFIRM, ON_REPORT};

static int shift_of(int channel) { return 16 - 8 * channel; }

void ui_init(Ui *ui) {
	memset(ui, 0, sizeof(*ui));
	ui->at = 9;
	ui->colour = PALETTE[ui->at];
}

Action ui_key(Ui *ui, Key k) {
	switch (ui->mode) {
	case MAIN: {
		int at = ui->at;
		if (k == K_LEFT && at % 8)
			at--;
		else if (k == K_RIGHT && at % 8 < 7)
			at++;
		else if (k == K_UP && at >= 8)
			at -= 8;
		else if (k == K_DOWN && at < PALETTE_N - 8)
			at += 8;
		if (at != ui->at) {
			ui->at = at;
			ui->colour = PALETTE[at];
		}
		if (k == K_SQUARE)
			ui->mode = TUNE;
		if (k == K_TRIANGLE)
			ui->mode = CONFIRM;
		if (k == K_R) {
			ui->mode = REPORT;
			ui->scroll = 0;
			return DO_REPORT;
		}
		return k == K_CROSS ? DO_SAVE : DO_NOTHING;
	}
	case TUNE: {
		int s = shift_of(ui->channel), v = ui->colour >> s & 0xFF;
		if (k == K_UP && ui->channel)
			ui->channel--;
		if (k == K_DOWN && ui->channel < 2)
			ui->channel++;
		if (k == K_LEFT)
			v = v > 5 ? v - 5 : 0;
		if (k == K_RIGHT)
			v = v < 250 ? v + 5 : 255;
		ui->colour = (ui->colour & ~(0xFFu << s)) | (uint32_t)v << s;
		if (k == K_CIRCLE)
			ui->mode = MAIN;
		return k == K_CROSS ? DO_SAVE : DO_NOTHING;
	}
	case CONFIRM:
		if (k == K_CROSS || k == K_CIRCLE)
			ui->mode = MAIN;
		return k == K_CROSS ? DO_RESTORE : DO_NOTHING;
	case REPORT:
		if (k == K_CIRCLE)
			ui->mode = MAIN;
		if (k == K_DOWN)
			ui->scroll += 6;
		if (k == K_UP)
			ui->scroll = ui->scroll > 6 ? ui->scroll - 6 : 0;
	}
	return DO_NOTHING;
}

Action ui_touch(Ui *ui, int x, int y) {
	if (y >= BUTTON_Y - 6 && y < BUTTON_Y + BUTTON_H + 6)
		for (const Button *b = BUTTONS[ui->mode]; b->label; b++)
			if (x >= b->x && x < b->x + b->w)
				return ui_key(ui, b->key);
	if (ui->mode == MAIN && x >= GRID_X && y >= GRID_Y) {
		int c = (x - GRID_X) / CELL, r = (y - GRID_Y) / CELL;
		if (c < 8 && r < 3) {
			ui->at = r * 8 + c;
			ui->colour = PALETTE[ui->at];
		}
	}
	if (ui->mode == TUNE && x >= BAR_X - 20 && x <= BAR_X + BAR_W + 20 && y >= BAR_Y - 15 && y < BAR_Y - 15 + 3 * BAR_STEP) {
		int v = (x - BAR_X) * 255 / BAR_W;
		ui->channel = (y - BAR_Y + 15) / BAR_STEP;
		v = v < 0 ? 0 : v > 255 ? 255 : v;
		int s = shift_of(ui->channel);
		ui->colour = (ui->colour & ~(0xFFu << s)) | (uint32_t)v << s;
	}
	return DO_NOTHING;
}

/* ---- drawing ---- */

static uint32_t *to;
static int pitch;

static void dot(int x, int y, uint32_t rgb, int a) {
	if (x < 0 || y < 0 || x >= SCREEN_W || y >= SCREEN_H)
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

static int width_of(const char *s, size_t n) {
	int w = 0;
	for (; n--; s++)
		w += small.glyph[(*s < 32 || *s > 126 ? '?' : *s) - 32].advance;
	return w;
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
		y += 26;
		s += end;
		if (*s == ' ' || *s == '\n')
			s++;
	}
	return y;
}

static void preview(const Ui *ui) {
	static const char *const ROWS[] = {"Network", "PlayStation(R)Network", "Sound & Display", "Theme & Background", "System"};
	const int x = 32, y = 104, w = 368, h = 216;
	rect(x - 3, y - 3, w + 6, h + 6, 0x3A4052);
	rect(x, y, w, h, ui->colour);
	rect(x, y, w, 16, 0x000000);
	for (int i = 0; i < 5; i++) {
		text(&small, x + 24, y + 26 + i * 37, 0xFFFFFF, ROWS[i]);
		for (int k = 16; k < w - 16; k++)
			dot(x + k, y + 55 + i * 37, 0xFFFFFF, 60);
	}
}

void ui_draw(const Ui *ui, uint32_t *px, int stride) {
	char b[64];
	to = px;
	pitch = stride;
	rect(0, 0, SCREEN_W, SCREEN_H, BG);
	text(&big, 32, 20, TEXT, "Vita Colours");
	text(&small, 236, 32, DIM, "Settings app   (passcode and battery come later)");

	if (ui->mode == REPORT) {
		text(&small, 32, 68, WARN, "Take a photo of each page of this and send it to Claude.");
		const char *s = ui->report;
		for (int i = 0; i < ui->scroll && *s; i++) {
			const char *e = strchr(s, '\n');
			s = e ? e + 1 : s + strlen(s);
		}
		if (!*s)
			text(&small, 32, 100, DIM, "(end of the report)");
		for (int i = 0; i < 15 && *s; i++) {
			const char *e = strchr(s, '\n');
			text(&small, 32, 98 + i * 25, TEXT, s);
			s = e ? e + 1 : s + strlen(s);
		}
	} else {
		preview(ui);
		snprintf(b, sizeof(b), "Plugin: %s", ui->installed ? "on" : "off (Settings is as Sony made it)");
		text(&small, 32, 334, ui->installed ? GOOD : DIM, b);
	}

	if (ui->mode == MAIN) {
		text(&small, GRID_X, 92, DIM, "Pick a colour: D-pad or touch");
		for (int i = 0; i < PALETTE_N; i++) {
			int x = GRID_X + i % 8 * CELL, y = GRID_Y + i / 8 * CELL;
			if (i == ui->at)
				rect(x, y, CELL - 4, CELL - 4, 0xFFFFFF);
			rect(x + 4, y + 4, CELL - 12, CELL - 12, PALETTE[i]);
		}
	} else if (ui->mode == TUNE) {
		static const char *const NAME[] = {"R", "G", "B"};
		text(&small, GRID_X, 92, DIM, "Up/Down: choose a bar.  Left/Right: change it.");
		for (int c = 0; c < 3; c++) {
			int y = BAR_Y + c * BAR_STEP, v = ui->colour >> shift_of(c) & 0xFF;
			text(&small, GRID_X, y + 2, c == ui->channel ? TEXT : DIM, NAME[c]);
			rect(BAR_X, y + 4, BAR_W, 18, PANEL);
			rect(BAR_X, y + 4, v * BAR_W / 255, 18, 0xFFu << shift_of(c));
			rect(BAR_X + v * BAR_W / 255 - 4, y - 2, 8, 30, c == ui->channel ? 0xFFFFFF : DIM);
			snprintf(b, sizeof(b), "%d", v);
			text(&small, BAR_X + BAR_W + 20, y + 2, TEXT, b);
		}
	} else if (ui->mode == CONFIRM) {
		wrap(GRID_X, 120, 480, TEXT,
		     "Put everything back to normal?\n \nThis removes the plugin, your saved colour, and the lines this app added "
		     "to the plugin list. Your other plugins stay as they are.");
	}
	if (ui->mode != REPORT) {
		rect(32, 372, 896, 96, PANEL);
		wrap(48, 382, 864, ui->good ? GOOD : TEXT, ui->message);
	}
	for (const Button *k = BUTTONS[ui->mode]; k->label; k++) {
		rect(k->x, BUTTON_Y, k->w, BUTTON_H, 0x343B4E);
		text(&small, k->x + 16, BUTTON_Y + 11, TEXT, k->label);
	}
}
