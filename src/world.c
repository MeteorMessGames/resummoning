#include "rules.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* Messages in the player's TEXT file. */
enum { TEXT_LEVER_STUCK = 0x86, TEXT_FITS_NOTHING = 0x87, TEXT_DOES_NOT_FIT = 0x8F, TEXT_TWO_HANDS = 0x85, TEXT_WOULD_LOSE = 0x72 };
enum { SEAL = 192, SEALS = 6, SPHERE = 201, ALTAR = 0x28 }; /* Seal One; the first active sphere, the others 2 further on */

static int script_depth;
static void run_script(World *w, int n);

const uint8_t *object_info(const Game *g, int type)
{
    return g->objects + 4 + 15 * (type >= 0 && type < g->object_count ? type : 0);
}

static const uint8_t *info(const World *w, int item) { return object_info(w->game, w->item[item].type); }

/* A TEXT message with one or two %d. */
void rules_numbers(World *w, uint32_t id, int a, int b)
{
    char *t = text_load(&w->game->text, id), out[sizeof w->say];
    size_t n = 0;
    int k = 0;
    for (const char *p = t ? t : ""; *p && n + 12 < sizeof out;) {
        if (p[0] != '%' || p[1] != 'd') { out[n++] = *p++; continue; }
        n += (size_t)snprintf(out + n, sizeof out - n, "%d", k++ ? b : a);
        p += 2;
    }
    out[n] = 0;
    if (t) snprintf(w->say, sizeof w->say, "%s", out);
    free(t);
}

void rules_say(World *w, const char *s) { snprintf(w->say, sizeof w->say, "%s", s); }

/* A TEXT message with at most one %s or %q, filled in with a name. */
void rules_text(World *w, uint32_t id, const char *name)
{
    char *t = text_load(&w->game->text, id);
    if (!t) return;
    char *p = strstr(t, "%s");
    if (!p) p = strstr(t, "%q");
    if (p) {
        *p = 0;
        snprintf(w->say, sizeof w->say, "%s%s%s", t, name ? name : "", p + 2);
    } else rules_say(w, t);
    free(t);
}

void item_name(const World *w, int item, char *out, size_t n)
{
    char *t = text_load(&w->game->text, (uint32_t)(w->game->object_text + info(w, item)[OB_NAME]));
    snprintf(out, n, "%s", t ? t : "?");
    free(t);
}

/* CODE.2 1f74:37bc: a sack looks fuller for every three things in it. */
int item_icon(const World *w, int item)
{
    int n = 0;
    if (w->item[item].type == 4) for (int i = w->item[item].inside; i >= 0; i = w->item[i].next) n++;
    return info(w, item)[OB_ICON] + (n + 2) / 3;
}

int item_weight(const World *w, int item)
{
    int sum = info(w, item)[OB_WEIGHT];
    if (w->item[item].type == 5) return sum; /* the Bag of Lightness */
    for (int i = w->item[item].inside; i >= 0; i = w->item[i].next) sum += item_weight(w, i);
    return sum;
}

int pack_weight(const World *w)
{
    int sum = 0;
    for (int i = 0; i < PACK_MAX; i++) if (w->pack[i] >= 0) sum += item_weight(w, w->pack[i]);
    return sum;
}

uint32_t rules_roll(World *w) { return (w->seed = w->seed * 1103515245u + 12345u) >> 16 & 0x7FFF; }

int rules_new_item(World *w, int type)
{
    if (type >= w->game->object_count) return -1;
    if (!type) { /* CODE.2 1f74:3028: any ordinary object */
        const uint8_t *o;
        do {
            type = 1 + (int)(rules_roll(w) % (uint32_t)(w->game->object_count - 1));
            o = object_info(w->game, type);
        } while ((o[OB_FLAGS] & 0x80) || !((o[OB_KIND] & 0x40) || (o[OB_KIND] & 0x3F) == 6));
    }
    for (int i = 0; i < ITEMS_MAX; i++)
        if (!w->item[i].used) {
            w->item[i] = (Item){ (uint8_t)type, 1, item_wear(w, type), -1, -1 };
            return i;
        }
    return -1;
}

void rules_free_item(World *w, int item)
{
    for (int i = w->item[item].inside; i >= 0;) { int n = w->item[i].next; rules_free_item(w, i); i = n; }
    w->item[item].used = 0;
}

static void append(World *w, int16_t *list, int item)
{
    w->item[item].next = -1;
    while (*list >= 0) list = &w->item[*list].next;
    *list = (int16_t)item;
}

/* CODE.2 1f74:3a61: low four bits hold how many (less one), high four how big. */
static int fits_inside(const World *w, int box, int item)
{
    int holds = info(w, box)[OB_HOLDS], n = 0;
    if (!holds || (info(w, item)[OB_SIZE] & 15) > holds >> 4) return 0;
    for (int i = w->item[box].inside; i >= 0; i = w->item[i].next) n++;
    return n < (holds & 15) + 1;
}

static int plate_down(int t) { return t == 0x1F || t == 0x20; }

/* Weight added to or taken from a pressure plate. CODE.2 0048:40cc, 0048:403f */
void rules_weigh(World *w, int level, int row, int col, int by)
{
    Level *lv = w->levels[level];
    Square *s = &lv->sq[row][col];
    if (!(s->flags & SQ_PLATE) || !plate_down(lv->tile[row][col])) return;
    Plate *p = &lv->plates[s->value];
    int was = p->load >= p->want;
    p->load += by;
    if (p->load < 0) p->load = 0;
    int is = p->load >= p->want;
    if (was == is || !(s->flags & SQ_ACTIVE)) return;
    lv->tile[row][col] = is ? 0x20 : 0x1F;
    int here = w->no;
    w->no = level; /* a script speaks of its own level */
    run_script(w, p->script[!is]);
    if (w->no == level) w->no = here;
}

static void tread(World *w, int row, int col);
static void weigh(World *w, int row, int col, int by) { rules_weigh(w, w->no, row, col, by); }

int world_open(World *w, Game *g)
{
    memset(w, 0, sizeof *w);
    w->game = g;
    w->seed = 1992;
    memset(w->pack, -1, sizeof w->pack);
    if (g->levels.count > LEVELS_MAX) return -1;
    for (uint32_t l = 0; l < g->levels.count; l++) {
        Level *lv = w->levels[l] = malloc(sizeof *lv);
        if (!lv || level_load(&g->levels, l, lv)) { world_close(w); return -1; }
        w->count++;
        /* An item that follows a container goes inside it, or is lost if it does not fit. */
        for (int k = 0; k < lv->start_count; k++) {
            const StartItems *s = &lv->start[k];
            int box = -1;
            for (int i = 0; i < s->count; i++) {
                int it = rules_new_item(w, s->type[i]);
                if (it < 0) continue;
                if (box < 0) append(w, &lv->sq[s->row][s->col].items, it);
                else if (fits_inside(w, box, it)) append(w, &w->item[box].inside, it);
                else { rules_free_item(w, it); continue; }
                if (info(w, it)[OB_HOLDS]) box = it;
            }
            if (lv->sq[s->row][s->col].flags & SQ_PLATE)
                for (int i = lv->sq[s->row][s->col].items; i >= 0; i = w->item[i].next)
                    lv->plates[lv->sq[s->row][s->col].value].load += item_weight(w, i);
        }
    }
    magic_start(w);
    monsters_start(w, 1);
    rocks_start(w);
    story_start(w);
    return 0;
}

void world_close(World *w)
{
    for (int i = 0; i < LEVELS_MAX; i++) free(w->levels[i]);
    memset(w->levels, 0, sizeof w->levels);
    w->count = 0;
}

Level *world_level(World *w) { return w->levels[w->no]; }

int rules_hero_weight(const World *w) { return w->story.aloft ? 0 : HERO_WEIGHT; }

static void leave(World *w) { weigh(w, w->row, w->col, -rules_hero_weight(w)); }

/* The hero stands in the middle of their square. */
static void centre(World *w) { w->hx = w->tx = w->row * 32 + 8; w->hy = w->ty = w->col * 32 - 8; w->stride = 0; }

void world_go(World *w, int level, int row, int col)
{
    if (level < 0 || level >= w->count) return;
    Level *to = w->levels[level];
    if (row < 0 || col < 0 || row >= to->h || col >= to->w) return;
    if (level != w->no) { monsters_leave(w); w->story.gate[1] = 0; } /* CODE.2 1f74:01a9: a gateway closes behind the hero */
    w->moved = level == w->no ? 1 : 2;
    memset(w->magic.bolt, 0, sizeof w->magic.bolt);
    w->no = level;
    w->row = row;
    w->col = col;
    centre(w);
    w->dirty = 1;
}

void rules_travel(World *w, int level, int row, int col)
{
    leave(w);
    world_go(w, level, row, col);
    weigh(w, w->row, w->col, rules_hero_weight(w));
    tread(w, w->row, w->col);
}

static void follow_link(World *w, const Square *s)
{
    const uint8_t *b = world_level(w)->links[s->value].b;
    rules_travel(w, b[1], b[2], b[3]);
}

/* CODE.2 0048:435f: where a portal leads; it swaps between two targets each time. */
static void portal_step(Level *lv, const Square *s, int *row, int *col)
{
    uint8_t *b = lv->links[s->value].b;
    int k = b[0] >> 2 & 1;
    b[0] ^= 4;
    *row += (int8_t)b[1 + k];
    *col += (int8_t)b[3 + k];
}

static int inside(const Level *lv, int row, int col) { return row >= 0 && col >= 0 && row < lv->h && col < lv->w; }

static int open_portal(const Level *lv, int row, int col)
{
    return lv->tile[row][col] == 0x24 && (lv->sq[row][col].flags & (SQ_LINK | SQ_ACTIVE)) == (SQ_LINK | SQ_ACTIVE);
}

int rules_portal_turn(World *w, int row, int col) { return world_level(w)->links[world_level(w)->sq[row][col].value].b[0] >> 4 & 7; }

int rules_portal(World *w, int *row, int *col)
{
    Level *lv = world_level(w);
    int r = *row, c = *col;
    if (!inside(lv, r, c) || !open_portal(lv, r, c)) return 0;
    portal_step(lv, &lv->sq[r][c], &r, &c);
    if (!inside(lv, r, c) || !level_walkable(lv, r, c)) return 0;
    *row = r;
    *col = c;
    return 1;
}

/* ---- Harmful floors ---- */

static int dice(World *w, int count, int sides)
{
    int sum = 0;
    for (int i = 0; i < count; i++) sum += 1 + (int)(rules_roll(w) % (uint32_t)sides);
    return sum;
}

static int plain_floor(int t) { return t >= 0x1B && t <= 0x1E; }

int world_wade(const World *w)
{
    const Level *lv = w->levels[w->no];
    if (w->story.aloft || !level_sewage(lv) || !inside(lv, w->row, w->col)) return 0;
    int t = lv->tile[w->row][w->col];
    return plain_floor(t) ? t - 0x1A : 0;
}

/* Modern says once what a floor does. */
static void warn(World *w, int floor, const char *s)
{
    int id = w->no * 8 + floor;
    if (w->small_pack || w->warned == id) return;
    w->warned = id;
    rules_say(w, s);
}

static void burn(World *w)
{
    if (gear_worn(w, GEAR_FIREPROOF)) return;
    warn(w, 0, "The floor burns.");
    hero_hurt(w, dice(w, 2, 2), 0, HIT_FIRE);
}

/* CODE.2 0048:4697: one step of 8 units along a row or a column. */
static void tread(World *w, int row, int col)
{
    const Level *lv = world_level(w);
    if (w->story.aloft || w->fight.dead || !inside(lv, row, col)) return;
    int t = lv->tile[row][col], kind = lv->art[11];
    if (!plain_floor(t)) return;
    if (kind == KIND_BURNING) burn(w);
    else if (kind == KIND_HARMFUL && t == 0x1D) { warn(w, 1, "This floor hurts."); hero_hurt(w, 1, 0, HIT_WEAPON); }
    else if (kind == KIND_HARMFUL && t == 0x1E) { warn(w, 2, "This floor drains spell points."); if (w->magic.points > 0) w->magic.points--; }
    else if (level_sewage(lv) && t == 0x1E) {
        warn(w, 3, "The sewage is over your head.");
        if (rules_roll(w) % 4 == 0) hero_hurt(w, 1, 0, HIT_WEAPON);
    }
}

void world_walked(World *w)
{
    w->stride += abs(w->hx - w->tx) + abs(w->hy - w->ty);
    w->tx = w->hx;
    w->ty = w->hy;
    if (w->stride > 64) w->stride = 0; /* put somewhere else, not walked */
    for (; w->stride >= 8; w->stride -= 8) tread(w, (w->hx + 8) >> 5, (w->hy + 24) >> 5);
}

/* CODE.2 0048:0c5c */
void world_floor_beat(World *w)
{
    if (world_wade(w) == OVER_HEAD) hero_hurt(w, 1, 0, HIT_WEAPON);
    const Level *lv = world_level(w);
    if (lv->art[11] == KIND_BURNING && !w->story.aloft) burn(w); /* whatever the square */
}

/* CODE.2 0048:4476 and 47c4: up a ladder, or down stairs the right way. */
static void climb(World *w, const Square *s)
{
    int up = (s->flags & SQ_THING) != 0;
    w->effect = hero_unseen(w) ? (up ? EFFECT_UP_UNSEEN : EFFECT_DOWN_UNSEEN) : up ? EFFECT_UP : EFFECT_DOWN;
    follow_link(w, s);
}

/* CODE.2 0048:4529: down a pit, or down stairs from the wrong side. */
static void fall(World *w, const Square *s)
{
    w->effect = EFFECT_FALL;
    hero_hurt(w, dice(w, 4, 5), 0, HIT_WEAPON);
    follow_link(w, s);
}

/* Things that happen to a hero standing on (row, col). */
static void arrive(World *w)
{
    for (int guard = 0; guard < 16 && !w->story.aloft; guard++) {
        Level *lv = world_level(w);
        const Square *s = &lv->sq[w->row][w->col];
        int t = lv->tile[w->row][w->col];
        if ((t == 0x25 || t == 0x26) && (s->flags & SQ_LINK)) { fall(w, s); continue; }
        if (!open_portal(lv, w->row, w->col)) return;
        int r = w->row, c = w->col;
        portal_step(lv, s, &r, &c);
        if (!inside(lv, r, c) || (r == w->row && c == w->col)) return;
        leave(w);
        w->row = r;
        w->col = c;
        centre(w);
        w->moved = w->moved == 2 ? 2 : 1;
        w->dirty = 1;
        weigh(w, r, c, HERO_WEIGHT);
        tread(w, r, c);
        if (w->story.var[AFTER_BOREL]) talk_start(w, TALK_GUARDS, -1); /* CODE.2 0048:c281 */
    }
}

void rules_land(World *w)
{
    weigh(w, w->row, w->col, HERO_WEIGHT);
    arrive(w);
}

int world_walkable(const World *w, int row, int col)
{
    const Level *lv = w->levels[w->no];
    if (world_blocked(w, row, col)) return 0;
    return level_walkable(lv, row, col) || (w->story.aloft && inside(lv, row, col) && lv->tile[row][col] == 0x25);
}

void world_enter(World *w, int row, int col)
{
    if (row == w->row && col == w->col) return;
    leave(w);
    w->row = row;
    w->col = col;
    centre(w);
    weigh(w, row, col, rules_hero_weight(w));
    arrive(w);
}

/* CODE.2 0048:4b45: items fall down pits and travel through portals too. */
void rules_put_item(World *w, int level, int row, int col, int item)
{
    for (int guard = 0; guard < 16; guard++) {
        Level *lv = w->levels[level];
        const Square *s = &lv->sq[row][col];
        int t = lv->tile[row][col];
        if ((t == 0x25 || t == 0x26) && (s->flags & SQ_LINK)) {
            const uint8_t *b = lv->links[s->value].b;
            if (b[1] >= w->count || !inside(w->levels[b[1]], b[2], b[3])) break;
            level = b[1]; row = b[2]; col = b[3];
        } else if (open_portal(lv, row, col)) {
            int r = row, c = col;
            portal_step(lv, s, &r, &c);
            if (!inside(lv, r, c) || (r == row && c == col)) break;
            row = r; col = c;
        } else break;
    }
    append(w, &w->levels[level]->sq[row][col].items, item);
    if (level == w->no) weigh(w, row, col, item_weight(w, item));
}

/* CODE.2 0048:4b45. Plates stand clear of the sewage. */
static int swallows(const World *w, int level, int row, int col) { return level_sewage(w->levels[level]) && w->levels[level]->tile[row][col] != 0x1F; }

void rules_let_fall(World *w, int level, int row, int col, int item)
{
    if (swallows(w, level, row, col)) rules_free_item(w, item);
    else rules_put_item(w, level, row, col, item);
}

static void spill(World *w, int row, int col)
{
    int16_t i = world_level(w)->sq[row][col].items;
    world_level(w)->sq[row][col].items = -1;
    while (i >= 0) { int16_t n = w->item[i].next; rules_put_item(w, w->no, row, col, i); i = n; }
}

/* how: 0 on, 1 off, 2 toggle. CODE.2 0048:514f, 0048:521f, 0048:52ac */
static void switch_square(World *w, int how, int row, int col)
{
    Level *lv = world_level(w);
    if (!inside(lv, row, col)) return;
    Square *s = &lv->sq[row][col];
    uint8_t *t = &lv->tile[row][col];
    if (s->flags & SQ_GATE) {
        uint8_t *g = &lv->gates[s->value].state;
        int opening = *g & 0x10 ? (*g & 8) != 0 : (*g & 7) != 0;
        if (how != 2 && opening == (how == 0)) return;
        *g = (uint8_t)((*g & ~8) | 0x10 | (opening ? 0 : 8));
    } else if (s->flags & SQ_LINK) {
        if (*t == 0x26 || *t == 0x27) {
            int open = *t == 0x26, want = how == 2 ? !open : how == 0;
            if (open == want) return;
            *t = want ? 0x26 : 0x27;
            if (want) { spill(w, row, col); if (w->row == row && w->col == col) arrive(w); }
        } else {
            int on = (s->flags & SQ_ACTIVE) != 0, want = how == 2 ? !on : how == 0;
            if (on == want) return;
            s->flags ^= SQ_ACTIVE;
            if (want && *t == 0x24) { spill(w, row, col); if (w->row == row && w->col == col) arrive(w); }
        }
    } else if (s->flags & SQ_PLATE) {
        int on = (s->flags & SQ_ACTIVE) != 0, want = how == 2 ? !on : how == 0;
        if (on == want) return;
        s->flags ^= SQ_ACTIVE;
        /* A plate that is already held down works as soon as it wakes. 0048:3f83 */
        Plate *p = &lv->plates[s->value];
        if (want && *t == 0x1F && p->load >= p->want) { *t = 0x20; run_script(w, p->script[0]); }
    }
}

/* CODE.2 0048:2cee: each barrier has its own sphere, which must have been activated. */
int rules_sphere(World *w, int item, int row, int col)
{
    Level *lv = world_level(w);
    int kind = w->item[item].type - SPHERE;
    if (kind < 0 || kind > 4 || kind % 2 || !inside(lv, row, col) || !(lv->sq[row][col].flags & SQ_GATE)) return 0;
    Gate *g = &lv->gates[lv->sq[row][col].value];
    if ((g->state & 7) != 5 + kind / 2) return 0;
    g->state = 4;
    lv->tile[row][col] = 0x1B;
    rules_free_item(w, item);
    w->effect = EFFECT_SPHERE + kind / 2;
    w->effect_row = row;
    w->effect_col = col;
    w->dirty = 1;
    return 1;
}

static int is_seal(const World *w, int slot) { return w->pack[slot] >= 0 && w->item[w->pack[slot]].type >= SEAL && w->item[w->pack[slot]].type < SEAL + SEALS; }

/* CODE.2 0048:4b45: the altar keeps the seals, and with all six the wall behind it opens. */
static void set_seal(World *w, int slot, int row, int col)
{
    Level *lv = world_level(w);
    Square *s = &lv->sq[row][col];
    int before = s->value, n = 0;
    s->value |= (uint8_t)(1 << (w->item[w->pack[slot]].type - SEAL));
    rules_free_item(w, w->pack[slot]);
    w->pack[slot] = -1;
    for (int i = 0; i < SEALS; i++) n += s->value >> i & 1;
    if (!w->small_pack) snprintf(w->say, sizeof w->say, "%d of 6 seals are in place.", n); /* the original says nothing */
    if (n < SEALS || before == s->value || row < 1 || col < 1 || col + 2 >= lv->w) return;
    w->say[0] = 0;
    w->effect = EFFECT_SEALS;
    lv->tile[row - 1][col] = lv->tile[row - 1][col + 1] = 0x1B;
    lv->tile[row - 1][col - 1] = lv->tile[row - 1][col + 2] = 3;
    w->dirty = 1;
}

void rules_open_gate(World *w, int row, int col) { switch_square(w, 0, row, col); }

/* CODE.2 1f74:2872: script n is a count, then that many 5-byte commands. */
void rules_script(World *w, int n) { run_script(w, n); }

static void run_script(World *w, int n)
{
    const Level *lv = world_level(w);
    const uint8_t *p = lv->scripts, *end = p + lv->scripts_len;
    if (n == 0xFF || script_depth > 8) return;
    for (; n > 0 && p < end; n--) p += 1 + 5 * *p;
    if (p >= end || p + 1 + 5 * *p > end) return;
    script_depth++;
    int here = w->no;
    for (int k = *p++; k > 0 && w->no == here; k--, p += 5) {
        int row = p[1], col = p[2];
        Level *l = world_level(w);
        if (!inside(l, row, col)) continue;
        Square *s = &l->sq[row][col];
        switch (p[0]) {
        case 0: case 1: case 2: switch_square(w, p[0], row, col); break;
        case 3: if ((s->flags & SQ_PLATE) && p[3] < 2) l->plates[s->value].script[p[3]] = p[4]; break;
        case 4: /* new words on a sign */
            for (int i = 0; i < l->thing_count; i++)
                if (l->things[i].row == row && l->things[i].col == col) l->things[i].value = p[3];
            break;
        case 5: case 6: case 7: rocks_script(w, p[0], row, col, p[3]); break;
        case 9: magic_trap(w, p[3], row, col, p[4]); break;
        case 10: if (s->flags & SQ_PLATE) l->plates[s->value].want = p[3]; break;
        case 11: { int it = rules_new_item(w, p[3]); if (it >= 0) rules_let_fall(w, w->no, row, col, it); break; }
        default: break; /* 8 shoots an item; no level uses it */
        }
    }
    script_depth--;
}

/* CODE.2 0048:2f36 */
void world_tick(World *w)
{
    gear_changed(w);
    magic_tick(w);
    int delay = hero_delay(w), was = w->no;
    for (w->turn += 2; w->turn >= delay && w->no == was; w->turn -= delay) hero_turn(w);
    monsters_tick(w);
    rocks_tick(w);
    if (w->no == was) gateway_tick(w);
    Level *lv = world_level(w);
    for (int i = 0; i < lv->gate_count; i++) {
        Gate *g = &lv->gates[i];
        if (!(g->state & 0x10)) continue;
        int k = g->state & 7;
        uint8_t *t = &lv->tile[g->row][g->col];
        if (k > 4) { g->state &= (uint8_t)~0x10; continue; } /* sealed until its sphere is used */
        if (g->state & 8) {
            if (k == 4) g->state &= (uint8_t)~0x10; else k++;
            *t = k > 1 ? 0x1B : 0x16;
        } else {
            /* A gate does not close on anyone. */
            if (k <= 3 && ((w->row == g->row && w->col == g->col) || world_blocked(w, g->row, g->col) || monsters_on(w, g->row, g->col))) { g->state |= 8; continue; }
            if (k <= 2) rocks_crush(w, g->row, g->col);
            if (k == 0) g->state &= (uint8_t)~0x10; else k--;
            if (k < 3) *t = g->state & 0x40 ? 0x11 : 0x10;
        }
        g->state = (uint8_t)((g->state & ~7) | k);
        w->dirty = 1;
    }
}

static int arch_axis(int tile) { return tile == 1 ? 1 : tile == 3 ? 2 : 0; } /* 1 rows, 2 columns */

int world_push(World *w, int row, int col, int dr, int dc)
{
    Level *lv = world_level(w);
    if (!inside(lv, row, col)) return 0;
    const Square *s = &lv->sq[row][col];
    int t = lv->tile[row][col];
    if (!(s->flags & SQ_LINK)) return 0;
    int axis = t < 0x11 ? arch_axis(t) : 0;
    if (s->flags & SQ_THING) { climb(w, s); return 1; }
    if ((axis == 1 && dr) || (axis == 2 && dc)) { follow_link(w, s); return 1; }
    /* CODE.2 0048:4697: the stairs go down for a hero facing right, down and right, or down; else it is a fall. */
    if (t == 0x25 && !w->story.aloft) { if (w->facing >= 1 && w->facing <= 3) climb(w, s); else fall(w, s); return 1; }
    return 0;
}

int world_use_kind(World *w, int row, int col)
{
    Level *lv = world_level(w);
    if (!inside(lv, row, col)) return USE_NONE;
    const Square *s = &lv->sq[row][col];
    int t = lv->tile[row][col];
    const Thing *th = s->flags & SQ_THING ? level_thing(lv, row, col) : NULL;
    if (th) return th->kind == THING_SIGN ? USE_SIGN : USE_LADDER;
    if (!w->small_pack && rocks_resting(w, row, col) >= 0) return abs(row - w->row) == 1 && abs(col - w->col) == 1 ? USE_NONE : USE_PUSH; /* Modern */
    if (t == ALTAR && !w->small_pack) for (int i = 0; i < PACK_MAX; i++) if (is_seal(w, i)) return USE_SEAL; /* Modern */
    if (s->items >= 0) return USE_TAKE;
    if (t == 0x19 || t == 0x1A) return USE_LEVER;
    if ((t == 0x17 || t == 0x18) && (s->flags & SQ_PLATE)) return USE_SLOT;
    if ((s->flags & SQ_LINK) && t == 0x25) return USE_LADDER;
    if ((s->flags & SQ_LINK) && t < 0x11 && arch_axis(t)) return USE_ARCH;
    return USE_NONE;
}

/* CODE.2 0048:4a7f, but it looks through the whole pack for the right item. */
static void use_slot(World *w, const Square *s)
{
    Plate *p = &world_level(w)->plates[s->value];
    char name[64];
    for (int i = 0; i < PACK_MAX; i++) {
        if (w->pack[i] < 0 || w->item[w->pack[i]].type != p->want) continue;
        item_name(w, w->pack[i], name, sizeof name);
        if (!(s->flags & SQ_ACTIVE)) { rules_text(w, TEXT_FITS_NOTHING, name); return; }
        snprintf(w->say, sizeof w->say, "Used %s.", name);
        rules_free_item(w, w->pack[i]);
        w->pack[i] = -1;
        run_script(w, p->script[0]);
        return;
    }
    rules_say(w, "Something belongs in this hole, but you don't have it.");
}

void world_use(World *w, int row, int col)
{
    Level *lv = world_level(w);
    int kind = world_use_kind(w, row, col);
    if (kind == USE_NONE) return;
    Square *s = &lv->sq[row][col];
    if (kind == USE_SIGN) {
        int n = level_thing(lv, row, col)->value;
        const char *p = (const char *)lv->text, *end = p + lv->text_len;
        for (; n > 0 && p < end; n--) p += strnlen(p, (size_t)(end - p)) + 1;
        if (p < end) snprintf(w->say, sizeof w->say, "%.*s", (int)strnlen(p, (size_t)(end - p)), p);
    } else if (kind == USE_LADDER) climb(w, s);
    else if (kind == USE_ARCH) {
        follow_link(w, s);
    } else if (kind == USE_LEVER) {
        if (!(s->flags & SQ_ACTIVE) || !(s->flags & SQ_PLATE)) { rules_text(w, TEXT_LEVER_STUCK, NULL); return; }
        int side = lv->tile[row][col] - 0x19;
        lv->tile[row][col] = (uint8_t)(0x19 + !side);
        run_script(w, lv->plates[s->value].script[side]);
    } else if (kind == USE_SLOT) use_slot(w, s);
    else if (kind == USE_SEAL) {
        for (int i = 0; i < PACK_MAX; i++) if (is_seal(w, i)) set_seal(w, i, row, col);
    }
    else if (kind == USE_PUSH) {
        int dr = row - w->row, dc = col - w->col;
        if (abs(dr) + abs(dc) == 1) rock_roll(w, rocks_resting(w, row, col), dr ? (dr > 0 ? 4 : 0) : dc > 0 ? 2 : 6, 0);
    } else world_take(w, row, col, -1);
}

int rules_free_slot(const World *w)
{
    for (int i = 0; i < (w->small_pack ? SHELF_MAX : PACK_MAX); i++)
        if (w->pack[i] < 0 && (i < SHELF_MAX || i >= SLOT_MORE)) return i;
    return -1;
}

int shelf_slot(const World *w, int i) { return i + (w->shelf_page ? SLOT_MORE : 0); }

int shelf_more(const World *w)
{
    int full = 1;
    for (int i = 0; i < SHELF_MAX; i++) full &= w->pack[i] >= 0;
    for (int i = SLOT_MORE; i < PACK_MAX; i++) if (w->pack[i] >= 0) return 1;
    return full && !w->small_pack;
}

static int two_handed(const World *w, int item) { return item >= 0 && (info(w, item)[OB_KIND] & 0x80); }

/* May this item be in this slot? */
static int suits(const World *w, int slot, int item)
{
    int kind = info(w, item)[OB_KIND] & 0x3F;
    if (slot < SLOT_HEAD || slot >= SLOT_RIGHT) return 1;
    return kind == slot - SLOT_HEAD;
}

int world_place(World *w, int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= PACK_MAX || to >= PACK_MAX || w->pack[from] < 0) return 0;
    if (world_pack_into(w, from, to)) return 1;
    int item = w->pack[from], other = w->pack[to];
    if (!suits(w, to, item) || (other >= 0 && !suits(w, from, other))) { rules_say(w, "That doesn't go there."); return 0; }
    if (to == SLOT_RIGHT || to == SLOT_LEFT) {
        int hand = to == SLOT_RIGHT ? SLOT_LEFT : SLOT_RIGHT;
        if (hand != from && w->pack[hand] >= 0 && (two_handed(w, item) || two_handed(w, w->pack[hand]))) {
            int room = rules_free_slot(w);
            if (room < 0) { rules_text(w, TEXT_TWO_HANDS, NULL); return 0; }
            w->pack[room] = w->pack[hand];
            w->pack[hand] = -1;
        }
    }
    w->pack[to] = (int16_t)item;
    w->pack[from] = (int16_t)other;
    gear_changed(w);
    return 1;
}

int world_wear(World *w, int slot)
{
    if (slot < 0 || slot >= PACK_MAX || w->pack[slot] < 0) return 0;
    if (slot >= SLOT_HEAD && slot < SLOT_MORE) {
        int room = rules_free_slot(w);
        if (room < 0) { rules_say(w, "Your pack is full."); return 0; }
        return world_place(w, slot, room);
    }
    int kind = info(w, w->pack[slot])[OB_KIND], k = kind & 0x3F;
    if (k < 6) return world_place(w, slot, SLOT_HEAD + k);
    if (k == 10 && info(w, w->pack[slot])[4] == 100) return world_place(w, slot, SLOT_LEFT); /* a shield */
    return world_place(w, slot, w->pack[SLOT_RIGHT] < 0 || (kind & 0x40) ? SLOT_RIGHT : SLOT_LEFT);
}

int world_take(World *w, int row, int col, int item)
{
    Level *lv = world_level(w);
    if (!inside(lv, row, col)) return -1;
    int16_t *p = &lv->sq[row][col].items;
    if (*p < 0) return -1;
    while (item < 0 ? w->item[*p].next >= 0 : *p != item) { p = &w->item[*p].next; if (*p < 0) return -1; }
    int slot = rules_free_slot(w);
    if (slot < 0) { rules_say(w, "Your pack is full."); return -1; }
    item = *p;
    *p = w->item[item].next;
    w->item[item].next = -1;
    w->pack[slot] = (int16_t)item;
    weigh(w, row, col, -item_weight(w, item));
    char name[64];
    item_name(w, item, name, sizeof name);
    snprintf(w->say, sizeof w->say, "Took %s.", name);
    return slot;
}

int world_drop(World *w, int slot, int row, int col)
{
    Level *lv = world_level(w);
    if (slot < 0 || slot >= PACK_MAX || w->pack[slot] < 0 || !inside(lv, row, col)) return 0;
    int t = lv->tile[row][col];
    if (t < 0x17 || t > 0x28) return 0;
    if (t == ALTAR && is_seal(w, slot)) { set_seal(w, slot, row, col); return 1; }
    if (swallows(w, w->no, row, col)) { rules_text(w, TEXT_WOULD_LOSE, NULL); return 0; }
    int item = w->pack[slot];
    w->pack[slot] = -1;
    rules_put_item(w, w->no, row, col, item);
    gear_changed(w);
    return 1;
}

int world_unpack(World *w, int slot)
{
    if (slot < 0 || slot >= PACK_MAX || w->pack[slot] < 0) return 0;
    Item *box = &w->item[w->pack[slot]];
    int moved = 0, to;
    while (box->inside >= 0 && (to = rules_free_slot(w)) >= 0) {
        int16_t i = box->inside;
        box->inside = w->item[i].next;
        w->item[i].next = -1;
        w->pack[to] = i;
        moved++;
    }
    if (box->inside >= 0) rules_say(w, "Your pack is full.");
    return moved;
}

int world_pack_into(World *w, int slot, int box)
{
    if (slot == box || w->pack[slot] < 0 || w->pack[box] < 0 || !fits_inside(w, w->pack[box], w->pack[slot])) return 0;
    append(w, &w->item[w->pack[box]].inside, w->pack[slot]);
    w->pack[slot] = -1;
    return 1;
}

/* The save is this build's own structures, guarded by their size and a checksum. */
typedef struct { char magic[8]; uint32_t level_size, item_size, count, no, row, col, seed, sum; } SaveHead;
static const char save_magic[8] = "RESUM04", save_magic3[8] = "RESUM03", /* 03 had no creatures */
                  save_magic2[8] = "RESUM02", /* 02 had no spells */
                  save_magic1[8] = "RESUM01"; /* 01 had no figure either: all 48 slots were shelves */

static uint32_t mix(uint32_t h, const void *p, size_t n)
{
    for (const uint8_t *b = p; n; n--) h = (h ^ *b++) * 16777619u;
    return h;
}

/* A copy without pointers, which mean nothing in a file. */
static void strip(Level *to, const Level *from)
{
    memcpy(to, from, sizeof *to);
    to->text = to->scripts = NULL;
    memset(to->start, 0, sizeof to->start);
}

/* At the very end of the file, where builds without it do not look. */
typedef struct { char tag[8]; int64_t when; char name[56]; } SaveTail;
static const char tail_tag[8] = "RESNAME";

int world_save(const World *w, const char *path) { return world_save_as(w, path, ""); }

int world_save_as(const World *w, const char *path, const char *name)
{
    char tmp[1300];
    if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) return -1;
    Level *l = malloc(sizeof *l);
    FILE *f = l ? fopen(tmp, "wb") : NULL;
    if (!f) { free(l); return -1; }
    SaveHead h = { "", sizeof(Level), sizeof(Item), (uint32_t)w->count, (uint32_t)w->no, (uint32_t)w->row, (uint32_t)w->col, w->seed, 2166136261u };
    memcpy(h.magic, save_magic, 8);
    h.sum = mix(mix(mix(mix(h.sum, w->item, sizeof w->item), w->pack, sizeof w->pack), &w->magic, sizeof w->magic), &w->fight, sizeof w->fight);
    int ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(w->item, sizeof w->item, 1, f) == 1 && fwrite(w->pack, sizeof w->pack, 1, f) == 1 &&
             fwrite(&w->magic, sizeof w->magic, 1, f) == 1 && fwrite(&w->fight, sizeof w->fight, 1, f) == 1;
    for (int i = 0; i < w->count && ok; i++) {
        strip(l, w->levels[i]);
        h.sum = mix(h.sum, l, sizeof *l);
        ok = fwrite(l, sizeof *l, 1, f) == 1;
    }
    uint32_t played = (uint32_t)w->played; /* last, so that builds without it still read the rest */
    uint32_t size = sizeof w->story;
    ok = ok && fwrite(&played, sizeof played, 1, f) == 1 && fwrite(&size, sizeof size, 1, f) == 1 && fwrite(&w->story, size, 1, f) == 1;
    size = (uint32_t)w->rock_count;
    ok = ok && fwrite(&size, sizeof size, 1, f) == 1 && (!size || fwrite(w->rock, sizeof w->rock[0] * size, 1, f) == 1);
    SaveTail tail = { .when = (int64_t)time(NULL) };
    memcpy(tail.tag, tail_tag, sizeof tail.tag);
    snprintf(tail.name, SAVE_NAME, "%s", name);
    ok = ok && fwrite(&tail, sizeof tail, 1, f) == 1;
    ok = ok && fseek(f, 0, SEEK_SET) == 0 && fwrite(&h, sizeof h, 1, f) == 1;
    ok = fclose(f) == 0 && ok;
    free(l);
    if (!ok) { remove(tmp); return -1; }
    remove(path); /* Windows will not rename over a file */
    return rename(tmp, path) ? -1 : 0;
}

static int tail_read(FILE *f, SaveTail *t)
{
    return fseek(f, -(long)sizeof *t, SEEK_END) == 0 && fread(t, sizeof *t, 1, f) == 1 && !memcmp(t->tag, tail_tag, sizeof t->tag);
}

int world_peek(const char *path, SaveInfo *out)
{
    SaveHead h;
    SaveTail t;
    struct stat st;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    memset(out, 0, sizeof *out);
    out->face = -1;
    int ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, save_magic, 5) && h.level_size == sizeof(Level) && h.item_size == sizeof(Item) && h.count <= LEVELS_MAX;
    if (ok) {
        uint32_t played, size;
        Story *s = calloc(1, sizeof *s);
        long at = (long)(sizeof h + sizeof ((World *)0)->item + sizeof ((World *)0)->pack + sizeof(Magic) + sizeof(Fight) + h.count * sizeof(Level));
        out->level = (int)h.no;
        if (s && !memcmp(h.magic, save_magic, 8) && fseek(f, at, SEEK_SET) == 0 && fread(&played, sizeof played, 1, f) == 1) {
            out->played = played;
            if (fread(&size, sizeof size, 1, f) == 1 && size && fread(s, size < sizeof *s ? size : sizeof *s, 1, f) == 1) {
                snprintf(out->hero, sizeof out->hero, "%.*s", HERO_NAME - 1, s->name);
                if (s->made) out->face = s->portrait;
            }
        }
        free(s);
        if (tail_read(f, &t)) { out->when = t.when; snprintf(out->name, sizeof out->name, "%.*s", SAVE_NAME - 1, t.name); }
        else if (!stat(path, &st)) out->when = (int64_t)st.st_mtime;
    }
    fclose(f);
    return ok ? 0 : -1;
}

int world_rename(const char *path, const char *name)
{
    SaveTail t;
    FILE *f = fopen(path, "r+b");
    if (!f) return -1;
    int ok = tail_read(f, &t);
    memset(t.name, 0, sizeof t.name);
    snprintf(t.name, SAVE_NAME, "%s", name);
    ok = ok && fseek(f, -(long)sizeof t, SEEK_END) == 0 && fwrite(&t, sizeof t, 1, f) == 1;
    return fclose(f) == 0 && ok ? 0 : -1;
}

int world_load(World *w, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    SaveHead h;
    uint32_t sum = 2166136261u;
    World *n = calloc(1, sizeof *n);
    int ok = n && fread(&h, sizeof h, 1, f) == 1, version = 0;
    if (ok) version = !memcmp(h.magic, save_magic, 8) ? 4 : !memcmp(h.magic, save_magic3, 8) ? 3 : !memcmp(h.magic, save_magic2, 8) ? 2 : !memcmp(h.magic, save_magic1, 8);
    ok = ok && version && h.level_size == sizeof(Level) &&
             h.item_size == sizeof(Item) && h.count == (uint32_t)w->count && h.no < h.count &&
             fread(n->item, sizeof n->item, 1, f) == 1 && fread(n->pack, sizeof n->pack, 1, f) == 1;
    if (ok) sum = mix(mix(sum, n->item, sizeof n->item), n->pack, sizeof n->pack);
    if (ok && version >= 3) {
        ok = fread(&n->magic, sizeof n->magic, 1, f) == 1;
        sum = mix(sum, &n->magic, sizeof n->magic);
    }
    if (ok && version >= 4) {
        ok = fread(&n->fight, sizeof n->fight, 1, f) == 1 && n->fight.count >= 0 && n->fight.count <= CREATURES_MAX;
        sum = mix(sum, &n->fight, sizeof n->fight);
    }
    for (int i = 0; ok && i < w->count; i++) {
        Level *l = n->levels[i] = malloc(sizeof *l);
        ok = l && fread(l, sizeof *l, 1, f) == 1;
        if (ok) sum = mix(sum, l, sizeof *l);
    }
    uint32_t played, size, rocks = 0;
    int kept = 0; /* saves from before there were boulders get them where they started */
    if (ok) story_start(n);
    if (ok && fread(&played, sizeof played, 1, f) == 1) { /* older saves end before it, or before the conversations */
        n->played = played;
        if (fread(&size, sizeof size, 1, f) == 1) ok = fread(&n->story, size < sizeof n->story ? size : sizeof n->story, 1, f) == 1;
        n->story.name[HERO_NAME - 1] = 0;
        const uint8_t *gate = n->story.gate;
        if (gate[0] != h.no || !inside(n->levels[h.no], gate[1], gate[2])) n->story.gate[1] = 0;
        if (ok && fread(&rocks, sizeof rocks, 1, f) == 1) {
            kept = 1;
            ok = rocks <= ROCKS_MAX && (!rocks || fread(n->rock, sizeof n->rock[0] * rocks, 1, f) == 1);
            for (uint32_t i = 0; ok && i < rocks; i++) {
                Rock *r = &n->rock[i];
                int row, col;
                if (!r->live) continue;
                rock_square(r, &row, &col);
                ok = r->level < w->count && r->kind <= PILLAR && r->state <= ROLL_ON && r->dir < 4 && inside(n->levels[r->level], row, col) &&
                     (r->on_row == 0xFF || inside(n->levels[r->level], r->on_row, r->on_col));
            }
            n->rock_count = (int)rocks;
        }
    }
    fclose(f);
    ok = ok && sum == h.sum && h.row < (uint32_t)n->levels[h.no]->h && h.col < (uint32_t)n->levels[h.no]->w;
    if (!ok) { if (n) world_close(n); free(n); return -1; }
    for (int i = 0; i < w->count; i++) {
        n->levels[i]->text = w->levels[i]->text;
        n->levels[i]->scripts = w->levels[i]->scripts;
        free(w->levels[i]);
    }
    n->game = w->game;
    n->count = w->count;
    n->no = (int)h.no;
    n->row = (int)h.row;
    n->col = (int)h.col;
    n->seed = h.seed;
    n->small_pack = 0;
    for (int i = SLOT_HEAD; i < SLOT_MORE && version == 1; i++) {
        if (n->pack[i] < 0) continue;
        int item = n->pack[i], room = rules_free_slot(n);
        n->pack[i] = -1;
        if (room >= 0) n->pack[room] = (int16_t)item;
        else append(n, &n->levels[n->no]->sq[n->row][n->col].items, item);
    }
    if (!kept) rocks_start(n);
    if (version < 3) magic_start(n);
    if (version < 4) { /* their belongings are on the floor already, or taken */
        monsters_start(n, 0);
        for (int i = 0; i < ITEMS_MAX; i++) if (n->item[i].used) n->item[i].charges = item_wear(n, n->item[i].type);
    }
    centre(n);
    n->small_pack = w->small_pack;
    n->facing = w->facing;
    n->moved = 2;
    n->dirty = 1;
    *w = *n;
    free(n);
    return 0;
}
