#include "hud.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* RESOURCE numbers. Positions are the original's: CODE.2 1f74:6bba and what it calls. */
enum { ART_PANEL = 3, ART_BLUE_GEM = 4, ART_GREEN_GEM = 5, ART_GOLD_BUTTON = 6, ART_SPELLS = 7, ART_DOLL = 8, ART_HILTS = 9,
       ART_BLADE = 10, ART_STAFF = 12, ART_CREST = 15, ART_DISK = 20, ART_BAG = 42, ART_ATTACK = 48, ART_FIST = 50 };
enum { DOLL_X = 0, DOLL_Y = 72, DOLL_W = 96, HERO_PORTRAIT = 83 };
enum { INIT_WORN_AT = 0x1D, INIT_MARBLE = 0x1EF, TEXT_LEVEL = 0x15, TEXT_WEIGHT = 0x81, TEXT_CAN_DO = 0x82, TEXT_DAMAGE = 0x83,
       TEXT_TWO_HANDS = 0x85 };
/* No character generator yet: an even-handed beginner. */
enum { START_ATTRIBUTE = 15 };

int hud_open(Hud *h, const Game *g)
{
    memset(h, 0, sizeof *h);
    return font_load(&g->res, 1, &h->font, h->width);
}

void hud_close(Hud *h) { image_free(&h->font); }

static void dot(Hud *h, int x, int y, uint8_t c) { if (x >= 0 && y >= 0 && x < PANEL_W && y < PANEL_H) h->px[y * PANEL_W + x] = c; }

/* Large pictures are stored as a frame per line. */
static int tall(const Image *im) { return im->h == 1 ? im->frames : im->h; }

static int pixel(const Image *im, int frame, int x, int y)
{
    if (x < 0 || y < 0 || x >= im->w || y >= tall(im)) return -1;
    if (im->h > 1 && frame >= im->frames) return -1;
    int c = im->pixels[((im->h == 1 ? 0 : frame * im->h) + y) * im->w + x];
    return c == im->transparent ? -1 : c;
}

static void put(Hud *h, const Image *im, int frame, int x, int y)
{
    if (!im) return;
    for (int r = 0; r < tall(im); r++)
        for (int c = 0; c < im->w; c++) { int p = pixel(im, frame, c, r); if (p >= 0) dot(h, x + c, y + r, (uint8_t)p); }
}

static int glyph(char c) { return (unsigned char)c < 128 ? c : '?'; }

int hud_text_width(const Hud *h, const char *s)
{
    int w = 0;
    for (; *s; s++) w += h->width[glyph(*s)];
    return w;
}

static void text(Hud *h, int x, int y, const char *s)
{
    for (; *s; s++) { put(h, &h->font, glyph(*s), x, y); x += h->width[glyph(*s)]; }
}

/* CODE.2 1f74:62ca: diagonal streaks. */
static void marble(Hud *h, const Game *g, int y, int x, int rows, int cols, int base)
{
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) dot(h, x + c, y + r, (uint8_t)(base + g->init[INIT_MARBLE + (r + c) % 254]));
}

/* Picture of a worn or held item and where it goes on the figure. CODE.2 1f74:50b2 */
static const Image *worn(const World *w, int slot, int *x, int *y)
{
    int icon = object_info(w->game, w->item[w->pack[slot]].type)[OB_ICON];
    const Image *im = game_image(w->game, w->game->art_worn + icon);
    if (!im || INIT_WORN_AT + 2 * icon + 1 >= INIT_MARBLE) return NULL;
    *y = w->game->init[INIT_WORN_AT + 2 * icon];
    *x = w->game->init[INIT_WORN_AT + 2 * icon + 1];
    if (slot == SLOT_RIGHT) *x = DOLL_W - *x - im->w;
    return im;
}

static const uint8_t wear_order[] = { SLOT_BACK, SLOT_BODY, SLOT_FEET, SLOT_NECK, SLOT_HEAD, SLOT_GLOVES, SLOT_RIGHT, SLOT_LEFT };

static int worn_pixel(const Image *im, int slot, int x, int y) { return pixel(im, 0, slot == SLOT_RIGHT ? im->w - 1 - x : x, y); }

static void draw_doll(Hud *h, World *w, int held)
{
    put(h, game_image(w->game, ART_DOLL), 0, DOLL_X, DOLL_Y);
    for (size_t i = 0; i < sizeof wear_order; i++) {
        int s = wear_order[i], x, y;
        const Image *im = w->pack[s] >= 0 && s != held ? worn(w, s, &x, &y) : NULL;
        if (!im) continue;
        for (int r = 0; r < tall(im); r++)
            for (int c = 0; c < im->w; c++) {
                int p = worn_pixel(im, s, c, r);
                if (p >= 0 && x + c < DOLL_W) dot(h, DOLL_X + x + c, DOLL_Y + y + r, (uint8_t)p);
            }
    }
}

static char *message(const World *w, uint32_t id, char *out, size_t n)
{
    char *t = text_load(&w->game->text, id);
    snprintf(out, n, "%s", t ? t : "");
    free(t);
    return out;
}

/* Item weights are in half kilograms. */
static void kilograms(int weight, char *out, size_t n) { snprintf(out, n, "%d.%d kg.", weight / 2, weight % 2 * 5); }

static void describe(Hud *h, World *w, int slot)
{
    int it = w->pack[slot], line = 148;
    const uint8_t *o = object_info(w->game, w->item[it].type);
    char s[200], t[80], u[80];
    item_name(w, it, s, sizeof s);
    text(h, 118, line, s);
    kilograms(item_weight(w, it), t, sizeof t);
    snprintf(s, sizeof s, "%s%s", message(w, TEXT_WEIGHT, u, sizeof u), t);
    text(h, 118, line += 10, s);
    if (o[OB_KIND] & 0x40) { /* CODE.2 1f74:3713 */
        int a = ((o[6] >> 4) + 1) * ((o[6] & 15) + 1), b = ((o[7] >> 4) + 1) * ((o[7] & 15) + 1);
        if (b > a) a = b;
        if (a > 1) {
            snprintf(s, sizeof s, "%s%d%s", message(w, TEXT_CAN_DO, t, sizeof t), a, message(w, TEXT_DAMAGE, u, sizeof u));
            text(h, 118, line += 10, s);
        }
    }
    if (o[OB_KIND] & 0x80) text(h, 118, line += 10, message(w, TEXT_TWO_HANDS, s, sizeof s));
    if (o[OB_HOLDS]) {
        int n = 0;
        for (int i = w->item[it].inside; i >= 0; i = w->item[i].next) n++;
        snprintf(s, sizeof s, n ? "Holds %d. Right-click empties it" : "Empty", n);
        text(h, 118, line += 10, s);
    }
}

static void attack_buttons(Hud *h, World *w)
{
    for (int hand = 0; hand < 2; hand++) { /* right hand on top */
        int it = w->pack[hand ? SLOT_LEFT : SLOT_RIGHT], y = 23 + 26 * hand;
        const uint8_t *o = it >= 0 ? object_info(w->game, w->item[it].type) : NULL;
        for (int i = 0; i < 3; i++) {
            int x = 187 + 25 * i, act = !o ? (i ? 255 : 8) : i == 2 ? 0 : o[4 + i];
            put(h, game_image(w->game, ART_GOLD_BUTTON), 0, x, 18 + 26 * hand);
            if (act >= 100 && act != 255) act = (act - 100) / 10 + 1; /* CODE.2 1f74:4c30 */
            if (!o && !i) put(h, game_image(w->game, ART_FIST), !hand, x + 4, y);
            if (act != 255) put(h, game_image(w->game, ART_ATTACK), act, x + 4, y);
        }
    }
}

void hud_draw(Hud *h, World *w, int over, int held, const char *say)
{
    const Game *g = w->game;
    Game *gm = w->game;
    char s[160];
    memset(h->px, 0, sizeof h->px);
    put(h, game_image(gm, ART_PANEL), 0, 0, 0);
    put(h, game_image(gm, g->art_portrait + HERO_PORTRAIT), 0, 2, 18);
    put(h, game_image(gm, ART_HILTS), 0, 52, 18);
    put(h, game_image(gm, ART_BLADE), 0, 57, 26);
    put(h, game_image(gm, ART_HILTS), 1, 89, 18);
    put(h, game_image(gm, ART_STAFF), 0, 92, 26);
    int load = pack_weight(w), full = load * 5 / (START_ATTRIBUTE * 10);
    put(h, game_image(gm, ART_BAG + (full > 5 ? 5 : full)), 0, 62, 35);
    for (int i = 0; i < SHELF_MAX; i++) {
        int it = w->pack[shelf_slot(w, i)];
        if (it < 0 || shelf_slot(w, i) == held) continue;
        const Image *im = game_image(gm, g->art_icon + object_info(g, w->item[it].type)[OB_ICON]);
        if (im) put(h, im, 0, 105 + 20 * (i % 4), 21 + 20 * (i / 4) + 16 - tall(im));
    }
    attack_buttons(h, w);
    put(h, game_image(gm, ART_SPELLS), 0, 262, 18);
    draw_doll(h, w, held);

    put(h, game_image(gm, ART_GREEN_GEM), 0, 186, 72);
    marble(h, g, 80, 194, 40, 108, 0x70);
    static const char *const attribute[6] = { "st:", "ag:", "en:", "ac:", "tl:", "pw:" };
    for (int i = 0; i < 6; i++) {
        snprintf(s, sizeof s, "%d", START_ATTRIBUTE);
        text(h, 198 + 54 * (i / 3), 87 + 10 * (i % 3), attribute[i]);
        text(h, 228 + 54 * (i / 3), 87 + 10 * (i % 3), s);
    }
    put(h, game_image(gm, ART_BLUE_GEM), 0, 102, 128);
    marble(h, g, 136, 110, 56, 192, 0x80);
    if (held >= 0) over = held;
    if (over >= 0 && over < PACK_MAX && w->pack[over] >= 0) describe(h, w, over);
    else {
        put(h, game_image(gm, ART_CREST), 0, 228, 139);
        text(h, 118, 148, message(w, TEXT_LEVEL, s, sizeof s));
        kilograms(load, s, sizeof s);
        text(h, 118, 158, s);
        text(h, 209, 184, "EXP: 0");
    }
    put(h, game_image(gm, ART_DISK), 0, 284, 139);
    if (say && *say) text(h, 5, 4, say);
    if (w->shelf_page || shelf_more(w)) { snprintf(s, sizeof s, "%d/2", w->shelf_page + 1); text(h, 136, 121, s); }
}

int hud_hit(Hud *h, World *w, int x, int y)
{
    (void)h;
    if (x < 0 || y < 0 || x >= PANEL_W || y >= PANEL_H) return HUD_NONE;
    if (y < 18) return HUD_BAR;
    if (x >= 103 && x < 183 && y >= 19 && y < 119) return shelf_slot(w, (y - 19) / 20 * 4 + (x - 103) / 20);
    if (y < 72) return x < 50 ? HUD_FACE : x < 187 ? HUD_BAR : x < 262 ? HUD_ATTACK : HUD_SPELL;
    if (x >= 282 && x < 302 && y >= 137 && y < 153) return HUD_DISK;
    if (x >= DOLL_X + DOLL_W) return HUD_NONE;
    for (int i = (int)sizeof wear_order - 1; i >= 0; i--) {
        int s = wear_order[i], ix, iy;
        const Image *im = w->pack[s] >= 0 ? worn(w, s, &ix, &iy) : NULL;
        if (im && worn_pixel(im, s, x - DOLL_X - ix, y - DOLL_Y - iy) >= 0) return s;
    }
    return HUD_DOLL;
}

int hud_doll_slot(const World *w, int item, int x)
{
    int kind = object_info(w->game, w->item[item].type)[OB_KIND] & 0x3F;
    if (kind == 7 && w->pack[SLOT_BACK] >= 0) return SLOT_BACK; /* an arrow, into the quiver */
    if (kind < 6) return SLOT_HEAD + kind;
    return x < DOLL_X + DOLL_W / 2 ? SLOT_RIGHT : SLOT_LEFT;
}
