/* The screen and what the buttons do, apart from the Vita itself, so both can
 * be tried on a computer (tests/test_ui.c). */
#ifndef UI_H
#define UI_H
#include <stdint.h>

#include "../shared.h"
#include "words.h"

#define APP_VERSION "0.9"
#define HELP_AT "github.com/starsworldxp/\nPSVITA-tricks/issues" /* too long for one line */

#define SCREEN_W 960
#define SCREEN_H 544
#define PALETTE_N 24
#define THUMB 96   /* the chosen picture as shown, THUMB by THUMB */
#define PICTURES 200
#define CODE_VERSION 20 /* the largest: its dots are still big enough for a phone */
#define CODE_TEXT 858   /* what fits in that */
#define CODE_BYTES 3918

typedef enum { MAIN, TUNE, CONFIRM, REPORT, ASK } Mode;
typedef enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_CROSS = 16, K_CIRCLE = 32,
               K_SQUARE = 64, K_TRIANGLE = 128, K_L = 256, K_R = 512, K_SELECT = 1024, K_START = 2048 } Key;
/* DO_PICTURE: another picture was chosen: fill in its thumb. */
/* DO_KEEP, DO_DROP: the answer to ASK, whether the parts that came through look right. */
typedef enum { DO_NOTHING, DO_SAVE, DO_RESTORE, DO_REPORT, DO_PICTURE, DO_LOOK, DO_KEEP, DO_DROP } Action;

/* The colours of shared.h, then the picture. */
enum { P_GUIDE = VC_PARTS, PARTS };
/* What the picture can be; from CHOICE_FILE on, a file of someone's own. */
enum { CHOICE_SONY, CHOICE_OURS, CHOICE_FILE };

typedef struct {
	Mode mode;
	int part;
	int at;                    /* the palette square chosen */
	int channel;               /* TUNE: red, green, blue */
	int on[VC_PARTS];          /* 0: Sony's colour */
	uint32_t colour[VC_PARTS]; /* 0xRRGGBB */
	int choice;                /* the guide's picture */
	int bad;                   /* that file can't be used */
	struct { int on[VC_PARTS], choice; uint32_t colour[VC_PARTS]; } saved;
	char file[PICTURES][160];
	int files;
	unsigned char thumb[THUMB * THUMB * 4];
	char asked[120];           /* ASK: which parts */
	int installed;
	Mood mood;                 /* of the message */
	char message[400];
	char report[56 * 1024];
	int scroll;
	int reading;               /* REPORT: the words themselves, not the code */
	char saved_to[80];         /* where the report is as a file, or why it isn't */
	unsigned char code[CODE_BYTES]; /* the short report as a QR code; code[0] is 0 if there is none */
} Ui;

void ui_init(Ui *ui);
void ui_saved(Ui *ui);         /* what is chosen now is what is saved */
int ui_changed(const Ui *ui);  /* since then */
int ui_lines(const char *message); /* how many the message panel needs; it has room for four */
int ui_buttons_end(const Ui *ui); /* where the row of buttons ends, at most 928 */
void ui_code(Ui *ui, const char *text); /* text of up to CODE_TEXT letters */
Action ui_key(Ui *ui, Key k);
Action ui_touch(Ui *ui, int x, int y);
void ui_draw(const Ui *ui, uint32_t *px, int stride); /* pixels 0xAABBGGRR */
#endif
