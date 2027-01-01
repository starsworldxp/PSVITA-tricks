/* Drawing into memory: smooth shapes, letters and glass. Colours are 0xRRGGBB,
 * a is 0 (clear) to 256 (solid). */
#ifndef DRAW_H
#define DRAW_H
#include <stdint.h>

#include "font.h"

typedef struct { uint32_t *px; int w, h; } Canvas; /* pixels 0xAABBGGRR, side by side */
typedef struct { int x, y, w, h; } Box;

/* What the signs are made of: lines between points of a 24 by 24 square. */
typedef enum { I_CROSS, I_CIRCLE, I_SQUARE, I_DOTS, I_HELP, I_UNDO, I_BIN, I_CHECK, I_WIFI, I_BOOK, I_MARK, I_TRIANGLE, I_HEART } Icon;

uint32_t mix(uint32_t a, uint32_t b, int t); /* t of 256 from a to b */

void draw_to(Canvas c); /* where all of the below goes */
void draw_within(Box b); /* only there from now on; all empty: everywhere again */
void fill(Box b, uint32_t rgb);
#define WASH_W 31 /* one for every 32 dots, and one more */
#define WASH_H 18
void wash(const uint32_t small[WASH_H][WASH_W]); /* spreads a few colours softly over a whole screen */
void page(Box b, int r, uint32_t rgb); /* lit from the top left, as Settings' page is */
void blend(Canvas dst, const uint32_t *a, const uint32_t *b, int t); /* t of 256 from a to b */
void round_box(Box b, int r, uint32_t top, uint32_t bottom, int a);
void ring(Box b, int r, int thick, uint32_t rgb, int a); /* just inside b */
void shadow(Box b, int r, int spread, int down, uint32_t rgb, int a);
void glass(Box b, int r, int milk); /* what is behind, blurred and bent at the rim; milk: how white */
void icon(Icon i, int x, int y, int side, float thick, uint32_t rgb);
/* FINELY: smoothed. ROUGHLY: fast, for what is moving. CLEARLY: smoothed, and see-through where the picture is. */
typedef enum { FINELY, ROUGHLY, CLEARLY } Way;
void image(const uint32_t *src, int sw, int sh, Box to, int r, Way way);
void shrink(uint32_t *to, int w, int h, const uint32_t *src, int sw, int sh);
int text(int font, int x, int y, uint32_t rgb, const char *s); /* up to the line's end; returns where it ends */
int text_width(int font, const char *s, int n);
/* In lines of up to w; rgb drawn only if show. Returns how many lines. */
int paragraph(int font, int x, int y, int w, uint32_t rgb, const char *s, int show);
#endif
