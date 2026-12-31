/* The screen and what the buttons do, apart from the Vita itself, so both can
 * be tried on a computer (tests/test_ui.c). */
#ifndef UI_H
#define UI_H
#include <stdint.h>

#include "../shared.h"

#define SCREEN_W 960
#define SCREEN_H 544
#define PALETTE_N 24

typedef enum { MAIN, TUNE, CONFIRM, REPORT, ASK } Mode;
typedef enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_CROSS = 16, K_CIRCLE = 32,
               K_SQUARE = 64, K_TRIANGLE = 128, K_L = 256, K_R = 512, K_SELECT = 1024, K_START = 2048 } Key;
/* DO_KEEP, DO_DROP: the answer to ASK, whether the home screen's test looked right. */
typedef enum { DO_NOTHING, DO_SAVE, DO_RESTORE, DO_REPORT, DO_KEEP, DO_DROP } Action;

typedef struct {
	Mode mode;
	int part;
	int at;                    /* the palette square chosen */
	int channel;               /* TUNE: red, green, blue */
	int on[VC_PARTS];          /* 0: Sony's colour */
	uint32_t colour[VC_PARTS]; /* 0xRRGGBB */
	int installed;
	int good;                  /* whether the message is good news */
	char message[300];
	char report[30 * 1024];
	int scroll;
} Ui;

void ui_init(Ui *ui);
Action ui_key(Ui *ui, Key k);
Action ui_touch(Ui *ui, int x, int y);
void ui_draw(const Ui *ui, uint32_t *px, int stride); /* pixels 0xAABBGGRR */
#endif
