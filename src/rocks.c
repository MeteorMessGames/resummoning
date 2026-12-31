#include "rules.h"
#include <stdlib.h>
#include <string.h>

/* The original's boxes, on the screen: down, across, height, width. CODE.2 DS:0AA6 */
typedef struct { int down, across, high, wide; } Box;
static const Box hero_box = { 28, 8, 6, 16 }, creature_box = { 28, 8, 12, 16 }, flying_box = { 20, 4, 8, 8 },
                 ladder_box = { 42, 0, 10, 16 }, sign_box = { 42, 4, 10, 8 };
static const Box gate_box = { 42, 8, 10, 16 };
static const Box rock_box[2] = { { 24, 8, 24, 28 }, { 28, 0, 20, 44 } };
static const int foot[2][2] = { { 19, 43 }, { 15, 39 } }; /* the far corner on the map; the near one is (4, 28) */
static const int8_t way[4][2] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

static int dice(World *w, int count, int sides)
{
    int sum = 0;
    for (int i = 0; i < count; i++) sum += 1 + (int)(rules_roll(w) % (uint32_t)sides);
    return sum;
}

static int overlap(int ax, int ay, const Box *a, int bx, int by, const Box *b)
{
    int down = (bx + by) - (ax + ay) + 2 * (b->down - a->down), across = (by - bx) - (ay - ax) + b->across - a->across; /* down counts half pixels */
    return down < 2 * a->high && down > -2 * b->high && across < a->wide && across > -b->wide;
}

static int gate_x(int row) { return row * 32 - 8; }
static int gate_y(int col) { return col * 32 - 24; }
static int at_gate(const World *w, int x, int y, const Box *b)
{
    const uint8_t *g = w->story.gate;
    return g[1] && g[0] == w->no && overlap(x, y, b, gate_x(g[1]), gate_y(g[2]), &gate_box);
}

static int here(const World *w, const Rock *r) { return r->live && r->level == w->no; }

/* CODE.2 0048:9eb8 */
void rock_square(const Rock *r, int *row, int *col) { *row = (r->x + 8) >> 5; *col = (r->y + 32) >> 5; }

int rock_art(const World *w, const Rock *r) { return w->game->art_tiles + w->levels[r->level]->art[r->kind == BOULDER ? 13 : 12]; }

int rock_touches(const Rock *r, int x, int y) { return overlap(x, y, &hero_box, r->x, r->y, &rock_box[r->kind]); }

static int apart(const Rock *r, int x, int y) { return abs((x + y) - (r->x + r->y)) + abs((y - x) - (r->y - r->x) - 14); }

/* Whoever is up against one already may only move away. */
static int stops(const Rock *r, const Box *b, int x, int y, int x0, int y0)
{
    if (!overlap(x, y, b, r->x, r->y, &rock_box[r->kind])) return 0;
    return !overlap(x0, y0, b, r->x, r->y, &rock_box[r->kind]) || apart(r, x, y) < apart(r, x0, y0);
}

int rocks_at(const World *w, int x, int y)
{
    for (int i = 0; i < w->rock_count; i++) if (here(w, &w->rock[i]) && stops(&w->rock[i], &hero_box, x, y, w->hx, w->hy)) return i;
    return -1;
}

int rocks_near(const World *w, int x, int y, int x0, int y0)
{
    for (int i = 0; i < w->rock_count; i++) if (here(w, &w->rock[i]) && stops(&w->rock[i], &creature_box, x, y, x0, y0)) return 1;
    return at_gate(w, x, y, &creature_box) && !at_gate(w, x0, y0, &creature_box);
}

int rocks_hit_by(const World *w, int x, int y)
{
    for (int i = 0; i < w->rock_count; i++) /* the flying thing's corner, from its middle */
        if (here(w, &w->rock[i]) && overlap(x - 2, y - 10, &flying_box, w->rock[i].x, w->rock[i].y, &rock_box[w->rock[i].kind])) return i;
    return -1;
}

int rocks_resting(const World *w, int row, int col)
{
    for (int i = 0; i < w->rock_count; i++) {
        const Rock *r = &w->rock[i];
        int y, x;
        if (!here(w, r) || r->kind != BOULDER || r->state != REST) continue;
        rock_square(r, &y, &x);
        if (y == row && x == col) return i;
    }
    return -1;
}

/* CODE.2 0048:a684: what a rock at (x, y) would lie on top of. self: the rock, or NULL for something else. */
enum { CLEAR, THE_HERO, SOMEBODY, A_ROCK, SOMETHING };
static int meets_box(const World *w, const Rock *self, const Box *b, int x, int y, int *who)
{
    const Level *lv = w->levels[w->no];
    if (overlap(x, y, b, w->hx, w->hy, &hero_box)) return THE_HERO;
    for (int i = 0; i < w->rock_count; i++) {
        const Rock *r = &w->rock[i];
        *who = i;
        if (r != self && here(w, r) && overlap(x, y, b, r->x, r->y, &rock_box[r->kind])) return A_ROCK;
    }
    for (int i = 0; i < w->fight.count; i++) { /* bodies too */
        const Creature *c = &w->fight.c[i];
        *who = i;
        if (c->live && c->level == w->no && overlap(x, y, b, c->x, c->y, &creature_box)) return SOMEBODY;
    }
    for (int i = 0; i < lv->thing_count; i++)
        if (overlap(x, y, b, lv->things[i].row * 32 - 16, lv->things[i].col * 32 - 24, lv->things[i].kind == THING_SIGN ? &sign_box : &ladder_box)) return SOMETHING;
    for (int i = 0; i < BLOCKS_MAX; i++) {
        const Block *m = &w->magic.block[i];
        if (m->live && m->level == w->no && overlap(x, y, b, m->row * 32 + 8, m->col * 32 - 8, &creature_box)) return SOMETHING;
    }
    return at_gate(w, x, y, b) ? SOMETHING : CLEAR;
}

static int meets(const World *w, const Rock *self, int x, int y, int *who) { return meets_box(w, self, &rock_box[self->kind], x, y, who); }

int gateway_blocked(const World *w, int row, int col)
{
    int who;
    return meets_box(w, NULL, &gate_box, gate_x(row), gate_y(col), &who) != CLEAR;
}

int gateway_hit_by(const World *w, int x, int y) { return at_gate(w, x - 2, y - 10, &flying_box); }

/* CODE.2 0048:44f3 */
void gateway_tick(World *w)
{
    enum { OTHERWORLD = 0x1E, OTHER_ROW = 0x3C, OTHER_COL = 0x1A };
    if (!at_gate(w, w->hx, w->hy, &hero_box) || w->count <= OTHERWORLD) return;
    w->story.gate[1] = 0;
    w->story.home[0] = (uint8_t)w->no;
    w->story.home[1] = (uint8_t)w->row;
    w->story.home[2] = (uint8_t)w->col;
    rules_travel(w, OTHERWORLD, OTHER_ROW, OTHER_COL);
}

/* CODE.2 0048:4697: they roll into pits and down ladders as readily as over the floor. */
static int room_for(const World *w, const Rock *r, int x, int y)
{
    const Level *lv = w->levels[w->no];
    for (int i = 0; i < 4; i++) {
        int row = (x + (i & 1 ? foot[r->kind][0] : 4)) >> 5, col = (y + (i & 2 ? foot[r->kind][1] : 28)) >> 5;
        if (row < 0 || col < 0 || row >= lv->h || col >= lv->w || lv->tile[row][col] < 0x17 || lv->tile[row][col] > 0x28) return 0;
    }
    return 1;
}

static void unweigh(World *w, Rock *r)
{
    int row = r->on_row, col = r->on_col;
    r->on_row = r->on_col = 0xFF;
    if (row != 0xFF) rules_weigh(w, r->level, row, col, -HERO_WEIGHT);
}

/* CODE.2 0048:c075 */
static void vanish(World *w, Rock *r) { r->live = 0; unweigh(w, r); }

static int portal_on(const World *w, int row, int col)
{
    const Level *lv = w->levels[w->no];
    return lv->tile[row][col] == 0x24 && (lv->sq[row][col].flags & (SQ_LINK | SQ_ACTIVE)) == (SQ_LINK | SQ_ACTIVE);
}

/* CODE.2 0048:45f8: its weight, portals and pits, once it has moved. The scripts of a plate may do anything. */
static void settle(World *w, Rock *r)
{
    int row, col, level = w->no;
    rock_square(r, &row, &col);
    if (r->on_row != row || r->on_col != col) {
        unweigh(w, r);
        if (!r->live || w->no != level) return;
        r->on_row = (uint8_t)row;
        r->on_col = (uint8_t)col;
        rules_weigh(w, r->level, row, col, HERO_WEIGHT);
        if (!r->live || w->no != level) return;
    }
    r->beam = (uint8_t)portal_on(w, row, col);
    int t = world_level(w)->tile[row][col];
    if (t == 0x25 || t == 0x26) vanish(w, r);
}

/* CODE.2 0048:43b7 and 0048:1d39: a portal may turn what goes through it, and nothing survives landing on something. */
static void travel(World *w, Rock *r)
{
    int row, col, who;
    rock_square(r, &row, &col);
    r->beam = 0;
    int turn = rules_portal_turn(w, row, col);
    if (!rules_portal(w, &row, &col)) return;
    if (r->kind == BOULDER) r->dir = (uint8_t)((r->dir + (turn >> 1)) & 3);
    r->x = (int16_t)(row * 32 + 8);
    r->y = (int16_t)(col * 32 - 16);
    if (meets(w, r, r->x, r->y, &who)) vanish(w, r);
    else settle(w, r);
}

/* CODE.2 0048:c5a7: one that rolls already only changes direction. */
void rock_roll(World *w, int i, int facing, int on)
{
    Rock *r = &w->rock[i];
    if ((facing & 1) || r->kind != BOULDER) return;
    r->dir = (uint8_t)(facing >> 1 & 3);
    if (r->state == REST) r->state = on ? ROLL_ON : ROLL_ONCE;
    r->wait = 0;
}

/* CODE.2 0048:c5fe */
static void turn(World *w, Rock *r)
{
    enum { STEP = 8 };
    int who = -1, side = r->dir & 1 ? 5 : 0, x = r->x + way[r->dir][0] * STEP, y = r->y + way[r->dir][1] * STEP;
    r->frame = (uint8_t)(r->frame % 5 + side);
    int what = meets(w, r, x, y, &who);
    if (!what && room_for(w, r, x, y)) {
        r->x = (int16_t)x;
        r->y = (int16_t)y;
        r->frame = (uint8_t)((r->frame - side + (r->dir & 2 ? 4 : 1)) % 5 + side);
        settle(w, r);
        return;
    }
    if (what == THE_HERO) hero_hurt(w, dice(w, 3, 4), 0, HIT_WEAPON);
    if (what == SOMEBODY) creature_hurt(w, who, dice(w, 3, 4), 0, HIT_WEAPON, 0);
    if (what == A_ROCK) rock_roll(w, who, r->dir * 2, 0);
    if (r->state == ROLL_ON) r->dir = (uint8_t)((r->dir + 2) & 3);
    else r->state = REST;
}

void rocks_tick(World *w)
{
    int level = w->no;
    if (w->bumped > 0) w->bumped -= 2;
    if (w->heavy > 0) w->heavy--;
    for (int i = 0; i < w->rock_count && w->no == level; i++) {
        Rock *r = &w->rock[i];
        int row, col;
        if (!here(w, r)) continue;
        rock_square(r, &row, &col);
        if (r->beam && portal_on(w, row, col)) { travel(w, r); continue; }
        /* A boulder first weighs on a plate when it moves; a pillar does from the start. */
        if (world_level(w)->tile[row][col] == 0x26 || portal_on(w, row, col) || (r->kind == PILLAR && r->on_row == 0xFF)) settle(w, r);
        if (!r->live || r->beam || r->state == REST || w->no != level) continue;
        if (r->wait > 2) { r->wait = (uint8_t)(r->wait - 2); continue; }
        r->wait = 4;
        turn(w, r);
    }
}

/* CODE.2 0048:c491 for a boulder, 0048:aa1b for a pillar. */
int rocks_push(World *w, int i, int x, int y, int facing)
{
    Rock *r = &w->rock[i];
    int fresh = w->bumped <= 0, who;
    if (fresh) w->bumped = hero_delay(w);
    if (r->kind == BOULDER) {
        if (fresh && r->state != REST && ((facing + 1) & 7) / 2 != r->dir) hero_hurt(w, dice(w, 2, 3), 0, HIT_WEAPON);
        if (fresh) rock_roll(w, i, facing, 0);
        return 0;
    }
    int nx = r->x + x - w->hx, ny = r->y + y - w->hy, what = meets(w, r, nx, ny, &who);
    if ((what && what != THE_HERO) || !room_for(w, r, nx, ny)) return 0;
    if (what == THE_HERO) { /* they come along; is anything behind them? */
        int hx = w->hx, hy = w->hy;
        w->hx = w->hy = -10000;
        what = meets(w, r, nx, ny, &who);
        w->hx = hx;
        w->hy = hy;
        if (what) return 0;
    }
    r->x = (int16_t)nx;
    r->y = (int16_t)ny;
    w->heavy = 2;
    if (fresh && rules_roll(w) % 8 < 3) hero_tire(w, 1);
    settle(w, r);
    return 1;
}

/* CODE.2 1f74:2765 */
void rocks_script(World *w, int op, int row, int col, int dir)
{
    for (int i = 0; i < w->rock_count; i++) {
        Rock *r = &w->rock[i];
        if (!here(w, r) || r->kind != BOULDER || r->row != row || r->col != col) continue;
        if (op == 7) r->state = REST;
        else rock_roll(w, i, dir, op == 5);
        return;
    }
}

/* CODE.2 0048:2df4: a gate waits for the living, but not for these. */
void rocks_crush(World *w, int row, int col)
{
    for (int i = 0; i < w->rock_count; i++) {
        int y, x;
        if (!here(w, &w->rock[i])) continue;
        rock_square(&w->rock[i], &y, &x);
        if (y == row && x == col) vanish(w, &w->rock[i]);
    }
}

void rocks_start(World *w)
{
    w->rock_count = 0;
    for (int l = 0; l < w->count; l++) {
        RockStart s[64];
        int n = level_rocks(&w->game->levels, (uint32_t)l, s, 64);
        for (int i = 0; i < n && w->rock_count < ROCKS_MAX; i++)
            w->rock[w->rock_count++] = (Rock){ .x = (int16_t)(s[i].row * 32 + 8), .y = (int16_t)(s[i].col * 32 - 16), .live = 1, .level = (uint8_t)l,
                                               .kind = s[i].pillar ? PILLAR : BOULDER, .state = s[i].state, .dir = s[i].dir & 3, .row = s[i].row, .col = s[i].col,
                                               .on_row = 0xFF, .on_col = 0xFF };
    }
}
