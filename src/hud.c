#include "hud.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* RESOURCE numbers. Positions are the original's: CODE.2 1f74:6bba and what it calls. */
enum { ART_PANEL = 3, ART_BLUE_GEM = 4, ART_GREEN_GEM = 5, ART_GOLD_BUTTON = 6, ART_SPELLS = 7, ART_DOLL = 8, ART_HILTS = 9,
       ART_BLADE = 10, ART_STAFF = 12, ART_CREST = 15, ART_DISK = 20, ART_BAG = 42, ART_ATTACK = 48, ART_FACE = 49, ART_FIST = 50,
       ART_MEMO = 51, ART_HAND = 54, ART_CASTING = 55, ART_SPELL_ICON = 69 };
enum { DOLL_X = 0, DOLL_Y = 72, DOLL_W = 96 };
enum { INIT_WORN_AT = 0x1D, INIT_MARBLE = 0x1EF, TEXT_LEVEL = 0x15, TEXT_WEIGHT = 0x81, TEXT_CAN_DO = 0x82, TEXT_DAMAGE = 0x83,
       TEXT_TWO_HANDS = 0x85 };

int hud_open(Hud *h, const Game *g)
{
    memset(h, 0, sizeof *h);
    h->why = -1;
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

/* Lists a picture, or words, for the window to draw. */
static HudPut *list(Hud *h, int id, int frame, int x, int y)
{
    HudPut *p = &h->put[h->puts < HUD_PUTS ? h->puts++ : HUD_PUTS - 1];
    *p = (HudPut){ .id = (int16_t)id, .frame = (int16_t)frame, .x = (int16_t)x, .y = (int16_t)y, .to = 1000 };
    return p;
}

/* The top or bottom rows of a picture only. */
static void put_rows(Hud *h, Game *g, int id, int x, int y, int from, int to)
{
    const Image *im = game_image(g, id);
    if (!im) return;
    if (h->painting) { HudPut *p = list(h, id, 0, x, y); p->from = (int16_t)from; p->to = (int16_t)to; return; }
    for (int r = from; r < to && r < tall(im); r++)
        for (int c = 0; c < im->w; c++) { int p = pixel(im, 0, c, r); if (p >= 0) dot(h, x + c, y + r, (uint8_t)p); }
}

static void put_image(Hud *h, const Image *im, int frame, int x, int y)
{
    if (!im) return;
    for (int r = 0; r < tall(im); r++)
        for (int c = 0; c < im->w; c++) { int p = pixel(im, frame, c, r); if (p >= 0) dot(h, x + c, y + r, (uint8_t)p); }
}

static void put(Hud *h, Game *g, int id, int frame, int x, int y)
{
    const Image *im = game_image(g, id);
    if (!h->painting) put_image(h, im, frame, x, y);
    else if (im) list(h, id, frame, x, y);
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
    if (h->painting) { HudPut *p = list(h, 0, 0, x, y); snprintf(p->words, sizeof p->words, "%s", s); return; }
    for (; *s; s++) { put_image(h, &h->font, glyph(*s), x, y); x += h->width[glyph(*s)]; }
}

/* CODE.2 1f74:6ec8: a changed attribute is followed by its normal value. The lettering has
 * its own digits for raised (from 1) and lowered (from 11), and a dot at '$'. */
static void stat(Hud *h, int x, int y, int now, int normal)
{
    char s[24], n[12];
    now = now < 0 ? 0 : now;
    normal = normal < 0 ? 0 : normal;
    snprintf(s, sizeof s, "%d", now);
    if (h->painting && now != normal) { /* there is less room than the original's narrow digits need */
        text(h, x + 4 - hud_text_width(h, s), y, s);
        h->put[h->puts - 1].tint = now < normal ? TINT_RED : TINT_BLUE;
        snprintf(n, sizeof n, "$%d", normal);
        text(h, x + 4, y, n);
        return;
    }
    if (now != normal) {
        for (char *p = s; *p; p++) *p = (char)(*p - '0' + (now < normal ? 11 : 1));
        x += 4 - hud_text_width(h, s);
        snprintf(n, sizeof n, "$%d", normal);
        strcat(s, n);
    }
    text(h, x, y, s);
}

/* TINT_GREY and TINT_RED keep how light each pixel is. */
void hud_text_tint(const Hud *h, Screen *s, int x, int y, const char *t, int tint)
{
    for (; *t; t++) {
        for (int r = 0; r < tall(&h->font); r++)
            for (int c = 0; c < h->font.w; c++) {
                int p = pixel(&h->font, glyph(*t), c, r);
                if (p < 0 || x + c < 0 || y + r < 0 || x + c >= s->w || y + r >= s->h) continue;
                if (tint != TINT_NONE) {
                    int soft = p >> 4 != 5, light = p & 15; /* its edges are brown */
                    p = tint == TINT_GREY ? (soft ? 3 : light + 2) : (soft ? 0x33 : 0x30 + light);
                }
                s->px[(y + r) * s->w + x + c] = (uint8_t)p;
            }
        x += h->width[glyph(*t)];
    }
}

void hud_text_on(const Hud *h, Screen *s, int x, int y, const char *t) { hud_text_tint(h, s, x, y, t, TINT_NONE); }

/* CODE.2 1f74:62ca: diagonal streaks. */
static void marble(Hud *h, const Game *g, int y, int x, int rows, int cols, int base)
{
    if (h->painting) return; /* the painted gems have them */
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
    if (!h->painting) put(h, w->game, ART_DOLL, 0, DOLL_X, DOLL_Y); /* else it stands on the painted wall */
    for (size_t i = 0; i < sizeof wear_order; i++) {
        int s = wear_order[i], x, y;
        const Image *im = w->pack[s] >= 0 && s != held ? worn(w, s, &x, &y) : NULL;
        if (!im) continue;
        if (h->painting) {
            list(h, w->game->art_worn + object_info(w->game, w->item[w->pack[s]].type)[OB_ICON], 0, DOLL_X + x, DOLL_Y + y)->flip = s == SLOT_RIGHT;
            continue;
        }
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
    int page = item_page(w, it) ? w->game->art_page + item_page(w, it) - 1 : 0;
    if (page && game_image(w->game, page)) { put(h, w->game, page, 0, 150, 138); return; }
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

/* Our addition, for Modern. The original only shows the two numbers. */
int hud_why(const World *w, int a, char line[WHY_MAX][WHY_LEN])
{
    static const char *const name[ATTRIBUTES] = { "Strength", "Agility", "Endurance", "Accuracy", "Talent", "Power" };
    const Magic *m = &w->magic;
    int n = 0, load = a == AGILITY ? hero_agility(w) - m->attribute[AGILITY] : 0, rage = 0;
    if (m->timer[T_RAGE]) rage = a == STRENGTH || a == ENDURANCE ? 2 : a == AGILITY ? -2 : 0;
    int tired = a == ENDURANCE ? w->fight.tired : 0, gear = w->story.gear[a];
    if (!load && !rage && !tired && !gear && !m->timer[a]) return 0;
    snprintf(line[n++], WHY_LEN, "%s %d, normally %d", name[a], hero_now(w, a), hero_normal(w, a));
    if (load > 0) snprintf(line[n++], WHY_LEN, "+%d light load", load);
    int carried = pack_weight(w);
    if (load < 0) snprintf(line[n++], WHY_LEN, "%d too heavy: %d.%d of %d kg", load, carried / 2, carried % 2 * 5, m->attribute[STRENGTH] * 5);
    if (tired) snprintf(line[n++], WHY_LEN, "-%d tired, passes with time", tired);
    if (rage) snprintf(line[n++], WHY_LEN, "%+d battle rage", rage);
    if (gear) snprintf(line[n++], WHY_LEN, "+%d worn gear", gear);
    if (m->timer[a]) snprintf(line[n++], WHY_LEN, "+2 magic, wears off");
    return n;
}

int hud_stat_at(const Hud *h, int x, int y)
{
    if (h->page || x < 194 || x >= 304 || y < 86 || y >= 116) return -1;
    return (y - 86) / 10 + (x >= 249 ? 3 : 0);
}

static void attack_buttons(Hud *h, World *w)
{
    for (int hand = 0; hand < 2; hand++) { /* right hand on top */
        int it = w->pack[hand ? SLOT_LEFT : SLOT_RIGHT], y = 23 + 26 * hand;
        const uint8_t *o = it >= 0 ? object_info(w->game, w->item[it].type) : NULL;
        for (int i = 0; i < 3; i++) {
            int x = 187 + 25 * i, act = !o ? (i ? 255 : 8) : attack_action(w, hand, i);
            put(h, w->game, ART_GOLD_BUTTON, 0, x, 18 + 26 * hand);
            if (act >= 100 && act != 255) act = (act - 100) / 10 + 1; /* CODE.2 1f74:4c30 */
            if (!o && !i) put(h, w->game, ART_FIST, !hand, x + 4, y);
            if (act != 255) put(h, w->game, ART_ATTACK, act, x + 4, y);
            if (w->fight.cool[hand] && act != 255 && h->painting) list(h, ART_GOLD_BUTTON, 0, x, 18 + 26 * hand)->dark = 1;
            else if (w->fight.cool[hand] && act != 255) /* not ready yet: every other dot goes dark */
                for (int r = 0; r < 24; r++) for (int c = (r + 1) & 1; c < 24; c += 2) dot(h, x + c, 18 + 26 * hand + r, 0);
        }
    }
}

static void spell_buttons(Hud *h, World *w)
{
    const Magic *m = &w->magic;
    uint8_t s[SPELL_LEN];
    if (m->casting) { /* CODE.2 1f74:5c74 */
        spell_signs(w, m->spell, s);
        put(h, w->game, ART_CASTING, 0, 262, 18);
        put(h, w->game, ART_HAND, m->blank || !m->sign ? 0 : s[m->sign - 1] + 1, 270, 29);
        return;
    }
    put(h, w->game, ART_SPELLS, 0, 262, 18);
    for (int i = 0; i < CLASSES; i++) {
        int k = m->chosen[i], x = 266 + 25 * (i % 2), y = 23 + 26 * (i / 2);
        if (m->ready[i * 10 + k]) put(h, w->game, ART_SPELL_ICON + i, k, x, y);
        else if (!h->painting) put(h, w->game, ART_FACE, 1, x, y);
    }
}

void hud_draw(Hud *h, World *w, int over, int held, const char *say)
{
    const Game *g = w->game;
    Game *gm = w->game;
    char s[160];
    memset(h->px, 0, sizeof h->px);
    h->puts = 0;
    put(h, gm, ART_PANEL, 0, 0, 0);
    put(h, gm, g->art_portrait + hero_portrait(w), 0, 2, 18);
    put(h, gm, ART_HILTS, 0, 52, 18);
    put(h, gm, ART_HILTS, 1, 89, 18);
    const Magic *m = &w->magic;
    int bled = m->health_max > 0 ? 40 - (m->health * 40 + m->health_max - 1) / m->health_max : 40;
    put_rows(h, gm, ART_BLADE + 1, 57, 26, 40 - bled, 40);
    put_rows(h, gm, ART_BLADE, 57, 26, 0, 40 - bled);
    int gone = m->points_max > 0 ? 40 - (m->points * 40 + m->points_max - 1) / m->points_max : 40;
    put_rows(h, gm, ART_STAFF + 1, 92, 26, 0, gone); /* spent */
    put_rows(h, gm, ART_STAFF, 92, 26, gone, 40);
    int load = pack_weight(w), full = load * 5 / (w->magic.attribute[STRENGTH] * 10);
    put(h, gm, ART_BAG + (full > 5 ? 5 : full), 0, 62, 35);
    for (int i = 0; i < SHELF_MAX; i++) {
        int it = w->pack[shelf_slot(w, i)];
        if (it < 0 || shelf_slot(w, i) == held) continue;
        const Image *im = game_image(gm, g->art_icon + item_icon(w, it));
        if (im) put(h, gm, g->art_icon + item_icon(w, it), 0, 105 + 20 * (i % 4), 21 + 20 * (i / 4) + 16 - tall(im));
    }
    attack_buttons(h, w);
    spell_buttons(h, w);
    draw_doll(h, w, held);

    put(h, gm, ART_GREEN_GEM, 0, 186, 72);
    marble(h, g, 80, 194, 40, 108, 0x70);
    static const char *const attribute[6] = { "st:", "ag:", "en:", "ac:", "tl:", "pw:" };
    for (int i = 0; i < 6 && h->page == 0; i++) {
        text(h, 198 + 54 * (i / 3), 87 + 10 * (i % 3), attribute[i]);
        stat(h, 228 + 54 * (i / 3), 87 + 10 * (i % 3), hero_now(w, i), hero_normal(w, i));
    }
    static const char *const arms[WEAPONS] = { "Blades", "Axes", "Spears", "Bows" };
    for (int i = 0; i < 4 && h->page > 0; i++) {
        text(h, 198, 82 + 9 * i, h->page == 1 ? message(w, 0x2A + i, s, sizeof s) : arms[i]);
        snprintf(s, sizeof s, "%d", h->page == 1 ? m->skill[i] : hero_skill(w, i));
        text(h, 284, 82 + 9 * i, s);
    }
    put(h, gm, ART_BLUE_GEM, 0, 102, 128);
    marble(h, g, 136, 110, 56, 192, 0x80);
    if (held >= 0) over = held;
    char why[WHY_MAX][WHY_LEN];
    int lines;
    if (over >= 0 && over < PACK_MAX && w->pack[over] >= 0) describe(h, w, over);
    else if (h->why >= 0 && (lines = hud_why(w, h->why, why)) > 0) for (int i = 0; i < lines; i++) text(h, 118, 146 + 10 * i, why[i]);
    else {
        if (!h->painting) put(h, gm, ART_CREST, 0, 228, 139);
        text(h, 118, 148, message(w, TEXT_LEVEL + (w->fight.level > 12 ? 11 : w->fight.level - 1), s, sizeof s));
        kilograms(load, s, sizeof s);
        text(h, 118, 158, s);
        snprintf(s, sizeof s, "EXP: %d", (int)m->exp);
        text(h, 209, 184, s);
        snprintf(s, sizeof s, "Magic: %d/%d", (int)m->points, (int)m->points_max);
        text(h, 118, 168, s);
        snprintf(s, sizeof s, "Health: %d/%d%s", (int)m->health, (int)m->health_max, w->fight.poisoned ? " poisoned" : "");
        text(h, 118, 176, s);
        snprintf(s, sizeof s, "Armour: %d", hero_armour(w));
        text(h, 118, 184, s);
    }
    put(h, gm, ART_DISK, 0, 284, 139);
    if (say && *say) text(h, 5, 4, say);
    if (w->shelf_page || shelf_more(w)) { snprintf(s, sizeof s, "%d/2", w->shelf_page + 1); text(h, 136, 121, s); }
}

int hud_hit(Hud *h, World *w, int x, int y)
{
    (void)h;
    if (x < 0 || y < 0 || x >= PANEL_W || y >= PANEL_H) return HUD_NONE;
    if (y < 18) return HUD_BAR;
    if (x >= 103 && x < 183 && y >= 19 && y < 119) return shelf_slot(w, (y - 19) / 20 * 4 + (x - 103) / 20);
    if (y < 72) return x < 50 ? HUD_FACE : x < 187 ? HUD_BAR : x < 262 ? HUD_ATTACK : HUD_SPELL + (x >= 287) + 2 * (y >= 44);
    if (x >= 282 && x < 302 && y >= 137 && y < 153) return HUD_DISK;
    if (x >= 190 && x < 306 && y >= 76 && y < 124) return HUD_STATS;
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

/* ---- Memorising. CODE.2 0048:591c ---- */

int hud_memo_sign(const World *w, int k)
{
    for (int i = 0; i < HANDS; i++) if (w->magic.hands[i] && k-- == 0) return i;
    return -1;
}

static int known_spells(const World *w, uint8_t *list)
{
    int n = 0;
    for (int i = 0; i < 36; i++) if (w->magic.known[i]) list[n++] = (uint8_t)i;
    return n;
}

static int list_step(int n) { return n > 14 ? 256 / n : 18; }

void hud_memorise(Hud *h, World *w, const uint8_t *signs, int n, int list, uint8_t *px, uint8_t *solid)
{
    /* Borrows the panel's pixels: the panel is drawn afresh every time. */
    const Image *back = game_image(w->game, ART_MEMO);
    memset(h->px, 0, sizeof h->px);
    h->painting = 0;
    put(h, w->game, ART_MEMO, 0, 0, 0);
    for (int k = 0, i; (i = hud_memo_sign(w, k)) >= 0; k++) {
        char key[2] = { (char)('A' + k), 0 };
        put(h, w->game, ART_HAND, i + 1, 0x49 + 32 * (k % 6), 7 + 33 * (k / 6));
        text(h, 0x59 + 32 * (k % 6), 7 + 33 * (k / 6) + 25, key);
    }
    for (int i = 0; i < n; i++) put(h, w->game, ART_HAND, signs[i] + 1, 150 - 16 * n + 32 * i, 75);
    if (list) {
        uint8_t s[SPELLS];
        int count = known_spells(w, s);
        for (int i = 0; i < count; i++) put(h, w->game, ART_SPELL_ICON + s[i] / 10, s[i] % 10, 22 + i * list_step(count), 110);
    }
    memcpy(px, h->px, MEMO_W * MEMO_H);
    for (int y = 0; y < MEMO_H; y++)
        for (int x = 0; x < MEMO_W; x++)
            solid[y * MEMO_W + x] = (back && pixel(back, 0, x, y) >= 0) || px[y * MEMO_W + x];
}

int hud_memo_hit(const World *w, int list, int x, int y)
{
    if (x >= 22 && x < 54 && y >= 31 && y < 50) return MEMO_CLOSE;
    if (x >= 285 && x < 306 && y >= 79 && y < 100) return MEMO_BACK;
    if (x >= 18 && x < 282 && y >= 75 && y < 107) return MEMO_DONE;
    if (x >= 73 && x < 265 && y >= 7 && y < 73) return hud_memo_sign(w, (y - 7) / 33 * 6 + (x - 73) / 32);
    if (list && y >= 110 && y < 126 && x >= 22) {
        uint8_t s[SPELLS];
        int count = known_spells(w, s), k = count ? (x - 22) / list_step(count) : 0;
        if (k < count) return MEMO_SPELL + s[k];
    }
    return MEMO_NONE;
}
