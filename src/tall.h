/* What the original's screens of 320 by 400 are drawn with, whose pixels are half as high as they are wide:
 * the large lettering, vines, and pictures stored a line at a time. */
#ifndef TALL_H_
#define TALL_H_
#include "game.h"

enum { TALL_W = 320, TALL_H = 400, TALL_GOLD = 0x50 /* the lettering's colours */, TALL_VINES = 21 /* from INIT's first word */ };
typedef struct { Game *game; Image big; uint8_t big_w[128];
    int ink;                     /* the sixteen colours tall_tell writes in */ } Tall;

int tall_open(Tall *p, Game *g, int font); /* 0 on success. Font 0 is the large one */
void tall_close(Tall *p);
int tall_wide(const Tall *p, const char *t);
void tall_letters(const Tall *p, Screen *s, int x, int y, const char *t, int base);
int tall_tell(const Tall *p, Screen *s, const char *t, int middle, int x, int y, int w);
void tall_lines(const Tall *p, Screen *s, int id, int x, int y, int up, int back);
void tall_vines(const Tall *p, Screen *s, int row, int col, int rows, int cols, int glass);
#endif
