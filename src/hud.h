/* The original's stone character panel: 320 x 200, of which the top 72 lines always show. */
#ifndef HUD_H
#define HUD_H
#include "world.h"

enum { PANEL_W = 320, PANEL_H = 200, PANEL_MIN = 72 };

/* One thing on the panel, for a window that draws it from painted pictures: a picture, or words when id is 0. */
enum { HUD_PUTS = 200 };
typedef struct {
    int16_t id, frame, x, y;    /* RESOURCE number; panel pixels */
    int16_t from, to;           /* only these rows of it */
    uint8_t flip, dark, tint;   /* dark: it can not be used yet */
    char words[96];
} HudPut;

typedef struct {
    Image font;
    uint8_t width[128];
    uint8_t px[PANEL_W * PANEL_H];
    int page;                   /* the green gem: 0 attributes, 1 magic skills, 2 weapon skills */
    int painting;               /* hud_draw lists what there is in put[] instead of drawing it */
    int puts;
    HudPut put[HUD_PUTS];
    int why;                    /* attribute to explain on the blue gem, or -1 */
} Hud;

int hud_open(Hud *h, const Game *g);
void hud_close(Hud *h);
/* over: slot to describe, or -1. held: slot being carried, not drawn in place, or -1. */
void hud_draw(Hud *h, World *w, int over, int held, const char *message);
enum { WHY_MAX = 5, WHY_LEN = 64 };
int hud_why(const World *w, int attribute, char line[WHY_MAX][WHY_LEN]); /* what changed it: lines, 0 if nothing */
int hud_stat_at(const Hud *h, int x, int y);    /* attribute at this place on the panel, or -1 */
int hud_text_width(const Hud *h, const char *s);
void hud_text_on(const Hud *h, Screen *s, int x, int y, const char *text); /* the game's lettering on the dungeon view */
enum { TINT_NONE, TINT_GREY, TINT_RED, TINT_BLUE /* only in sharp lettering */ };
void hud_text_tint(const Hud *h, Screen *s, int x, int y, const char *text, int tint);

enum { HUD_NONE = -1, HUD_DOLL = 100, HUD_DISK, HUD_FACE, HUD_ATTACK, HUD_BAR, HUD_STATS, HUD_SPELL = 110 /* + class */ };
/* The screen for memorising spells, 320 x 128. Fills in which pixels are solid.
 * list: also show the spells the hero knows (Modern). */
enum { MEMO_W = 320, MEMO_H = 128 };
void hud_memorise(Hud *h, World *w, const uint8_t *signs, int n, int list, uint8_t *px, uint8_t *solid);
enum { MEMO_NONE = -1, MEMO_CLOSE = 100, MEMO_BACK, MEMO_DONE, MEMO_SPELL = 200 /* + spell */ };
/* What is there: a hand sign, or a value above. */
int hud_memo_hit(const World *w, int list, int x, int y);
/* The hand sign shown in place k, or -1. */
int hud_memo_sign(const World *w, int k);

/* What is at panel pixel (x, y): a pack slot, or a value above. */
int hud_hit(Hud *h, World *w, int x, int y);
/* The slot an item goes to when put on the figure at x. */
int hud_doll_slot(const World *w, int item, int x);
#endif
