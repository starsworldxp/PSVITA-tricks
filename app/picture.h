/* The battery, drawn. */
#ifndef PICTURE_H
#define PICTURE_H
#include <stdint.h>

/* Level 0 to 4, VC_CELL_W by VC_CELL_H dots of red, green, blue, alpha. */
void picture_battery(unsigned char *dst, uint32_t rgb, int level);
#endif
