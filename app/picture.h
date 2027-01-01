/* Recolours the pictures on Settings' LiveArea page. Works on copies in memory. */
#ifndef PICTURE_H
#define PICTURE_H
#include <stdint.h>

/* Green in a PNG becomes rgb (0xRRGGBB), its light and shade kept, and everything
 * else stays. The result is malloc'd and of the same kind of PNG; NULL if it can't be read. */
unsigned char *picture_recolour(const unsigned char *png, int len, uint32_t rgb, int *out_len);

/* A plain picture in shades of rgb, lighter in the middle, if there is no original to go by. */
unsigned char *picture_plain(uint32_t rgb, int w, int h, int *out_len);

int picture_size(const unsigned char *file, int len, int *w, int *h);

/* Below, pixels are red, green, blue, alpha. */

/* A PNG or JPEG of someone's own, malloc'd: a plain background round the subject
 * is made clear, and empty edges are cut off. A large one
 * is made smaller. NULL if it can't be read or is more than 4096 wide or high. */
unsigned char *picture_open(const unsigned char *file, int len, int *w, int *h);

/* As it is in the file. */
unsigned char *picture_read(const unsigned char *file, int len, int *w, int *h);

/* src as large as fits in the middle of the box x, y, w, h of dst (dw wide). */
void picture_fit(unsigned char *dst, int dw, int x, int y, int w, int h, const unsigned char *src, int sw, int sh);

/* The battery, level 0 to 4, VC_CELL_W by VC_CELL_H. */
void picture_battery(unsigned char *dst, uint32_t rgb, int level);

/* As a PNG with a list of up to 256 colours, the kind the home screen's pages are meant to
 * have: a quarter of the memory there of one that spells out every dot. */
unsigned char *picture_png(const unsigned char *px, int w, int h, int *out_len);
#endif
