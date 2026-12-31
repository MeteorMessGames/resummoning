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
void rules_weigh(World *w, int level, int row, int col, int by);
void rules_open_gate(World *w, int row, int col);
int rules_free_slot(const World *w);
#endif
