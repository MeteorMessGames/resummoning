/* The player's saves as one list: named ones, as the original keeps them, the two the game makes itself, and the original's own. */
#ifndef SAVES_H
#define SAVES_H
#include "ogsave.h"

enum { NAMED_MAX = 100, SAVES_MAX = NAMED_MAX + 2 + OG_SLOTS + 1 };
enum { SAVE_NEW, SAVE_NAMED, SAVE_AUTO, SAVE_QUICK, SAVE_OLD }; /* NEW: the line that adds one */
typedef struct { int kind, slot; SaveInfo info; } Save;

/* Newest first. own: only the named ones. dir ends with its separator; folder is the player's copy of the game. Returns how many. */
int saves_list(const char *dir, const char *folder, int own, Save *out);
void saves_path(const char *dir, const Save *s, char *out, size_t n);
int saves_free(const char *dir);                          /* a slot not in use, or -1 */
int saves_named(const Save *s, int n, const char *name);  /* which one has that name, or -1 */
#endif
