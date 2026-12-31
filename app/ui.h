/* The screen and what the buttons do, apart from the Vita itself, so both can
 * be tried on a computer (tests/test_ui.c). */
#ifndef UI_H
#define UI_H
#include <stdint.h>

#include "../shared.h"

#define SCREEN_W 960
#define SCREEN_H 544
#define PALETTE_N 24
#define THUMB 96   /* a chosen picture as shown, THUMB by THUMB */
#define PICTURES 200

typedef enum { MAIN, TUNE, CONFIRM, REPORT, ASK } Mode;
typedef enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_CROSS = 16, K_CIRCLE = 32,
               K_SQUARE = 64, K_TRIANGLE = 128, K_L = 256, K_R = 512, K_SELECT = 1024, K_START = 2048 } Key;
/* DO_PICTURE: another picture was chosen for ui->part: fill in its thumb. */
/* DO_KEEP, DO_DROP: the answer to ASK, whether the parts that came through look right. */
typedef enum { DO_NOTHING, DO_SAVE, DO_RESTORE, DO_REPORT, DO_PICTURE, DO_LOOK, DO_KEEP, DO_DROP } Action;

/* The colours of shared.h, then the pictures. */
enum { P_CORNER = VC_PARTS, P_GUIDE, PARTS };
/* What a picture part can be; from CHOICE_FILE on, a file of someone's own. */
enum { CHOICE_SONY, CHOICE_OURS, CHOICE_FILE };

typedef struct {
	Mode mode;
	int part;
	int at;                    /* the palette square chosen */
	int channel;               /* TUNE: red, green, blue */
	int on[VC_PARTS];          /* 0: Sony's colour */
	uint32_t colour[VC_PARTS]; /* 0xRRGGBB */
	int choice[2];             /* the corner's and the guide's */
	int bad[2];                /* that file can't be used */
	char file[PICTURES][160];
	int files;
	unsigned char thumb[2][THUMB * THUMB * 4];
	char asked[120];           /* ASK: which parts */
	int installed;
	int good;                  /* whether the message is good news */
	char message[300];
	char report[30 * 1024];
	int scroll;
} Ui;

void ui_init(Ui *ui);
uint32_t ui_heart(const Ui *ui); /* the heart's colour: the battery's, or pink */
Action ui_key(Ui *ui, Key k);
Action ui_touch(Ui *ui, int x, int y);
void ui_draw(const Ui *ui, uint32_t *px, int stride); /* pixels 0xAABBGGRR */
#endif
