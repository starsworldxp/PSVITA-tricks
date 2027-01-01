/* The screens and what the buttons do, apart from the Vita itself, so both can
 * be tried on a computer (tests/test_ui.c). */
#ifndef UI_H
#define UI_H
#include <stdint.h>

#include "../shared.h"
#include "words.h"

#define APP_VERSION "1.0"
#define HELP_AT "github.com/starsworldxp/\nVitaColors/issues" /* too long for one line */

#define SCREEN_W 960
#define SCREEN_H 544
#define THUMB 104  /* the pictures as shown, THUMB by THUMB */
#define PICTURES 1500
#define RECENTS 6
#define SHORTCUTS 24 /* how many favourites are in the short row */
#define THEMES 10
#define MINE 3 /* themes of their own that can be kept */
#define SWATCHES 13
#define CODE_VERSION 20 /* the largest: its dots are still big enough for a phone */
#define CODE_TEXT 858   /* what fits in that */
#define CODE_BYTES 3918

/* THEMED: choosing a theme. EDIT: one's own colours. HELP: the log as a code. LOG: to read.
 * GRID: all pictures. */
typedef enum { THEMED, EDIT, HELP, LOG, GRID } Mode;
typedef enum { NOTHING, MENU, ALERT, BUSY } Above; /* what is in front of that */
typedef enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_CROSS = 16, K_CIRCLE = 32,
               K_SQUARE = 64, K_TRIANGLE = 128, K_L = 256, K_R = 512, K_SELECT = 1024, K_START = 2048 } Key;
typedef enum { DOWN, MOVE, UP } Finger;

/* The colours of shared.h, then the picture. */
enum { P_GUIDE = VC_PARTS, PARTS };
/* What the picture can be; from CHOICE_FILE on, a file of someone's own. */
enum { CHOICE_SONY, CHOICE_STAR, CHOICE_HEART, CHOICE_HEART_LEFT, CHOICE_HEART_PAIR, CHOICE_HEART_RING, CHOICE_HEART_CHROME, CHOICE_HEART_STICKER, CHOICE_PLANET, CHOICE_SPARKLES, CHOICE_FILE, CHOICES = CHOICE_FILE + PICTURES };
#define CHOICE_OURS CHOICE_STAR /* the first of the app's own */
#define OURS (CHOICE_FILE - CHOICE_OURS)
/* Their names, in the package and in what is saved. The star takes the place of the picture that was "ours". */
static const char *const OUR_NAMES[OURS] = {"ours", "heart", "heart-left", "heart-pair", "heart-ring",
	"heart-chrome", "heart-sticker", "planet", "sparkles"};

typedef struct {
	int on[VC_PARTS];          /* 0: Sony's colour */
	uint32_t colour[VC_PARTS]; /* 0xRRGGBB */
} Look;

typedef struct {
	Mode mode;
	Above above;
	int on[VC_PARTS]; /* what is being chosen, as in Look */
	uint32_t colour[VC_PARTS];
	int choice;       /* the guide's picture */
	struct { Look look; int choice; } saved;
	struct { Look look; int choice; } mine[MINE];
	int mines;
	int installed;

	int card, pos;    /* THEMED: which one, and 256 times where the row is on its way there */
	int part;         /* EDIT */
	int row;          /* the line of the panel the buttons move in */
	struct { int swatch, shade, hue; } pick[VC_PARTS];
	int scroll;       /* of the row of pictures */
	char file[PICTURES][160];
	int files;                /* the newest first */
	char favourite[PICTURES];
	int recent[RECENTS], recents; /* the last ones used, as choices */
	int oldest_first;
	int cell, down, speed;    /* GRID: which one, how far down, and how fast it still glides (dots a second) */
	int finger, down_then, stopped;
	uint32_t *thumb[CHOICES]; /* THUMB by THUMB, or NULL so far */
	char broken[CHOICES];     /* can't be used */

	int item;         /* MENU */
	const Words *words;
	char text[300];   /* ALERT */

	char report[56 * 1024];
	int line, reports; /* reports: how often there was a new one */
	char saved_to[80];         /* where the report is as a file, or why it isn't */
	unsigned char code[CODE_BYTES]; /* the short report as a QR code; code[0] is 0 if there is none */

	int touch_x, touch_y, scroll_from, slider; /* where a finger came down, and the slider it holds */
} Ui;

void ui_init(Ui *ui);
void ui_code(Ui *ui, const char *text); /* text of up to CODE_TEXT letters */
void ui_saved(Ui *ui);                  /* what is chosen now is what is saved; back to the themes */
void ui_say(Ui *ui, const Words *w, const char *names);
void ui_forget(Ui *ui);                 /* removes the kept theme that is in the middle */
void ui_used(Ui *ui, int choice);       /* it goes to the front of the last ones used */
int ui_shows(const Ui *ui, int choice); /* whether a picture is, or may soon be, on the screen */
int ui_wants(const Ui *ui);             /* a picture that is to be seen and has no thumb yet, or -1 */
Action ui_key(Ui *ui, Key k);
Action ui_touch(Ui *ui, Finger f, int x, int y);
int ui_tick(Ui *ui, int ms);            /* moves what is moving; whether anything did */
int ui_idle(const Ui *ui);              /* gets what may be needed soon ready; 0 if all of it is */
int ui_alert_lines(const Ui *ui);       /* there is room for 7 */
int ui_frame(const Ui *ui, int ms);     /* draws the next frame, ms after the last one; whether more must follow */
#endif
