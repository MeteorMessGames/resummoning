/* Reads the original game's own saves, SAVES/D2nn.SAV. Never writes them. Format: docs/formats.md */
#ifndef OGSAVE_H
#define OGSAVE_H
#include "world.h"

enum { OG_SLOTS = 100, OG_NAME = 51 };
typedef struct { int slot, level, face; double played; char name[OG_NAME], hero[HERO_NAME]; } OgSave;

/* The saves in the player's game folder, last slot first, as the original lists them. Returns how many. */
int og_list(const char *folder, OgSave *out, int max);
/* Replaces the world with that save. 0 on success; a failed load changes nothing. */
int og_load(World *w, const char *folder, int slot);
#endif
