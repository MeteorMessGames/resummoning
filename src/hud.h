/* The original's stone character panel: 320 x 200, of which the top 72 lines always show. */
#ifndef HUD_H
#define HUD_H
#include "world.h"

enum { PANEL_W = 320, PANEL_H = 200, PANEL_MIN = 72 };

typedef struct {
    Image font;
    uint8_t width[128];
    uint8_t px[PANEL_W * PANEL_H];
} Hud;

int hud_open(Hud *h, const Game *g);
void hud_close(Hud *h);
/* over: slot to describe, or -1. held: slot being carried, not drawn in place, or -1. */
void hud_draw(Hud *h, World *w, int over, int held, const char *message);
int hud_text_width(const Hud *h, const char *s);

enum { HUD_NONE = -1, HUD_DOLL = 100, HUD_DISK, HUD_FACE, HUD_ATTACK, HUD_SPELL, HUD_BAR };
/* What is at panel pixel (x, y): a pack slot, or a value above. */
int hud_hit(Hud *h, World *w, int x, int y);
/* The slot an item goes to when put on the figure at x. */
int hud_doll_slot(const World *w, int item, int x);
#endif
