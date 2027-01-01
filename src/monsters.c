#include "rules.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Messages in the player's TEXT file. */
enum { TEXT_WEAPON_CLASS = 0x2E, TEXT_NO_THROW = 0x70, TEXT_ARMS_UNDER = 0x73, TEXT_TOO_CLOSE = 0x28, TEXT_ABSORBED = 0x3A, TEXT_GAINED = 0x44, TEXT_NO_QUIVER = 0x48, TEXT_NO_ARROWS = 0x49,
       TEXT_POISONED = 0x59, TEXT_NOTHING = 0x5A, TEXT_MISSED = 0x5B, TEXT_HIT = 0x5C, TEXT_VIOLENT = 0x5D, TEXT_WAS_HIT = 0x7D,
       TEXT_WAS_MISSED = 0x7E, TEXT_BREAKS = 0x8A, TEXT_KILLED = 0x8B, TEXT_NO_ROOM = 0x96, TEXT_RESTED_ONE = 0x97, TEXT_RESTED = 0x3D,
       TEXT_LEVEL_GAINED = 0xA5, TEXT_CREATURE = 0xAA };

/* NPC record: see docs/formats.md. */
enum { N_NAMED, N_HP = 2, N_HP_DICE, N_ARMOUR, N_ATTACK, N_FACING, N_ART, N_FRAMES, N_DAMAGE, N_AGILITY, N_DELAY, N_SPELL, N_WEAK, N_FLAGS };
enum { F_PEACEFUL = 4, F_TALKS = 8, F_CORPSE = 0x10, F_VENOM = 0x40, F_BUMPS = 0x80, F_HOSTILE = 0x100, F_FLIES = 0x200, F_IMMUNE = 0x400, F_GAZE = 0x800,
       F_FOREVER = 0x1000, F_FIREPROOF = 0x2000, F_GROUNDED = 0x4000, F_NO_POISON = 0x8000 };
enum { LEADER = 35, LEADERS_GUARD = 43, STAFF_INCARNATE = 49, REFLECTION = 121 };
enum { SERPENT_STAFF = 138, SILVER_SWORD = 191, RUSTED = 99, WARMONGER = 100, ABSORBER = 120, POISON_FLASK = 130, POISON_ARROW = 151, PLAIN_ARROW = 153,
       BROKEN_GLASS = 12, FOREVER = 30000, SPECIAL = 114, SPECIAL_END = 123 };
enum { DECANTER = 144, BALTHAZAR = 46, RUSTED_SPEAKS = 69, WARMONGER_SPEAKS = 70 };
enum { DECANTER_BROKEN = 18, SWORD_POWER = 27 }; /* conversation variables */
enum { K_ARROW = 7, K_FLASK = 8, K_BLADE = 9 };

static const int8_t way[4][2] = { { -1, 0 }, { 0, 1 }, { 1, 0 }, { 0, -1 } };

static const uint8_t *info(const World *w, int item) { return object_info(w->game, w->item[item].type); }
static int kind_of(const World *w, int item) { return info(w, item)[OB_KIND] & 0x3F; }
static int roll(World *w, int n) { return (int)(rules_roll(w) % (uint32_t)n); }

static int dice(World *w, int count, int sides)
{
    int sum = 0;
    for (int i = 0; i < count; i++) sum += 1 + roll(w, sides);
    return sum;
}

/* CODE.2 1f74:365b: a byte of dice; one one-sided die is no damage. */
static int dice_byte(World *w, int b) { return b ? dice(w, (b >> 4) + 1, (b & 15) + 1) : 0; }

const uint8_t *creature_info(const World *w, int id) { return w->game->npcs + 2 + 16 * (id < w->game->npc_count ? id : 0); }

static int flags_of(const World *w, int id) { const uint8_t *r = creature_info(w, id); return r[N_FLAGS] | r[N_FLAGS + 1] << 8; }
int creature_flags(const World *w, const Creature *c) { return flags_of(w, c->id); }
int creature_person(const World *w, const Creature *c)
{
    return creature_info(w, c->id)[N_FRAMES] >= 100 && !((c->id == LEADER || c->id == LEADERS_GUARD) && (c->flags & C_HOSTILE));
}
int creature_talks(const World *w, const Creature *c)
{
    return c->live && c->hp > 0 && (creature_flags(w, c) & F_TALKS) && !(c->id < STORY_KINDS && (w->story.npc[c->id] & NPC_SILENT));
}

void creature_name(const World *w, const Creature *c, char *out, int n)
{
    char *t = text_load(&w->game->text, (uint32_t)(TEXT_CREATURE + c->id));
    snprintf(out, (size_t)n, "%s", t ? t : "?");
    free(t);
}

static int row_at(int x) { return (x + 10) >> 5; }
static int col_at(int y) { return (y + 28) >> 5; }
void creature_square(const Creature *c, int *row, int *col) { *row = row_at(c->x); *col = col_at(c->y); }

static int here(const World *w, const Creature *c) { return c->live && c->level == w->no; }
static int tall_as_plate(const World *w, const Creature *c) { return !(creature_flags(w, c) & F_FLIES); }

/* ---- Where things are ---- */

static int hero_touches(int hx, int hy, const Creature *c)
{
    int dx = (hy - hx) - (c->y - c->x), dy = (hx + hy) - (c->x + c->y); /* dy counts half pixels */
    return dx > -16 && dx < 16 && dy < 24 && dy > -12;
}

int creature_touches(const Creature *c, int x, int y) { return hero_touches(x, y, c); }

static int apart(int hx, int hy, const Creature *c)
{
    int dx = (hy - hx) - (c->y - c->x), dy = (hx + hy) - (c->x + c->y) - 6;
    return abs(dx) + abs(dy);
}

/* Only counts when the hero would be coming closer, so nobody gets stuck. */
static int at(const World *w, int x, int y, int bodies)
{
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        if (!here(w, c) || (c->hp <= 0) != bodies || !hero_touches(x, y, c)) continue;
        if (hero_touches(w->hx, w->hy, c) && apart(x, y, c) >= apart(w->hx, w->hy, c)) continue;
        return i;
    }
    return -1;
}

int monsters_at(const World *w, int x, int y) { return at(w, x, y, 0); }
int monsters_body(const World *w, int x, int y) { return at(w, x, y, 1); }

int monsters_on(const World *w, int row, int col)
{
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        if (here(w, c) && row_at(c->x) == row && col_at(c->y) == col) return 1;
    }
    return 0;
}

int monsters_seen(const World *w, const Creature *c)
{
    const Level *lv = w->levels[c->level];
    int r = row_at(c->x), k = col_at(c->y), dx = (c->y - c->x) - (w->hy - w->hx), dy = (c->x + c->y - w->hx - w->hy) / 2;
    return here(w, c) && r >= 0 && k >= 0 && r < lv->h && k < lv->w && lv->seen[r][k] && abs(dx) < 220 && abs(dy) < 110;
}

/* CODE.2 0048:4158: a floor square a creature may set foot on. */
static int floor_for(const World *w, const Creature *c, int x, int y)
{
    const Level *lv = w->levels[c->level];
    int r = row_at(x), k = col_at(y);
    if (!level_walkable(lv, r, k) || world_blocked(w, r, k)) return 0;
    if (lv->sq[r][k].flags & SQ_THING) return 0;
    int t = lv->tile[r][k];
    if (t == 0x1D && lv->art[11] == KIND_HARMFUL) return 0;
    return (t != 0x25 && t != 0x26) || !tall_as_plate(w, c);
}

static int bump_creature(const World *w, const Creature *c, int x, int y)
{
    if (rocks_near(w, x, y, c->x, c->y)) return 1;
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *o = &w->fight.c[i];
        if (o == c || !here(w, o) || o->hp <= 0) continue;
        int dx = abs((y - x) - (o->y - o->x)), dy = abs((x + y) - (o->x + o->y));
        if (dx >= 16 || dy >= 24) continue;
        int was = abs((c->y - c->x) - (o->y - o->x)) + abs((c->x + c->y) - (o->x + o->y));
        if (dx + dy < was) return 1;
    }
    return 0;
}

static int bump_hero(const World *w, const Creature *c, int x, int y)
{
    Creature to = *c;
    to.x = (int16_t)x;
    to.y = (int16_t)y;
    return hero_touches(w->hx, w->hy, &to) && apart(w->hx, w->hy, &to) < apart(w->hx, w->hy, c);
}

/* Moves a creature, with its weight and whatever is under the new square. */
static void move_to(World *w, Creature *c, int x, int y)
{
    int r0 = row_at(c->x), c0 = col_at(c->y), r = row_at(x), k = col_at(y);
    c->x = (int16_t)x;
    c->y = (int16_t)y;
    if ((r == r0 && k == c0) || !tall_as_plate(w, c)) return;
    rules_weigh(w, c->level, r0, c0, -HERO_WEIGHT);
    rules_weigh(w, c->level, r, k, HERO_WEIGHT);
    if (c->hp > 0 && c->level == w->no && rules_portal(w, &r, &k)) {
        rules_weigh(w, c->level, row_at(x), col_at(y), -HERO_WEIGHT);
        c->x = (int16_t)(r * 32 + 8);
        c->y = (int16_t)(k * 32 - 8);
        c->frozen = 4;
        rules_weigh(w, c->level, r, k, HERO_WEIGHT);
    }
}

/* ---- Filling the levels ---- */

uint16_t item_wear(const World *w, int type)
{
    const uint8_t *o = object_info(w->game, type);
    if (type == RUSTED || type == WARMONGER || type == SILVER_SWORD) return FOREVER;
    if (o[OB_KIND] & 0x40) return (uint16_t)((o[OB_KIND] & 0x3F) == 10 ? 6000 : o[OB_WEIGHT] * 250);
    return (o[OB_KIND] & 0x3F) == 1 ? 7500 : o[OB_CHARGES];
}

/* A square's record in LEVELS goes: count, items, flag, type, extra bytes. Type 9 is a creature. */
void monsters_start(World *w, int with_items)
{
    Fight *f = &w->fight;
    memset(f, 0, sizeof *f);
    f->level = 1;
    f->goal = 500;
    f->skill[BLADES] = 1;
    for (int i = 0; i < WEAPONS; i++) f->practice_goal[i] = 10;
    for (int i = SPECIAL; i <= SPECIAL_END; i++) f->charge[i - SPECIAL] = object_info(w->game, i)[OB_CHARGES];
    Level *lv = malloc(sizeof *lv);
    for (int l = 0; lv && l < w->count; l++) {
        if (level_load(&w->game->levels, (uint32_t)l, lv)) continue;
        for (int k = 0; k < lv->start_count && f->count < CREATURES_MAX; k++) {
            const StartItems *s = &lv->start[k];
            if (s->type[s->count + 1] != 9) continue;
            int id = s->type[s->count + 2];
            const uint8_t *r = creature_info(w, id);
            Creature *c = &f->c[f->count++];
            *c = (Creature){ .x = (int16_t)(s->row * 32), .y = (int16_t)(s->col * 32), .items = -1, .live = 1, .level = (uint8_t)l,
                             .id = (uint8_t)id, .dir = r[N_FACING] & 3 };
            c->hp = c->hp_max = (int16_t)(r[N_HP] * 4 + (r[N_HP_DICE] ? dice(w, r[N_HP_DICE], 10) : 0));
            c->wait = (int16_t)(1 + roll(w, r[N_DELAY] + 1));
            c->frame = r[N_FRAMES] >= 100 ? 0 : c->dir;
            if (flags_of(w, id) & F_HOSTILE) c->flags = C_HOSTILE;
            if (c->hp <= 0) { /* a body from the start */
                const Image *im = game_image(w->game, w->game->art_npc + r[N_ART]);
                c->frame = (uint8_t)(im ? im->frames - 1 : 0);
            }
            if (with_items) { /* what lay on this square belongs to the creature */
                Square *q = &w->levels[l]->sq[s->row][s->col];
                c->items = q->items;
                q->items = -1;
                for (int i = c->items; i >= 0 && (q->flags & SQ_PLATE); i = w->item[i].next) w->levels[l]->plates[q->value].load -= item_weight(w, i);
            }
            if (tall_as_plate(w, c) && (w->levels[l]->sq[s->row][s->col].flags & SQ_PLATE))
                w->levels[l]->plates[w->levels[l]->sq[s->row][s->col].value].load += HERO_WEIGHT;
        }
    }
    free(lv);
}

/* ---- The hero gets better, tired or hurt ---- */

/* CODE.2 0048:a25a */
void hero_learn(World *w, int exp)
{
    static const uint8_t health[12] = { 0, 1, 1, 2, 2, 3, 3, 3, 4, 4, 4, 5 };
    static const uint8_t points[12][2] = { { 0, 0 }, { 1, 10 }, { 2, 5 }, { 2, 10 }, { 4, 5 }, { 3, 10 }, { 6, 5 }, { 6, 5 }, { 4, 10 }, { 8, 5 }, { 8, 5 }, { 5, 10 } };
    Fight *f = &w->fight;
    Magic *m = &w->magic;
    m->exp += exp;
    while (m->exp >= f->goal && f->level < 12) {
        f->level++;
        f->goal = f->goal * 2 == 0x7D000 ? 0x927C0 : f->goal * 2;
        int k = f->level - 1, hp = dice(w, health[k], 10), sp = dice(w, points[k][0], points[k][1]); /* the original counts from 0 */
        m->health += hp;
        m->health_max += hp;
        m->points += sp;
        m->points_max += sp;
        rules_text(w, TEXT_LEVEL_GAINED, NULL);
    }
}

/* CODE.2 0048:a377 */
void hero_practise(World *w, int k, int points)
{
    Fight *f = &w->fight;
    if (k < 0 || k >= WEAPONS) return;
    f->practice[k] = (uint16_t)(f->practice[k] + points);
    if (f->practice[k] < f->practice_goal[k]) return;
    f->practice[k] = (uint16_t)(f->practice[k] - f->practice_goal[k]);
    if (f->practice_goal[k] < 0x1400) f->practice_goal[k] = (uint16_t)(f->practice_goal[k] * 2);
    if (f->skill[k] < 10) f->skill[k]++;
    char *name = text_load(&w->game->text, (uint32_t)(TEXT_WEAPON_CLASS + k));
    rules_text(w, TEXT_GAINED, name);
    free(name);
    hero_learn(w, 57);
}

/* CODE.2 0048:bd89 */
void hero_tire(World *w, int by)
{
    Fight *f = &w->fight;
    int8_t *endurance = &w->magic.attribute[ENDURANCE];
    f->strain = (uint8_t)(f->strain + (by < 1 ? 1 : by));
    if (f->strain <= *endurance + 3 || *endurance < 2) return;
    f->strain = 2;
    f->tired++;
    --*endurance;
}

/* CODE.2 1f74:1c90 */
int hero_rest(World *w, int by)
{
    Fight *f = &w->fight;
    if (!f->tired) return 0;
    if (by > f->tired) by = f->tired;
    f->tired = (uint8_t)(f->tired - by);
    w->magic.attribute[ENDURANCE] = (int8_t)(w->magic.attribute[ENDURANCE] + by);
    return by;
}

/* CODE.2 1f74:7708: next to nothing carried helps, and each 10 kg too much hurts. Weights are half kilograms. */
static int overload(const World *w)
{
    int load = pack_weight(w), most = w->magic.attribute[STRENGTH] * 10;
    return load >= most ? (load - most) / 20 + 1 : 0;
}

int hero_agility(const World *w)
{
    int over = overload(w), light = pack_weight(w) < w->magic.attribute[STRENGTH];
    return w->magic.attribute[AGILITY] - over + (!over && light);
}

int hero_now(const World *w, int a) { return a == AGILITY ? hero_agility(w) : w->magic.attribute[a]; }

/* The original keeps these apart (DS:6d88). Here they follow from what is running. */
int hero_normal(const World *w, int a)
{
    const Magic *m = &w->magic;
    int n = m->attribute[a] - (m->timer[a] ? 2 : 0);
    if (m->timer[T_RAGE]) n -= a == STRENGTH || a == ENDURANCE ? 2 : a == AGILITY ? -2 : 0;
    return n - w->story.gear[a] + (a == ENDURANCE ? w->fight.tired : 0);
}

/* CODE.2 1f74:19bd and 1f74:7708. Sandals and boots help, by their effect numbers (1f74:1d06). */
int hero_delay(const World *w)
{
    const Magic *m = &w->magic;
    int n = 5, over = overload(w), agility = hero_agility(w), endurance = m->attribute[ENDURANCE];
    n += agility >= 15 ? -1 : agility < 10 ? 10 - agility : 0;
    if (over) n += over + 1;
    if (endurance < 10) n += ((10 - endurance) >> 1) + 1;
    for (int s = SLOT_HEAD; s <= SLOT_LEFT; s++) {
        int fx = w->pack[s] >= 0 ? info(w, w->pack[s])[OB_ICON + 2] : 0;
        n -= fx == 137 ? 1 : fx == 138 || fx == 139 || fx == 207 ? 2 : 0;
    }
    n -= (m->timer[T_SWIFT] != 0) + (m->timer[T_RAGE] != 0);
    return n < 1 ? 1 : n;
}

/* CODE.2 1f74:34cc: armour gives less as it wears, but never less than half. */
int hero_armour(const World *w)
{
    int sum = 0;
    for (int s = SLOT_HEAD; s <= SLOT_LEFT; s++) {
        if (w->pack[s] < 0) continue;
        int n = info(w, w->pack[s])[0] >> 4;
        if (s >= SLOT_RIGHT && !(info(w, w->pack[s])[4] == 100)) continue; /* only shields count in the hand */
        if (s == SLOT_BODY) {
            int less = (7500 - (int)w->item[w->pack[s]].charges) / 500;
            n = n - less < n / 2 ? n / 2 : n - less;
        }
        sum += n;
    }
    return sum;
}

static void weapon_breaks(World *w, int slot)
{
    char name[80];
    item_name(w, w->pack[slot], name, sizeof name);
    rules_text(w, TEXT_BREAKS, name);
    snprintf(w->broke, sizeof w->broke, "%.95s", w->say);
    rules_free_item(w, w->pack[slot]);
    w->pack[slot] = -1;
}

/* CODE.2 1f74:317a */
static void wear_out(World *w, int slot, int damage)
{
    Item *it = &w->item[w->pack[slot]];
    int by = damage > 1 ? damage * 3 : damage;
    if (slot == SLOT_BODY) { it->charges = (uint16_t)(it->charges > by ? it->charges - by : 0); return; }
    if (it->charges == FOREVER) return;
    if (it->charges > by) it->charges = (uint16_t)(it->charges - by);
    else weapon_breaks(w, slot);
}

/* CODE.2 0048:b07b, the hero's half. */
void hero_hurt(World *w, int damage, int poison, int kind)
{
    Fight *f = &w->fight;
    Magic *m = &w->magic;
    if (f->dead) return;
    if (m->timer[T_RAGE]) damage *= 2;
    if (gear_worn(w, GEAR_CHAIN)) damage -= damage >> 2;
    if (gear_worn(w, GEAR_PLATE)) damage -= damage * 4 / 10;
    if (damage < 1) damage = 1;
    if (kind == HIT_FIRE && m->timer[T_FIRE_SHIELD]) damage = 1;
    if (kind == HIT_LIGHTNING && m->timer[T_LIGHT_SHIELD]) damage = 1;
    for (int s = SLOT_RIGHT; s <= SLOT_LEFT && kind != HIT_WEAPON && kind != HIT_MISSILE; s++) {
        uint8_t *left = &f->charge[ABSORBER - SPECIAL];
        if (w->pack[s] < 0 || w->item[w->pack[s]].type != ABSORBER || !*left) continue;
        int n = damage < *left ? damage : *left;
        *left = (uint8_t)(*left - n);
        damage -= n;
        rules_numbers(w, TEXT_ABSORBED, n, 0);
        if (!damage) return;
    }
    int armour = hero_armour(w);
    if (armour > 0) {
        if (w->pack[SLOT_BODY] >= 0) wear_out(w, SLOT_BODY, damage < armour ? damage : armour);
        damage = damage > armour ? damage - armour : 1;
    }
    m->health -= damage;
    f->shown = (uint8_t)(damage > 99 ? 99 : damage);
    f->shown_for = 6;
    if (poison && !f->poisoned) { f->poisoned = 1; rules_text(w, TEXT_POISONED, NULL); }
    if (m->health > 0) return;
    m->health = 0;
    if (f->saved) { f->saved = 0; m->health = m->health_max; rules_say(w, "You come back from the dead."); }
    else if (!w->small_pack) f->dead = 1; /* the original only looks every six seconds */
}

/* ---- Hurting creatures ---- */

static int index_of(const World *w, const Creature *c) { return (int)(c - w->fight.c); }

/* CODE.2 0048:af1b */
static void enrage(World *w, Creature *c)
{
    c->flags |= C_HOSTILE;
    if (c->id < STORY_KINDS) w->story.npc[c->id] |= NPC_SILENT; /* no more talk with their like */
}

/* CODE.2 0048:af57 */
void creature_provoke(World *w, Creature *c)
{
    enrage(w, c);
    if (c->id != LEADER) return;
    for (int i = 0; i < w->fight.count; i++)
        if (here(w, &w->fight.c[i]) && w->fight.c[i].id == LEADERS_GUARD) enrage(w, &w->fight.c[i]);
}

/* CODE.2 0048:aebe */
static void provoke(World *w, Creature *c)
{
    if (!(creature_flags(w, c) & (F_PEACEFUL | F_FOREVER)) && !creature_person(w, c)) creature_provoke(w, c);
}

static void drop_all(World *w, Creature *c)
{
    int row, col, i = c->items;
    creature_square(c, &row, &col);
    c->items = -1;
    while (i >= 0) { int n = w->item[i].next; rules_let_fall(w, c->level, row, col, i); i = n; }
}

void creature_vanish(World *w, Creature *c)
{
    int row, col;
    creature_square(c, &row, &col);
    c->live = 0;
    if (tall_as_plate(w, c)) rules_weigh(w, c->level, row, col, -HERO_WEIGHT);
}

/* CODE.2 0048:b07b */
void creature_hurt(World *w, int i, int damage, int poison, int kind, int by_hero)
{
    Creature *c = &w->fight.c[i];
    if (c->id == REFLECTION) { hero_hurt(w, damage, poison, kind); return; }
    if (!c->live || c->hp <= 0 || creature_person(w, c)) return;
    const uint8_t *r = creature_info(w, c->id);
    int fl = creature_flags(w, c);
    if (c->id == STAFF_INCARNATE ? damage != 3000 : (fl & F_FOREVER) != 0) return;
    if (by_hero) provoke(w, c);
    if (kind && (fl & F_IMMUNE)) damage = poison = 0;
    if ((kind == HIT_OTHER && (fl & F_NO_POISON)) || (kind == HIT_FIRE && (fl & F_FIREPROOF)) || (kind == HIT_LIGHTNING && (fl & F_GROUNDED))) damage >>= 2;
    if (kind == HIT_MISSILE && r[N_WEAK] == K_BLADE + MISSILES) damage += damage >> 2;
    c->shown = (uint8_t)(damage > 99 ? 99 : damage);
    c->shown_for = 3;
    c->hp = (int16_t)(damage > c->hp ? 0 : c->hp - damage);
    if (poison && !(fl & F_NO_POISON)) c->flags |= C_POISONED;
    if (c->hp > 0) return;
    const Image *im = game_image(w->game, w->game->art_npc + r[N_ART]);
    if (fl & F_CORPSE) c->frame = (uint8_t)(im ? im->frames - 1 : 0);
    if (c->id < STORY_KINDS) w->story.npc[c->id] |= NPC_DEAD | NPC_SILENT;
    drop_all(w, c);
    if (!r[N_NAMED]) {
        char name[80];
        creature_name(w, c, name, sizeof name);
        rules_text(w, TEXT_KILLED, name);
    }
    hero_learn(w, r[N_HP] * 4 + (r[N_HP_DICE] ? dice(w, r[N_HP_DICE], 10) : 0) + r[N_ATTACK] * 13 + r[N_AGILITY] + r[N_ARMOUR] +
                  (r[N_SPELL] ? 247 : 0) + (fl & F_VENOM ? 123 : 0));
}

int monsters_hit_by(World *w, int x, int y, int by_hero, int fresh)
{
    if (!by_hero && fresh) return -1; /* still leaving whoever cast it */
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        if (!here(w, c) || c->hp <= 0) continue;
        int dx = (y - x) - (c->y + 24 - c->x - 8), dy = (x + y) - (c->x + c->y + 32);
        if (abs(dx) < 14 && abs(dy) < 20) return i;
    }
    return -1;
}

int hero_hit_by(const World *w, int x, int y)
{
    int dx = (y - x) - (w->hy + 24 - w->hx - 8), dy = (x + y) - (w->hx + w->hy + 32);
    return abs(dx) < 12 && abs(dy) < 14;
}

/* CODE.2 0048:ba93 */
void monsters_freeze(World *w, int ticks)
{
    for (int i = 0; i < w->fight.count; i++) {
        Creature *c = &w->fight.c[i];
        if (monsters_seen(w, c)) c->wait = (int16_t)(c->wait + ticks > 20000 ? 20000 : c->wait + ticks);
    }
}

/* CODE.2 0048:bad0 */
int monsters_slay(World *w)
{
    int n = 0;
    for (int i = 0; i < w->fight.count; i++) {
        Creature *c = &w->fight.c[i];
        if (!here(w, c) || c->hp <= 0 || creature_info(w, c->id)[N_NAMED] || creature_person(w, c)) continue;
        if (abs(c->x - w->hx) > 0x80 || abs(c->y - w->hy) > 0x80) continue;
        creature_hurt(w, i, 2000, 0, HIT_WEAPON, 1);
        n++;
    }
    return n;
}

/* CODE.2 0048:bb93 */
void monsters_zap(World *w, int i)
{
    Creature *c = &w->fight.c[i];
    const Level *lv = w->levels[c->level];
    if (creature_person(w, c) || c->hp <= 0) return;
    provoke(w, c);
    for (int tries = 0; tries < 500; tries++) {
        int r = roll(w, lv->h), k = roll(w, lv->w), x = r * 32 + 8, y = k * 32 - 8;
        if (lv->tile[r][k] < 0x1B || lv->tile[r][k] > 0x1E || !floor_for(w, c, x, y) || bump_creature(w, c, x, y) || bump_hero(w, c, x, y)) continue;
        move_to(w, c, x, y);
        c->frozen = 4;
        return;
    }
}

/* ---- What creatures do ---- */

/* CODE.2 0048:b8b5 */
static void strike_hero(World *w, Creature *c)
{
    const uint8_t *r = creature_info(w, c->id);
    int fair = 1 + roll(w, 20), sum = (r[N_AGILITY] - hero_agility(w)) / 2 + r[N_ATTACK] + fair;
    int behind = (((w->facing + 1) & 7) >> 1) == c->dir;
    if (w->magic.timer[T_RAGE]) sum += 4;
    if (hero_unseen(w)) sum -= 4;
    if (gear_worn(w, GEAR_FEAR)) sum -= 4;
    if (behind) sum += 4;
    if (sum < 1) sum = 1;
    if ((creature_flags(w, c) & F_GAZE) && !gear_worn(w, GEAR_MIRROR)) { /* hit or miss, and nothing brings the hero back */
        w->magic.health = 0;
        w->fight.dead = DEAD_GAZE;
        return;
    }
    if (sum < 12) { rules_numbers(w, TEXT_WAS_MISSED, sum, 0); return; }
    int damage = dice_byte(w, r[N_DAMAGE]);
    if (fair != 20 && gear_worn(w, GEAR_FEAR)) damage -= damage / 4;
    if (behind) damage *= 2;
    rules_numbers(w, TEXT_WAS_HIT, sum, damage);
    hero_hurt(w, damage, (creature_flags(w, c) & F_VENOM) && !roll(w, 4), HIT_WEAPON);
}

/* CODE.2 0048:c83d */
static int toward_hero(const World *w, const Creature *c)
{
    int dx = w->hx - c->x, dy = w->hy - c->y;
    if (abs(dy) < 4) return dx >= 0 ? 2 : 0;
    if (abs(dx) <= 5) return dy > 0 ? 1 : 3;
    if (abs(dx) > abs(dy)) return dx > 0 ? 2 : 0;
    return dy > 0 ? 1 : 3;
}

static void creature_casts(World *w, Creature *c, int power)
{
    int spell = creature_info(w, c->id)[N_SPELL];
    if (spell == 9) rules_throw(w, rules_new_item(w, PLAIN_ARROW), c->x + 8, c->y + 24, c->dir * 2, 127, dice_byte(w, object_info(w->game, PLAIN_ARROW)[7]), 0, 1);
    else magic_shoot(w, spell, c->x + 8, c->y + 24, c->dir * 2, power);
}

/* People: CODE.2 0048:c91c, by the kind of standing they do. */
static void idle(World *w, Creature *c, int how)
{
    if (how == 103) {
        if (c->timer) c->timer--;
        else { c->timer = (uint8_t)(2 + roll(w, 8)); c->frame ^= 1; }
    } else if (how == 104) c->frame = (uint8_t)roll(w, 4);
    else if (how == 101 || how == 102) {
        if (c->timer) c->timer--;
        else c->timer = (uint8_t)(15 + roll(w, 15));
        c->frame = (uint8_t)(c->timer <= 15 ? 0 : how == 101 ? (c->timer & 1) + 1 : 1 + roll(w, 3));
    }
}

/* CODE.2 0048:c917 */
static void turn(World *w, Creature *c)
{
    const uint8_t *r = creature_info(w, c->id);
    int fl = creature_flags(w, c), frames = r[N_FRAMES], seen = monsters_seen(w, c), hostile = c->flags & C_HOSTILE;
    int spell = seen ? r[N_SPELL] : 0, tame = fl & F_BUMPS;
    if (frames >= 100) { idle(w, c, frames); return; }
    if (c->id == LEADER || c->id == LEADERS_GUARD) if (hostile) frames = 16;
    if (frames < 3) { /* a statue that spits spells */
        if (!spell) return;
        if (!c->timer) { c->timer = (uint8_t)(15 + roll(w, 10)); return; }
        c->timer--;
        if (c->timer == 10) { c->frame ^= 1; c->dir = (uint8_t)((c->dir + 2) & 3); }
        else if (c->timer == 1) creature_casts(w, c, dice(w, 15, 10));
        return;
    }
    int dir = c->dir;
    if (!c->timer) {
        if (hostile && !hero_unseen(w)) { dir = toward_hero(w, c); c->timer = 1; }
        else { dir = roll(w, 5); c->timer = (uint8_t)(5 + roll(w, 5) + (dir == 4 ? 10 : 0)); }
    }
    if (dir > 3) { c->dir = 4; c->timer--; return; }
    c->dir = (uint8_t)dir;
    c->frame = (uint8_t)dir;
    if (c->flags & C_PAUSE) { c->flags &= (uint8_t)~C_PAUSE; c->dir = 4; c->timer = (uint8_t)(10 + roll(w, 5)); return; }
    int far = (abs(w->hx - c->x) + abs(w->hy - c->y)) / 2 > 0x140, stopped_by_hero = 0, by = 0, speed = r[N_ART] == 0x12 ? 2 : 8;
    if (far) { c->dir = 4; c->timer = 5; return; }
    for (by = speed; by > 0; by -= 2) {
        int x = c->x + way[dir][0] * by, y = c->y + way[dir][1] * by;
        if (!floor_for(w, c, x, y) || bump_creature(w, c, x, y)) continue;
        if (bump_hero(w, c, x, y)) { stopped_by_hero = 1; continue; }
        break;
    }
    if (by > 0) {
        move_to(w, c, c->x + way[dir][0] * by, c->y + way[dir][1] * by);
        if (!c->live) return;
        if (spell && !roll(w, 10) && (!hostile || !hero_unseen(w))) {
            c->flags |= C_PAUSE;
            if (hostile) c->dir = (uint8_t)toward_hero(w, c);
            c->frame = (uint8_t)(c->dir + frames - 4);
            creature_casts(w, c, dice(w, 5, 5));
        } else {
            static const uint8_t gait[4] = { 0, 4, 0, 8 };
            c->step++;
            c->frame = (uint8_t)(dir + gait[frames == 8 || frames == 12 ? c->step & 1 : c->step & 3]);
        }
    } else if (stopped_by_hero && hostile && !tame) {
        c->step = 0;
        c->flags |= C_PAUSE;
        c->dir = (uint8_t)toward_hero(w, c);
        c->frame = (uint8_t)(c->dir + frames - 4);
        strike_hero(w, c);
    } else if (hostile && !tame) {
        c->dir = (uint8_t)roll(w, 4);
        c->timer = (uint8_t)(5 + roll(w, 5));
        return;
    } else {
        if (stopped_by_hero && tame) hero_hurt(w, 1, (fl & F_VENOM) && !roll(w, 4), HIT_WEAPON);
        c->dir = 4;
        c->frame = (uint8_t)((dir + 2) & 3);
        c->timer = (uint8_t)(5 + roll(w, 5));
        return;
    }
    c->frame = (uint8_t)(c->frame % frames);
    if (c->timer) c->timer--;
}

/* ---- Things thrown and shot ---- */

/* Pictures for some things in the air: CODE.2 DS:0799. Others look as they do on the floor. */
static int air_art(const World *w, int type)
{
    static const uint8_t t[][2] = { { 103, 39 }, { 104, 40 }, { 117, 41 }, { 109, 42 }, { 153, 43 }, { 152, 44 }, { 151, 45 } };
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (t[i][0] == type) return w->game->art_held + t[i][1];
    return w->game->art_floor_item + object_info(w->game, type)[OB_ICON];
}

/* CODE.2 0048:d757. dir is a facing, 0-7. */
int rules_throw(World *w, int item, int x, int y, int dir, int range, int power, int by_hero, int arrow)
{
    if (item < 0) return 0;
    const int8_t *d = w->game->walls.dir[dir & 7];
    for (int i = 0; i < MISSILES_MAX; i++) {
        Missile *m = &w->fight.m[i];
        if (m->live) continue;
        *m = (Missile){ (int16_t)(x + d[0] * 6), (int16_t)(y + d[1] * 6), (int16_t)item, (int16_t)power, (int16_t)air_art(w, w->item[item].type), 1,
                        (uint8_t)w->no, (uint8_t)(dir & 7), (uint8_t)((dir + 1) & 7), (uint8_t)(range > 127 ? 127 : range < 1 ? 1 : range), (uint8_t)by_hero, (uint8_t)arrow, 0 };
        return 1;
    }
    rules_free_item(w, item);
    return 0;
}

static void land(World *w, Missile *m)
{
    m->live = 0;
    int row = m->x >> 5, col = m->y >> 5;
    if (m->arrow && !roll(w, 25)) { rules_free_item(w, m->item); return; }
    if (kind_of(w, m->item) == K_FLASK) {
        if (w->item[m->item].type == DECANTER) { /* CODE.2 0048:ce15 */
            w->story.var[DECANTER_BROKEN] = 1;
            talk_start(w, BALTHAZAR, -1);
            for (int i = 0; i < w->fight.count; i++) if (here(w, &w->fight.c[i]) && w->fight.c[i].id == BALTHAZAR) creature_vanish(w, &w->fight.c[i]);
            hero_learn(w, 0x16C7);
        }
        rules_free_item(w, m->item);
        if ((m->item = (int16_t)rules_new_item(w, BROKEN_GLASS)) < 0) return;
    }
    rules_let_fall(w, m->level, row, col, m->item);
}

static void missile_flies(World *w, Missile *m)
{
    int by = m->dir == 1 || m->dir == 5 ? 4 : 8, type = w->item[m->item].type, poison = type == POISON_FLASK || type == POISON_ARROW;
    const int8_t *d = w->game->walls.dir[m->dir];
    for (int k = 0; k < 2; k++) { /* two of the original's clock ticks */
        int x = m->x + d[0] * by, y = m->y + d[1] * by;
        if (!level_walkable(world_level(w), x >> 5, y >> 5) || world_blocked(w, x >> 5, y >> 5) || rocks_hit_by(w, x, y) >= 0 || gateway_hit_by(w, x, y)) {
            if (rules_sphere(w, m->item, x >> 5, y >> 5)) m->live = 0;
            else land(w, m);
            return;
        }
        m->x = (int16_t)x;
        m->y = (int16_t)y;
        int i = monsters_hit_by(w, x, y, m->by_hero, m->left > 125), kind = m->arrow ? HIT_MISSILE : HIT_WEAPON;
        if (i >= 0) {
            creature_hurt(w, i, m->power, poison, kind, m->by_hero);
            land(w, m);
            return;
        }
        if (!m->by_hero && hero_hit_by(w, x, y)) { land(w, m); hero_hurt(w, m->power, poison, kind); return; }
        if (!--m->left) { land(w, m); return; }
    }
}

void monsters_leave(World *w)
{
    for (int i = 0; i < MISSILES_MAX; i++) if (w->fight.m[i].live) land(w, &w->fight.m[i]);
}

/* ---- The hero fights ---- */

static int hand_slot(int hand) { return hand ? SLOT_LEFT : SLOT_RIGHT; }

/* CODE.2 1f74:3350: some attacks need skill with that kind of weapon, some need charges. */
int attack_action(const World *w, int hand, int button)
{
    int item = w->pack[hand_slot(hand)];
    if (item < 0) return button ? 255 : 100;
    if (button > 1) return 0;
    const uint8_t *o = info(w, item);
    int act = o[4 + button], type = w->item[item].type, k = (o[OB_KIND] & 0x3F) - K_BLADE;
    if ((o[OB_KIND] & 0x40) && act >= 100 && act < 255 && k >= 0 && k < WEAPONS && hero_skill(w, k) < act % 10) return 255;
    if (act > 10 && act < 100) {
        int left = type >= SPECIAL && type <= SPECIAL_END ? w->fight.charge[type - SPECIAL] : o[OB_CHARGES] ? w->item[item].charges : 0;
        if (!left) return 255;
    }
    return act;
}

static int in_front(const World *w, int dir, int reach)
{
    const int8_t *d = w->game->walls.dir[dir & 7];
    int x = w->hx + d[0] * reach, y = w->hy + d[1] * reach, best = -1, near = 1 << 30;
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        if (!here(w, c) || c->hp <= 0 || !hero_touches(x, y, c)) continue;
        int k = apart(x, y, c);
        if (k < near) { near = k; best = i; }
    }
    return best;
}

int attack_near(const World *w, int i)
{
    const Creature *c = &w->fight.c[i];
    if (!here(w, c) || c->hp <= 0) return 0;
    for (int d = 0; d < 8; d++)
        for (int k = 0; k <= 12; k += 4)
            if (hero_touches(w->hx + w->game->walls.dir[d][0] * k, w->hy + w->game->walls.dir[d][1] * k, c)) return 1;
    return 0;
}

/* CODE.2 0048:b64e and 0048:b4b4 */
static void strike(World *w, int slot, int which, int target)
{
    Fight *f = &w->fight;
    const Magic *m = &w->magic;
    int item = w->pack[slot], type = item >= 0 ? w->item[item].type : -1, kind = item >= 0 ? kind_of(w, item) : 0;
    int k = item >= 0 && (info(w, item)[OB_KIND] & 0x40) ? kind - K_BLADE : -1;
    if (target < 0) target = in_front(w, w->facing, 8);
    if (target < 0) { rules_text(w, TEXT_NOTHING, NULL); return; }
    Creature *c = &f->c[target];
    if (creature_person(w, c) && c->id != REFLECTION) { rules_text(w, TEXT_VIOLENT, NULL); return; }
    const uint8_t *r = creature_info(w, c->id);
    int behind = (((w->facing + 1) & 7) >> 1) == c->dir;
    int sum = (hero_agility(w) - r[N_AGILITY]) / 2 + 1 + roll(w, 20) + (m->attribute[ACCURACY] - 12) / 2;
    if (m->attribute[ENDURANCE] < 10) sum += m->attribute[ENDURANCE] - 10;
    if (k >= 0) sum += hero_skill(w, k) - 1;
    if (gear_worn(w, GEAR_LUCK)) sum += 2;
    if (m->timer[T_WEAPONS]) sum += 1;
    if (m->timer[T_RAGE]) sum += 4;
    if (behind) sum += 4;
    if (sum < 1) sum = 1;
    if (sum < 12) {
        c->shown = 0; /* Modern writes "miss" over it */
        c->shown_for = 3;
        rules_numbers(w, TEXT_MISSED, sum, 0);
        provoke(w, c);
        return;
    }
    int damage = item >= 0 ? dice_byte(w, info(w, item)[6 + which]) : dice(w, 2, 2);
    if (damage > 0) {
        if (k >= 0) damage += hero_skill(w, k) + (m->timer[T_WEAPONS] ? 1 : 0);
        if (behind) damage *= 2;
        if (m->timer[T_RAGE]) damage += damage >> 1;
        if (gear_worn(w, GEAR_LUCK)) damage += 2;
        if (item >= 0 && kind == r[N_WEAK]) damage += damage >> 2;
        if (item >= 0) damage += m->attribute[STRENGTH] - 10;
        if (creature_flags(w, c) & F_IMMUNE) damage = type == SILVER_SWORD ? dice_byte(w, info(w, item)[7]) : 0;
        damage -= r[N_ARMOUR];
        if (damage < 0) damage = 0;
    }
    rules_numbers(w, TEXT_HIT, sum, damage);
    provoke(w, c);
    if (!damage) { c->shown = 0; c->shown_for = 3; return; }
    if (type == RUSTED && !f->rust) talk_start(w, RUSTED_SPEAKS, -1); /* CODE.2 0048:b3ce */
    if (type == WARMONGER && f->rust + damage > 1000 && w->story.var[SWORD_POWER] < 9) { /* 0048:b481 */
        w->story.var[SWORD_POWER]++;
        f->rust = 0;
        talk_start(w, WARMONGER_SPEAKS, -1);
    } else if (type == RUSTED || type == WARMONGER) f->rust = (uint16_t)(f->rust + damage);
    if (type == RUSTED && f->rust - damage >= 250) {
        w->item[item].type = WARMONGER;
        w->story.var[SWORD_POWER] = 1;
        talk_start(w, WARMONGER_SPEAKS, -1);
    } else if (item >= 0 && k >= 0) wear_out(w, slot, damage);
    creature_hurt(w, target, damage, type == SERPENT_STAFF, HIT_WEAPON, 1);
    hero_practise(w, k, damage < 50 ? 1 : 2);
}

static int throw_range(const World *w, int item)
{
    int weight = item_weight(w, item);
    return (100 - (weight > 100 ? 100 : weight)) / 5 + 5;
}

int hero_throw_path(const World *w, int hand, int dir, int16_t at[][2], int max, int *hit)
{
    int item = w->pack[hand_slot(hand)], n = 0, x = w->hx + 8, y = w->hy + 24, by = dir == 1 || dir == 5 ? 4 : 8;
    const int8_t *d = w->game->walls.dir[dir & 7];
    *hit = -1;
    if (item < 0 || !level_walkable(world_level((World *)w), (x + d[0] * 14) >> 5, (y + d[1] * 14) >> 5)) return 0;
    x += d[0] * 6;
    y += d[1] * 6;
    for (int left = throw_range(w, item); left > 0 && n < max; left--) {
        x += d[0] * by;
        y += d[1] * by;
        if (!level_walkable(world_level((World *)w), x >> 5, y >> 5) || world_blocked(w, x >> 5, y >> 5) || rocks_hit_by(w, x, y) >= 0 || gateway_hit_by(w, x, y)) break;
        at[n][0] = (int16_t)x;
        at[n++][1] = (int16_t)y;
        if ((*hit = monsters_hit_by((World *)w, x, y, 1, left > 125)) >= 0) break;
    }
    return n;
}

/* CODE.2 1f74:382a for how hard, and 0048:d757 for how far. */
static int throw_item(World *w, int slot)
{
    int item = w->pack[slot], weight = item_weight(w, item), kind = kind_of(w, item), type = w->item[item].type;
    int range = throw_range(w, item);
    int spear = type == 103 || type == 104 || type == 117 || type == 109;
    int power = spear ? dice_byte(w, info(w, item)[7]) : kind == K_ARROW ? 1 : weight / 10 + 1;
    const int8_t *d = w->game->walls.dir[w->facing & 7];
    int x = w->hx + 8, y = w->hy + 24;
    if (!level_walkable(world_level(w), (x + d[0] * 14) >> 5, (y + d[1] * 14) >> 5)) { rules_text(w, TEXT_TOO_CLOSE, NULL); return 0; }
    if (!rules_throw(w, item, x, y, w->facing, range, power, 1, 0)) return 0;
    w->pack[slot] = -1;
    hero_practise(w, MISSILES, 1);
    return 1;
}

/* CODE.2 1f74:093a */
static int shoot_bow(World *w)
{
    int quiver = w->pack[SLOT_BACK];
    if (quiver < 0) { rules_text(w, TEXT_NO_QUIVER, NULL); return 0; }
    int16_t *p = &w->item[quiver].inside;
    while (*p >= 0 && kind_of(w, *p) != K_ARROW) p = &w->item[*p].next;
    if (*p < 0) { rules_text(w, TEXT_NO_ARROWS, NULL); return 0; }
    if (w->small_pack && in_front(w, w->facing, 8) >= 0) { rules_text(w, TEXT_NO_ROOM, NULL); return 0; }
    int arrow = *p, power = dice_byte(w, info(w, arrow)[7]) + (w->magic.attribute[ACCURACY] - 10) / 2, range = w->magic.attribute[STRENGTH] * 5;
    const int8_t *d = w->game->walls.dir[w->facing & 7];
    if (!level_walkable(world_level(w), (w->hx + 8 + d[0] * 14) >> 5, (w->hy + 24 + d[1] * 14) >> 5)) { rules_text(w, TEXT_TOO_CLOSE, NULL); return 0; }
    *p = w->item[arrow].next;
    w->item[arrow].next = -1;
    if (!rules_throw(w, arrow, w->hx + 8, w->hy + 24, w->facing, range, power < 1 ? 1 : power, 1, 1)) return 0;
    hero_practise(w, MISSILES, 1);
    return 1;
}

int hero_attack(World *w, int hand, int button, int target)
{
    Fight *f = &w->fight;
    int slot = hand_slot(hand), item = w->pack[slot], act = attack_action(w, hand, button);
    if (act == 255 || f->cool[hand] || f->dead) return 0;
    if (item < 0) {
        f->cool[hand] = 6;
        f->swing = (uint8_t)hand;
        f->swing_for = 2;
        hero_tire(w, 1);
        strike(w, slot, 0, target);
        return 1;
    }
    if (world_wade(w) >= DEEP) { rules_text(w, button == 2 ? TEXT_NO_THROW : TEXT_ARMS_UNDER, NULL); return 0; } /* fists still work */
    const uint8_t *o = info(w, item);
    int both = o[OB_KIND] & 0x80, wait = 3 * ((button ? o[8] & 15 : o[8] >> 4) + 3);
    if (button == 2) {
        if (!throw_item(w, slot)) return 0;
        wait = 15;
        both = 0;
        f->swing = (uint8_t)hand;
    } else if (act < 100) {
        int type = w->item[item].type;
        if (!magic_power(w, slot)) return 0;
        if (type >= SPECIAL && type <= SPECIAL_END && f->charge[type - SPECIAL]) f->charge[type - SPECIAL]--;
        f->swing = (uint8_t)hand;
    } else if (act / 10 == 12) {
        if (!shoot_bow(w)) return 0;
        f->swing = 2;
    } else {
        f->swing = (uint8_t)(act / 10 == 11 ? 2 : hand);
        strike(w, slot, button, target);
    }
    f->swing_for = 2;
    hero_tire(w, o[OB_WEIGHT] >> 3);
    f->cool[hand] = (uint8_t)wait;
    if (both) f->cool[!hand] = (uint8_t)wait;
    return 1;
}

/* CODE.2 0048:4b45 and what follows a push: bodies slide along in front of the hero. */
void monsters_push(World *w, int x, int y, int dx, int dy)
{
    for (int i = 0; i < w->fight.count; i++) {
        Creature *c = &w->fight.c[i];
        if (!here(w, c) || c->hp > 0 || !hero_touches(x, y, c)) continue;
        if (!floor_for(w, c, c->x + dx, c->y + dy)) continue;
        move_to(w, c, c->x + dx, c->y + dy);
        if (roll(w, 8) < 3) hero_tire(w, 1);
    }
}

/* ---- Time ---- */

void monsters_beat(World *w)
{
    Fight *f = &w->fight;
    if (w->magic.health < 1) f->dead = 1;
    hero_rest(w, 1);
    if (f->strain) f->strain--;
}

/* CODE.2 0048:bde2 */
void hero_turn(World *w)
{
    Fight *f = &w->fight;
    for (int h = 0; h < 2; h++) if (f->cool[h]) f->cool[h]--;
    if (f->swing_for) f->swing_for--;
    gear_turn(w);
    if (f->poisoned && !roll(w, 40)) hero_hurt(w, 1 + roll(w, 2), 0, HIT_WEAPON);
    magic_turn(w);
}

void monsters_tick(World *w)
{
    Fight *f = &w->fight;
    int level = w->no;
    if (f->shown_for) f->shown_for--;
    for (int i = 0; i < f->count && w->no == level; i++) {
        Creature *c = &f->c[i];
        if (!here(w, c)) continue;
        int row, col;
        creature_square(c, &row, &col);
        if (tall_as_plate(w, c) && world_level(w)->tile[row][col] == 0x26) { drop_all(w, c); creature_vanish(w, c); continue; } /* the floor opened */
        if (c->shown_for) c->shown_for--;
        if (c->hp <= 0) {
            if (!c->shown_for && !(creature_flags(w, c) & F_CORPSE)) creature_vanish(w, c);
            continue;
        }
        c->wait = (int16_t)(c->wait - 2); /* the original's clock runs twice as fast */
        if (c->wait > 0) continue;
        c->wait = (int16_t)(c->wait + creature_info(w, c->id)[N_DELAY]);
        if (c->wait < 0) c->wait = 0;
        if (!monsters_seen(w, c)) c->wait = (int16_t)(c->wait + 9 + roll(w, 9));
        if (c->frozen) {
            c->frozen--;
            c->dir = c->frame = (uint8_t)((c->dir + 1) & 3);
            continue;
        }
        if ((c->flags & C_POISONED) && !roll(w, 40)) { creature_hurt(w, index_of(w, c), 1 + roll(w, 2), 0, HIT_WEAPON, 0); if (c->hp <= 0) continue; }
        turn(w, c);
    }
    for (int i = 0; i < MISSILES_MAX && w->no == level; i++) if (f->m[i].live) missile_flies(w, &f->m[i]);
}
