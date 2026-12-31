/* The original's picture effects, drawn over the last view of the dungeon while the game waits. */
#ifndef EFFECTS_H
#define EFFECTS_H
#include "game.h"

/* The original's own number and one, for those in a vine frame; then a flash for each kind of sphere. */
enum { EFFECT_NONE, EFFECT_FALL = 3, EFFECT_SEALS = 9, EFFECT_SPHERE = 32 };

int effect_ticks(int effect);                          /* how long, in clock ticks */
int effect_framed(int effect, int *w, int *h);         /* 1 if it has a frame, and the size inside it */
/* t: ticks since it began. (x, y): where the picture or the flash goes. */
void effect_draw(Screen *s, Game *g, int effect, double t, int x, int y);
#endif
