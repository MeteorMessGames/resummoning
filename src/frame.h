/* The original's own way of drawing a menu: a vine frame with a skull in each corner, round black glass. */
#ifndef FRAME_H
#define FRAME_H
#include "game.h"

enum { CLEAR = 254, OUTLINE_BLUE = 0x86 }; /* CLEAR: see-through, as in most of the art */

/* cols x rows blocks of 8 x 8, at least 4 x 4. seed picks the leaves and where the glass shines. */
void frame_draw(Screen *s, Game *g, int x, int y, int cols, int rows, unsigned seed);
void frame_glass(Screen *s, const Game *g, int x, int y, int w, int h, unsigned seed);
void frame_tag(Screen *s, const Game *g, int x, int y, int w, int h, int bright); /* a small plain box in the same colours */
void frame_outline(Screen *s, int x, int y, int w, int h, int colour); /* round a chosen line */
void frame_underline(Screen *s, const Game *g, int x, int y, int w);
void frame_picture(Screen *s, Game *g, int id, int x, int y); /* also those stored a line at a time */
#endif
