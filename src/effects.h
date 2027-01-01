/* The original's picture effects, drawn over the last view of the dungeon while the game waits. */
#ifndef EFFECTS_H
#define EFFECTS_H
#include "game.h"

/* The original's own number and one, for those in a vine frame; then a flash for each kind of sphere. */
enum { EFFECT_NONE, EFFECT_DOWN, EFFECT_UP, EFFECT_FALL, EFFECT_GHOST, EFFECT_PRISONER, EFFECT_GATES = 7, EFFECT_ARMOURER, EFFECT_SEALS, EFFECT_MEND, EFFECT_DJINN,
       EFFECT_ANTIDOTE, EFFECT_SMITH = 14, EFFECT_COBBLER, EFFECT_BLADE,
       EFFECT_DOWN_UNSEEN, EFFECT_UP_UNSEEN /* an invisible hero on a ladder */, EFFECT_SPHERE = 32 };

int effect_known(int effect);                          /* 1 for a picture in a frame that can be shown */
int effect_ticks(int effect);                          /* how long, in clock ticks */
int effect_framed(int effect, int *w, int *h);         /* 1 if it has a frame, and the size inside it */
/* t: ticks since it began. (x, y): where the picture or the flash goes. */
void effect_draw(Screen *s, Game *g, int effect, double t, int x, int y);
/* What effect_draw would put down then, from the place inside the frame, for a window that has painted pictures.
 * Returns how many, or 0 for an effect that can not be shown that way. */
typedef struct { int id, frame, x, y, mirror, left, right; /* nothing of it shows outside left to right */
                 int top, dark, pic, how, phase; } EffectPut; /* or above line top. dark: all black. The rest is for effect_bend */
enum { EFFECT_PUTS = 12 };
/* How far line `line` of it is pushed to the right, and whether that changes little by little from line to line. */
int effect_bent(const EffectPut *p); /* 1 if any line of it is pushed aside */
int effect_bend(const EffectPut *p, int line, int *smooth);
int effect_list(const Game *g, int effect, double t, EffectPut out[EFFECT_PUTS]);
#endif
