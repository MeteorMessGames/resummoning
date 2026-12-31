/* What world.c shares with magic.c. */
#ifndef RULES_H
#define RULES_H
#include "world.h"
void rules_say(World *w, const char *s);
void rules_text(World *w, uint32_t id, const char *name); /* fills in one %s or %q */
uint32_t rules_roll(World *w);
int rules_new_item(World *w, int type);
void rules_free_item(World *w, int item);
void rules_put_item(World *w, int level, int row, int col, int item);
void rules_let_fall(World *w, int level, int row, int col, int item); /* the same, but sewage swallows it */
int rules_hero_weight(const World *w);
void rules_travel(World *w, int level, int row, int col); /* the hero, with their weight */
void rules_land(World *w);            /* they stop levitating */
void rules_weigh(World *w, int level, int row, int col, int by);
void rules_script(World *w, int n);   /* a level's own script, as plates and levers run */
void rules_open_gate(World *w, int row, int col);
int rules_sphere(World *w, int item, int row, int col);   /* a sphere hits (row, col): 1 if it was a barrier's own, and both are gone */
int rules_free_slot(const World *w);
void rules_numbers(World *w, uint32_t id, int a, int b);  /* a message with one or two %d */
int rules_portal(World *w, int *row, int *col);           /* 1 if there is a working portal; gives where it leads */
int rules_portal_turn(World *w, int row, int col);         /* eighths it turns what goes through */
/* Sends an item through the air from map pixel (x, y). 0 if it could not. */
int rules_throw(World *w, int item, int x, int y, int dir, int range, int power, int by_hero, int arrow);
#endif
