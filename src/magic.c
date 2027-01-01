#include "rules.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Messages in the player's TEXT file. */
enum { TEXT_NO_POINTS = 0x29, TEXT_HANDS_UNDER = 0x71, TEXT_CLASS = 0x2A, TEXT_DOOR_RESISTS = 0x34, TEXT_LIGHT_SHIELD = 0x38, TEXT_FIRE_SHIELD = 0x37,
       TEXT_FREEZE = 0x39, TEXT_SIGHT = 0x3B, TEXT_ALREADY = 0x21, TEXT_ATTRIBUTE = 0x22, TEXT_EXTENDED = 0x33, TEXT_HEALED = 0x3E,
       TEXT_RESTED = 0x3F, TEXT_NOT_POISONED = 0x40, TEXT_NOT_POISONED2 = 0x41, TEXT_POINTS_FULL = 0x42, TEXT_NOWHERE = 0x43,
       TEXT_GAINED = 0x44, TEXT_NONE_READY = 0x46, TEXT_ONE_READY = 0x47, TEXT_RAGE = 0x5E, TEXT_FASTER = 0x5F, TEXT_SLOWER = 0x60,
       TEXT_NO_SPELLS = 0x61, TEXT_WEAPONS = 0x62, TEXT_WEAPONS_MORE = 0x63, TEXT_WEAPONS_LOST = 0x64, TEXT_MAGIC = 0x65,
       TEXT_MAGIC_MORE = 0x66, TEXT_MAGIC_LOST = 0x67, TEXT_FORGOT = 0x68, TEXT_NO_FLASK = 0x6C, TEXT_NO_WALL_ROOM = 0x6A,
       TEXT_MEND = 0x6D, TEXT_CREATED = 0x6E, TEXT_NO_GATEWAY = 0x6F, TEXT_GAIN = 0x7B, TEXT_LOSE = 0x7C, TEXT_NO_CREATURE = 0x89,
       TEXT_RAGE_MORE = 0x92, TEXT_KANO_WALL = 0x93, TEXT_EBON = 0x90, TEXT_NOT_TO_SUMMON = 0x8E };
enum { NECKLACE = 89, WARMONGER = 100, HALF_STAFF = 216, STAFF = 218, WITCH_SKULL = 247 };

/* INIT: 40 costs, 40 x 3 dice, 40 x 9 letters. */
enum { INIT_COST = 0xA4F, INIT_DICE = 0xA77, INIT_SIGNS = 0xAEF };

enum { FLASK = 7, PAGE = 14, JERA = 129, BEAT = 55 /* ticks in six seconds */ };
enum { BOLT_FIRE = 4, BOLT_ARROW = 0, BOLT_POISON = 3, BOLT_LIGHTNING = 5, BOLT_KANO = 0xB, BOLT_ZAP = 0xE, BOLT_SLAY = 0x1A };

static const uint8_t *info(const World *w, int item) { return object_info(w->game, w->item[item].type); }

/* CODE.2 1f74:36aa */
static int dice(World *w, int count, int sides)
{
    int sum = 0;
    if (sides) for (int i = 0; i < count; i++) sum += 1 + (int)(rules_roll(w) % (uint32_t)sides);
    return sum;
}

static void class_text(World *w, int id, int cls)
{
    char *name = text_load(&w->game->text, (uint32_t)(TEXT_CLASS + cls));
    rules_text(w, (uint32_t)id, name);
    free(name);
}

static void attribute_text(World *w, int id, int a)
{
    char *name = text_load(&w->game->text, (uint32_t)(TEXT_ATTRIBUTE + a));
    rules_text(w, (uint32_t)id, name);
    free(name);
}

/* CODE.2 1f74:5d88. An ordinary hero; create.c makes the player's own. */
void magic_start(World *w)
{
    Magic *m = &w->magic;
    memset(m, 0, sizeof *m);
    memset(m->attribute, 15, sizeof m->attribute);
    m->health = m->health_max = 20 + m->attribute[STRENGTH] + m->attribute[ENDURANCE];
    m->points = m->points_max = 20 + m->attribute[TALENT] + m->attribute[POWER];
    m->skill[SORCERY] = 1;
    for (int i = 0; i < CLASSES; i++) m->practice_goal[i] = 10;
    m->clock = BEAT;
}

static void give(World *w, int slot, int type)
{
    int it = w->pack[slot] < 0 ? rules_new_item(w, type) : -1;
    if (it < 0) return;
    w->pack[slot] = (int16_t)it;
    magic_read(w, it);
}

/* CODE.2 1f74:5d88 */
void magic_give_gear(World *w, int magic, int weapon, int clothes)
{
    static const uint8_t arms[] = { 97, 106, 103, 110 }, pages[CLASSES] = { 223, 229, 236, 244 };
    give(w, 0, 124); /* Apple of Vigor */
    give(w, 1, 1);   /* palimpsest */
    give(w, 2, pages[magic]);
    give(w, SLOT_BODY, 14 + clothes);
    give(w, SLOT_FEET, 36);
    give(w, SLOT_RIGHT, arms[weapon]);
    if (weapon == MISSILES) { /* a quiver with four arrows */
        give(w, SLOT_BACK, 2);
        for (int i = 0; i < 4 && w->pack[SLOT_BACK] >= 0; i++) {
            Item *quiver = &w->item[w->pack[SLOT_BACK]];
            int it = rules_new_item(w, 153);
            if (it < 0) break;
            w->item[it].next = quiver->inside;
            quiver->inside = (int16_t)it;
        }
    }
    w->say[0] = 0;
}

void magic_starting_gear(World *w) { magic_give_gear(w, SORCERY, BLADES, 0); }

int spell_signs(const World *w, int spell, uint8_t signs[SPELL_LEN])
{
    const uint8_t *p = w->game->init + INIT_SIGNS + 9 * spell;
    int n = 0;
    while (n < SPELL_LEN && p[n]) { signs[n] = (uint8_t)(p[n] - 'A'); n++; }
    return n;
}

int spell_cost(const World *w, int spell) { return w->game->init[INIT_COST + spell]; }

/* The game only names spells on their parchments. */
void spell_name(const World *w, int spell, char *out, int n)
{
    static const char *const other[SPELLS] = { [6] = "Battle Rage", [17] = "Dispel", [18] = "Gateway", [19] = "Mending",
        [24] = "Magic Skill", [25] = "Shape Change", [26] = "Alteration", [33] = "Heal" };
    snprintf(out, (size_t)n, "%s", other[spell] ? other[spell] : "Spell");
    if (other[spell]) return;
    for (int t = 1; t < w->game->object_count; t++) {
        const uint8_t *o = object_info(w->game, t);
        if (!o[PAGE] || o[PAGE] >= sizeof w->game->page || w->game->page[o[PAGE]] != spell) continue;
        char *s = text_load(&w->game->text, (uint32_t)(w->game->object_text + o[OB_NAME]));
        char *end = s ? strrchr(s, ' ') : NULL;
        if (end) *end = 0;
        if (s) snprintf(out, (size_t)n, "%s", s);
        free(s);
        return;
    }
}

int magic_held(const World *w, int cls)
{
    int n = 0;
    for (int i = 0; i < 10; i++) n += w->magic.ready[cls * 10 + i];
    return n;
}

/* CODE.2 0048:5c7d */
int magic_room(const World *w, int cls)
{
    int n = ((w->magic.attribute[TALENT] - 10) >> 1) + (w->magic.skill[cls] >> 1);
    return n < 1 ? 1 : n > 9 ? 9 : n;
}

int magic_memorise(World *w, const uint8_t *signs, int n)
{
    Magic *m = &w->magic;
    if (n < 1) return 0;
    for (int s = 0; s < SPELLS; s++) {
        uint8_t want[SPELL_LEN];
        if (spell_signs(w, s, want) != n || memcmp(want, signs, (size_t)n)) continue;
        int cls = s / 10, held = magic_held(w, cls);
        w->say[0] = 0;
        if (held >= magic_room(w, cls)) { /* too much to remember: one at random goes */
            int k = (int)(rules_roll(w) % (uint32_t)held) + 1;
            for (int i = cls * 10; i < cls * 10 + 10; i++) {
                k -= m->ready[i];
                if (k > 0) continue;
                m->ready[i]--;
                char *a = text_load(&w->game->text, TEXT_FORGOT), *b = text_load(&w->game->text, TEXT_FORGOT + 1);
                snprintf(w->say, sizeof w->say, "%s %s", a ? a : "", b ? b : "");
                free(a);
                free(b);
                break;
            }
        }
        m->ready[s]++;
        m->known[s] = 1;
        m->chosen[cls] = (uint8_t)(s % 10);
        return 1;
    }
    m->points = m->points > n ? m->points - n : 0;
    return 0;
}

/* CODE.2 1f74:5b98 */
void magic_cycle(World *w, int cls)
{
    Magic *m = &w->magic;
    for (int i = 1; i < 10; i++) {
        int k = (m->chosen[cls] + i) % 10;
        if (m->ready[cls * 10 + k]) { m->chosen[cls] = (uint8_t)k; return; }
    }
    class_text(w, m->ready[cls * 10 + m->chosen[cls]] ? TEXT_ONE_READY : TEXT_NONE_READY, cls);
}

/* CODE.2 0048:a3f6: every so much practice is a level, and the next takes twice as much. */
static void practise(World *w, int cls, int points)
{
    Magic *m = &w->magic;
    m->practice[cls] = (uint16_t)(m->practice[cls] + points);
    if (m->practice[cls] < m->practice_goal[cls]) return;
    m->practice[cls] = (uint16_t)(m->practice[cls] - m->practice_goal[cls]);
    if (m->practice_goal[cls] < 0x1400) m->practice_goal[cls] = (uint16_t)(m->practice_goal[cls] * 2);
    if (m->skill[cls] < 10) m->skill[cls]++;
    class_text(w, TEXT_GAINED, cls);
    hero_learn(w, 57);
}

/* CODE.2 1f74:139c */
static int strength_of(World *w, int spell)
{
    const uint8_t *d = w->game->init + INIT_DICE + 3 * spell;
    int n = ((w->magic.attribute[POWER] - 10) >> 1) + w->magic.skill[spell / 10];
    return dice(w, n < 0 ? 0 : n, d[2]) + dice(w, d[0], d[1]);
}

static void run_for(World *w, int timer, int beats)
{
    int n = w->magic.timer[timer] + beats;
    w->magic.timer[timer] = (uint8_t)(n > 255 ? 255 : n < 1 ? 1 : n);
}

static void change(World *w, int a, int by) { w->magic.attribute[a] = (int8_t)(w->magic.attribute[a] + by); }

static void skills(World *w, int by)
{
    for (int i = 0; i < CLASSES; i++) {
        int n = w->magic.skill[i] + by;
        w->magic.skill[i] = (uint8_t)(n < 0 ? 0 : n);
    }
}

static int find_tile(const World *w, int tile, int *row, int *col)
{
    const Level *lv = w->levels[w->no];
    for (int r = 0; r < lv->h; r++)
        for (int c = 0; c < lv->w; c++)
            if (lv->tile[r][c] == tile) { *row = r; *col = c; return 1; }
    return 0;
}

static int teleport(World *w, int tile)
{
    int r, c;
    if (!find_tile(w, tile, &r, &c)) { rules_text(w, TEXT_NOWHERE, NULL); return 0; }
    rules_travel(w, w->no, r, c);
    return 1;
}

static void square_ahead(const World *w, int *row, int *col)
{
    const int8_t *d = w->game->walls.dir[w->facing & 7];
    *row = w->row + d[0];
    *col = w->col + d[1];
}

int world_blocked(const World *w, int row, int col)
{
    for (int i = 0; i < BLOCKS_MAX; i++) {
        const Block *b = &w->magic.block[i];
        if (b->live && b->level == w->no && b->row == row && b->col == col) return 1;
    }
    return 0;
}

/* CODE.2 1f74:0d67 */
static int wall_room(World *w, int *row, int *col)
{
    const Level *lv = world_level(w);
    square_ahead(w, row, col);
    if (*row < 0 || *col < 0 || *row >= lv->h || *col >= lv->w || world_blocked(w, *row, *col)) return 0;
    int t = lv->tile[*row][*col];
    return t >= 0x17 && t <= 0x23;
}

/* CODE.2 1f74:0d67, for the whole square. */
static int gate_room(const World *w, int *row, int *col)
{
    const Level *lv = w->levels[w->no];
    square_ahead(w, row, col);
    return *row > 0 && *col >= 0 && *row < lv->h && *col < lv->w && lv->tile[*row][*col] >= 0x17 && lv->tile[*row][*col] <= 0x23;
}

static void shoot_from(World *w, int x, int y, int foe, int kind, int art, int frame, int dir, int bounce, int power)
{
    for (int i = 0; i < BOLTS_MAX; i++) {
        Bolt *b = &w->magic.bolt[i];
        if (b->live) continue;
        const int8_t *d = w->game->walls.dir[dir & 7];
        *b = (Bolt){ (int16_t)(x + d[0] * 6), (int16_t)(y + d[1] * 6), (int16_t)art, (int16_t)power,
                     1, (uint8_t)kind, (uint8_t)frame, (uint8_t)(dir & 7), (uint8_t)bounce, 0, 0, (uint8_t)foe };
        return;
    }
}

static void shoot(World *w, int kind, int art, int frame, int dir, int bounce, int power)
{
    shoot_from(w, w->hx + 8, w->hy + 24, 0, kind, art, frame, dir, bounce, power);
}

/* The spells creatures know, by the NPC file's numbers. */
void magic_shoot(World *w, int spell, int x, int y, int dir, int power)
{
    int arrow = w->game->art_missile;
    if (spell == 1) for (int i = 0; i < 8; i += 2) shoot_from(w, x, y, 1, BOLT_FIRE, 41, 0, dir + i, 0, power);
    else if (spell == 0) shoot_from(w, x, y, 1, BOLT_ARROW, arrow, dir + 1, dir, 0, power);
    else if (spell == 3) shoot_from(w, x, y, 1, BOLT_POISON, 65, 0, dir, 0, power);
    else if (spell == 5) shoot_from(w, x, y, 1, BOLT_LIGHTNING, arrow + 1, dir + 1, dir, 0, power);
    else shoot_from(w, x, y, 1, BOLT_FIRE, 41, 0, dir, spell == 2, power);
}

/* CODE.2 1f74:110b, 1f74:1120: an empty flask in one hand, perhaps a gem in the other. */
static int flask_hand(const World *w)
{
    for (int s = SLOT_RIGHT; s <= SLOT_LEFT; s++) if (w->pack[s] >= 0 && w->item[w->pack[s]].type == FLASK) return s;
    return -1;
}

static void liquify(World *w)
{
    int flask = flask_hand(w), other = flask == SLOT_RIGHT ? SLOT_LEFT : SLOT_RIGHT;
    if (flask < 0) { rules_text(w, TEXT_NO_FLASK, NULL); return; }
    int with = w->pack[other] >= 0 ? w->item[w->pack[other]].type : 0;
    const uint8_t *p = w->game->brew;
    while (p[0] && p[0] != with) p += 2;
    int potion = rules_new_item(w, p[1]);
    if (potion < 0) return;
    rules_free_item(w, w->pack[flask]);
    w->pack[flask] = (int16_t)potion;
    if (p[0]) { rules_free_item(w, w->pack[other]); w->pack[other] = -1; }
    char name[80];
    item_name(w, potion, name, sizeof name);
    rules_text(w, TEXT_CREATED, name);
}

/* CODE.2 1f74:0fea: a half of the Staff of Summoning in each hand. */
static int halves(const World *w)
{
    int r = w->pack[SLOT_RIGHT], l = w->pack[SLOT_LEFT];
    if (r < 0 || l < 0) return 0;
    r = w->item[r].type;
    l = w->item[l].type;
    return (r == HALF_STAFF && l == HALF_STAFF + 1) || (l == HALF_STAFF && r == HALF_STAFF + 1);
}

/* CODE.2 1f74:1034: Shadow Weaver notices at once. */
static void mend(World *w)
{
    if (!halves(w)) { rules_text(w, TEXT_MEND, NULL); return; }
    int staff = rules_new_item(w, STAFF);
    if (staff < 0) return;
    practise(w, SORCERY, 20);
    rules_free_item(w, w->pack[SLOT_RIGHT]);
    rules_free_item(w, w->pack[SLOT_LEFT]);
    w->pack[SLOT_RIGHT] = (int16_t)staff;
    w->pack[SLOT_LEFT] = -1;
    w->effect = EFFECT_MEND;
    w->story.var[STAFF_STORY] = 1;
    talk_start(w, TALK_WEAVER, -1);
}

/* CODE.2 1f74:1226: what would make the spell pointless. Nothing is spent then. */
static int possible(World *w, int spell)
{
    int r, c, no = 0;
    switch (spell) {
    case 12: if (!wall_room(w, &r, &c)) no = TEXT_NO_WALL_ROOM; break;
    case SPELL_TELEPORT: if (!find_tile(w, 0x22, &r, &c)) no = TEXT_NOWHERE; break;
    case 17: { int any = 0; for (int i = 0; i < BLOCKS_MAX; i++) any |= w->magic.block[i].live && w->magic.block[i].level == w->no; if (!any) no = TEXT_NO_SPELLS; break; }
    case 18: if (!gate_room(w, &r, &c)) no = TEXT_NO_GATEWAY; break;
    case 19: if (!halves(w)) no = TEXT_MEND; break;
    case 25: no = TEXT_NO_CREATURE; break;    /* needs more of the game */
    case 30: if (flask_hand(w) < 0) no = TEXT_NO_FLASK; break;
    case 31: if (!w->fight.poisoned) no = TEXT_NOT_POISONED; break;
    case 32: if (!w->fight.tired) no = TEXT_RESTED; break;
    case 33: if (w->magic.health >= w->magic.health_max) no = TEXT_HEALED; break;
    }
    if (no) rules_text(w, (uint32_t)no, NULL);
    return !no;
}

static void rested(World *w, int by)
{
    int n = hero_rest(w, by);
    if (n) rules_numbers(w, n == 1 ? 0x97 : 0x3D, n, 0);
}

/* CODE.2 1f74:25a0. Ahead of a spot behind the middle of the square, by CODE.2 DS:0AE6. */
void magic_trap(World *w, int spell, int row, int col, int dir)
{
    static const uint8_t ahead[8] = { 12, 12, 12, 14, 12, 8, 12, 12 };
    const int8_t *d = w->game->walls.dir[dir & 7];
    int x = row * 32 + 16 + d[0] * (ahead[dir & 7] - 24), y = col * 32 + 16 + d[1] * (ahead[dir & 7] - 22);
    if (level_walkable(world_level(w), x >> 5, y >> 5)) magic_shoot(w, spell, x - d[0] * 6, y - d[1] * 6, dir & 7, dice(w, 6, 10));
}

/* CODE.2 1f74:141a. power < 0: work it out from the hero's skill. */
static void effect(World *w, int spell, int power, int by_hero)
{
    Magic *m = &w->magic;
    int dir = w->facing & 7, arrow = w->game->art_missile, r, c;
    if (power < 0) power = strength_of(w, spell);
    if (by_hero) practise(w, spell / 10, 1);
    switch (spell) {
    case 0: shoot(w, BOLT_ARROW, arrow, dir + 1, dir, 0, power); break;
    case 1: for (int i = 0; i < 8; i += 2) shoot(w, BOLT_FIRE, 41, 0, dir + i, 0, power); break;
    case 2: shoot(w, BOLT_FIRE, 41, 0, dir, 1, power); break;
    case 3: shoot(w, BOLT_POISON, 65, 0, dir, 0, power); break;
    case 4: shoot(w, BOLT_FIRE, 41, 0, dir, 0, power); break;
    case 5: shoot(w, BOLT_LIGHTNING, arrow + 1, dir + 1, dir, 0, power); break;
    case 6:
        if (!m->timer[T_RAGE]) { change(w, STRENGTH, 2); change(w, ENDURANCE, 2); change(w, AGILITY, -2); rules_text(w, TEXT_RAGE, NULL); }
        else rules_text(w, TEXT_RAGE_MORE, NULL);
        run_for(w, T_RAGE, power);
        break;
    case 10: rules_text(w, TEXT_SIGHT, NULL); run_for(w, T_SIGHT, power); break;
    case SPELL_KANO: shoot(w, BOLT_KANO, 73, 0, dir, 0, power); break;
    case 12:
        practise(w, SORCERY, 5);
        if (!wall_room(w, &r, &c)) { rules_text(w, TEXT_NO_WALL_ROOM, NULL); break; }
        for (int i = 0; i < BLOCKS_MAX; i++) {
            if (m->block[i].live) continue;
            int look = m->skill[SORCERY] / 3;
            m->block[i] = (Block){ 1, (uint8_t)w->no, (uint8_t)r, (uint8_t)c, (uint8_t)(look > 2 ? 2 : look), (int16_t)power };
            rules_weigh(w, w->no, r, c, 100);
            break;
        }
        break;
    case 13: rules_text(w, TEXT_FASTER, NULL); run_for(w, T_SWIFT, power); break;
    case 14: shoot(w, BOLT_ZAP, 61, 0, dir, 0, power); break;
    case SPELL_TELEPORT: teleport(w, 0x22); break;
    case 16: practise(w, SORCERY, 3); run_for(w, T_INVISIBLE, power); break;
    case 17: for (int i = 0; i < BLOCKS_MAX; i++) if (m->block[i].level == w->no) m->block[i].left = 0; break;
    case 18: /* CODE.2 1f74:0e8a: one at a time */
        practise(w, SORCERY, 5);
        if (!gate_room(w, &r, &c)) break;
        w->story.gate[1] = 0;
        if (gateway_blocked(w, r, c)) { rules_text(w, TEXT_NO_GATEWAY, NULL); break; }
        w->story.gate[0] = (uint8_t)w->no;
        w->story.gate[1] = (uint8_t)r;
        w->story.gate[2] = (uint8_t)c;
        break;
    case 19: mend(w); break;
    case 20: practise(w, ENCHANTRY, 1); rules_text(w, TEXT_FREEZE, NULL); monsters_freeze(w, power * 10 + 100); break;
    case 21: practise(w, ENCHANTRY, 1); rules_text(w, TEXT_LIGHT_SHIELD, NULL); run_for(w, T_LIGHT_SHIELD, power); break;
    case 22: practise(w, ENCHANTRY, 1); rules_text(w, TEXT_FIRE_SHIELD, NULL); run_for(w, T_FIRE_SHIELD, power); break;
    case 23: rules_text(w, m->timer[T_WEAPONS] ? TEXT_WEAPONS_MORE : TEXT_WEAPONS, NULL); run_for(w, T_WEAPONS, power); break;
    case 24:
        if (!m->timer[T_MAGIC]) { skills(w, 1); rules_text(w, TEXT_MAGIC, NULL); } else rules_text(w, TEXT_MAGIC_MORE, NULL);
        run_for(w, T_MAGIC, power);
        break;
    case 26: shoot(w, BOLT_SLAY, 66, 0, dir, 0, power); break;
    case 30: practise(w, HEALING, 1); liquify(w); break;
    case 31: practise(w, HEALING, 1); w->fight.poisoned = 0; break;
    case 32: practise(w, HEALING, 1); rested(w, power); break;
    case 33: m->health = m->health_max; break;
    }
}

/* CODE.2 0048:93c9 */
void magic_cast(World *w, int cls)
{
    Magic *m = &w->magic;
    int spell = cls * 10 + m->chosen[cls];
    if (m->casting) return;
    if (world_wade(w) >= DEEP) { rules_text(w, TEXT_HANDS_UNDER, NULL); return; }
    if (!m->ready[spell]) { class_text(w, TEXT_NONE_READY, cls); return; }
    if (!possible(w, spell)) return;
    if (m->points < spell_cost(w, spell)) { rules_text(w, TEXT_NO_POINTS, NULL); return; }
    uint8_t signs[SPELL_LEN];
    m->points -= spell_cost(w, spell);
    m->ready[spell]--;
    m->casting = (uint8_t)spell_signs(w, spell, signs);
    m->spell = (uint8_t)spell;
    m->sign = 0;
    m->blank = 1;
    m->wait = 0;
}

/* CODE.2 0048:bc80: an empty gem between signs, unless the fingers can go straight on. */
void magic_turn(World *w)
{
    Magic *m = &w->magic;
    uint8_t s[SPELL_LEN];
    if (!m->casting) return;
    if (m->wait) { m->wait--; return; }
    int n = spell_signs(w, m->spell, s);
    if (m->sign >= n) {
        int cls = m->spell / 10;
        m->casting = 0;
        effect(w, m->spell, -1, 1);
        if (!m->ready[cls * 10 + m->chosen[cls]])
            for (int i = 1; i < 10; i++) {
                int k = (m->chosen[cls] + i) % 10;
                if (m->ready[cls * 10 + k]) { m->chosen[cls] = (uint8_t)k; break; }
            }
        return;
    }
    m->wait = 1;
    if (m->blank) { m->blank = 0; return; }
    m->sign++;
    if (m->sign < n) m->blank = (w->game->joins[s[m->sign]] >> s[m->sign - 1] & 1) != 0;
}

/* CODE.2 0048:d014 */
static void strike(World *w, Bolt *b, int i)
{
    int hero = !b->foe, wizard = b->power < 50 ? 1 : 2;
    switch (b->kind) {
    case BOLT_POISON: creature_hurt(w, i, b->power, 1, HIT_OTHER, hero); break;
    case BOLT_FIRE: creature_hurt(w, i, b->power, 0, HIT_FIRE, hero); break;
    case BOLT_LIGHTNING: creature_hurt(w, i, b->power, 0, HIT_LIGHTNING, hero); break;
    case BOLT_ARROW: creature_hurt(w, i, b->power, 0, HIT_MISSILE, hero); break;
    case BOLT_ZAP: monsters_zap(w, i); wizard = 0; if (hero) practise(w, SORCERY, 3); break;
    case BOLT_SLAY: creature_hurt(w, i, 3000, 0, HIT_OTHER, hero); wizard = 0; if (hero) practise(w, ENCHANTRY, 20); break;
    default: return;
    }
    if (hero && wizard) practise(w, WIZARDRY, wizard);
}

static void burst(World *w, Bolt *b, int row, int col)
{
    const Level *lv = world_level(w);
    if (b->kind == BOLT_KANO) {
        const Square *s = row >= 0 && col >= 0 && row < lv->h && col < lv->w ? &lv->sq[row][col] : NULL;
        if (!s || !(s->flags & SQ_GATE)) rules_text(w, TEXT_KANO_WALL, NULL);
        else if (!(lv->gates[s->value].state & 0x20)) rules_text(w, TEXT_DOOR_RESISTS, NULL);
        else { rules_open_gate(w, row, col); practise(w, SORCERY, 5); }
    }
    if (b->kind == BOLT_ARROW) { b->art = 57; b->x -= 4; b->y -= 4; }
    if (b->kind == BOLT_LIGHTNING) { b->art = 58; b->x -= 4; b->y -= 4; }
    b->burst = 1;
}

/* CODE.2 0048:d3c1 */
static void fly(World *w, Bolt *b)
{
    if (b->burst) { if (++b->burst > 4) b->live = 0; return; }
    if (++b->steps > 127) { b->burst = 1; return; }
    int by = b->dir == 1 || b->dir == 5 ? 4 : 8; /* straight up or down the screen */
    const int8_t *d = w->game->walls.dir[b->dir];
    int x = b->x + d[0] * by, y = b->y + d[1] * by, row = x >> 5, col = y >> 5;
    int hit = b->kind == BOLT_KANO ? -1 : monsters_hit_by(w, x, y, !b->foe, b->steps < 3);
    if (hit >= 0) { strike(w, b, hit); b->x = (int16_t)x; b->y = (int16_t)y; burst(w, b, -1, -1); return; }
    if (gateway_hit_by(w, x, y)) { burst(w, b, -1, -1); return; }
    int rock = rocks_hit_by(w, x, y);
    if (rock >= 0) { /* CODE.2 0048:d082: Kano starts a boulder, anything else is lost on it */
        if (b->kind == BOLT_KANO) {
            if (w->rock[rock].kind == BOULDER) { rock_roll(w, rock, b->dir, 0); if (!b->foe) practise(w, SORCERY, 5); }
            b->burst = 1;
        } else burst(w, b, -1, -1);
        return;
    }
    if (b->foe && hero_hit_by(w, x, y)) {
        int power = b->power, kind = b->kind;
        burst(w, b, -1, -1);
        hero_hurt(w, power, kind == BOLT_POISON, kind == BOLT_FIRE ? HIT_FIRE : kind == BOLT_LIGHTNING ? HIT_LIGHTNING : HIT_OTHER);
        return;
    }
    if (level_walkable(world_level(w), row, col) && !world_blocked(w, row, col)) { b->x = (int16_t)x; b->y = (int16_t)y; return; }
    if (!b->bounce) { burst(w, b, row, col); return; }
    int r0 = b->x >> 5, c0 = b->y >> 5, turn_row = !level_walkable(world_level(w), row, c0), turn_col = !level_walkable(world_level(w), r0, col);
    int dr = turn_row || !turn_col ? -d[0] : d[0], dc = turn_col || !turn_row ? -d[1] : d[1];
    for (int i = 0; i < 8; i++) if (w->game->walls.dir[i][0] == dr && w->game->walls.dir[i][1] == dc) b->dir = (uint8_t)i;
}

/* CODE.2 0048:0c5c: every six seconds. */
static void beat(World *w)
{
    Magic *m = &w->magic;
    monsters_beat(w);
    world_floor_beat(w);
    gear_beat(w);
    /* The original gives a point back every fourth beat; Modern does every beat. */
    if (!w->small_pack || m->rest == 0) { if (m->points < m->points_max) m->points++; m->rest = 3; }
    else m->rest--;
    for (int i = 0; i < TIMERS; i++) {
        if (!m->timer[i] || --m->timer[i]) continue;
        if (i < ATTRIBUTES) { change(w, i, -2); attribute_text(w, TEXT_LOSE, i); }
        else if (i == T_RAGE) { change(w, STRENGTH, -2); change(w, ENDURANCE, -2); change(w, AGILITY, 2); }
        else if (i == T_SWIFT) rules_text(w, TEXT_SLOWER, NULL);
        else if (i == T_WEAPONS) rules_text(w, TEXT_WEAPONS_LOST, NULL);
        else if (i == T_MAGIC) { skills(w, -1); rules_text(w, TEXT_MAGIC_LOST, NULL); }
    }
    for (int i = 0; i < BLOCKS_MAX; i++) if (m->block[i].live && m->block[i].left > 0) m->block[i].left--;
}

void magic_tick(World *w)
{
    Magic *m = &w->magic;
    if (--m->clock <= 0) { m->clock = BEAT; beat(w); }
    for (int k = 0; k < 2; k++) /* CODE.2 0048:d67c: every one of the original's clock ticks */
        for (int i = 0; i < BOLTS_MAX; i++) if (m->bolt[i].live) fly(w, &m->bolt[i]);
    for (int i = 0; i < BLOCKS_MAX; i++) {
        Block *b = &m->block[i];
        if (!b->live || b->left > 0) continue;
        b->live = 0;
        rules_weigh(w, b->level, b->row, b->col, -100);
    }
}

int item_page(const World *w, int item) { int p = info(w, item)[PAGE]; return p < (int)sizeof w->game->page ? p : 0; }

void magic_read(World *w, int item)
{
    int page = item_page(w, item), spell = page ? w->game->page[page] : 255;
    uint8_t s[SPELL_LEN];
    if (spell >= SPELLS) return;
    int n = spell_signs(w, spell, s);
    for (int i = 0; i < n; i++) if (s[i] < HANDS) w->magic.hands[s[i]] = 1;
    if (spell >= 36 || w->magic.known[spell]) return; /* 36-39 are torn halves */
    w->magic.known[spell] = 1;
    char name[40];
    spell_name(w, spell, name, sizeof name);
    snprintf(w->say, sizeof w->say, "You learn the hand signs of %s. F10 to memorise it.", name);
}

int item_usable(const World *w, int item)
{
    const uint8_t *o = info(w, item);
    if (o[OB_KIND] & 0x40) return 0; /* weapons work from the attack buttons */
    return o[4] == 9 || o[4] == 10 || (o[4] > 10 && o[4] < 100 && w->item[item].charges > 0);
}

static int strike_power(World *w, int item) { int b = info(w, item)[7]; return dice(w, (b >> 4) + 1, (b & 15) + 1); }

static int held(const World *w, int type)
{
    for (int i = SLOT_RIGHT; i <= SLOT_LEFT; i++) if (w->pack[i] >= 0 && w->item[w->pack[i]].type == type) return 1;
    return 0;
}

/* CODE.2 1f74:225f: the Staff summons whoever the thing in the other hand belongs to. */
static void summon(World *w)
{
    static const struct { uint8_t type, story, ending; } by[3] = { { WITCH_SKULL, 4, ENDING_WITCH }, { WARMONGER, 5, ENDING_BOREL }, { NECKLACE, 3, ENDING_MAGIC } };
    for (int i = 0; i < 3; i++)
        if (held(w, by[i].type)) {
            w->story.var[STAFF_STORY] = by[i].story;
            w->ending = by[i].ending;
            talk_start(w, TALK_WEAVER, -1);
            return;
        }
    rules_text(w, TEXT_NOT_TO_SUMMON, NULL);
}

/* CODE.2 0048:003e and 11d5: Borel took WarMonger and the Staff; Shadow Weaver left what she wore, and two ways out. */
void magic_after_borel(World *w)
{
    enum { ROBES_ROW = 21, ROBES_COL = 31, WAYS_OUT = 39 };
    static const uint8_t left[3] = { 188, 189, 41 };
    for (int i = 0; i < PACK_MAX; i++) { /* the original empties both hands, where they are */
        int it = w->pack[i], type = it < 0 ? -1 : w->item[it].type;
        if (type != STAFF && !(type == WARMONGER && (i == SLOT_RIGHT || i == SLOT_LEFT))) continue;
        rules_free_item(w, it);
        w->pack[i] = -1;
    }
    rules_script(w, WAYS_OUT);
    Level *lv = world_level(w);
    int there = ROBES_ROW < lv->h && ROBES_COL < lv->w && level_walkable(lv, ROBES_ROW, ROBES_COL);
    for (int i = 0; i < 3; i++) {
        int it = rules_new_item(w, left[i]);
        if (it >= 0) rules_put_item(w, w->no, there ? ROBES_ROW : w->row, there ? ROBES_COL : w->col, it);
    }
    for (int i = 0; i < w->fight.count; i++) {
        Creature *c = &w->fight.c[i];
        if (c->live && c->level == w->no && c->id == TALK_WEAVER) creature_vanish(w, c);
    }
    hero_learn(w, 600000);
    w->say[0] = 0; /* the original says nothing of it */
    w->story.var[AFTER_BOREL] = 1;
    w->dirty = 1;
    talk_start(w, TALK_PALIMPSEST, -1);
}

/* CODE.2 1f74:1a20 and 1f74:1d06, by the effect number in the object's record. */
int magic_power(World *w, int slot)
{
    Magic *m = &w->magic;
    int item = w->pack[slot], fx = info(w, item)[OB_ICON + 2], timer = -1;
    if (m->casting) return 0;
    switch (fx) {
    case 34: /* the palimpsest. 2: open the map */
        if (w->no == 19) { rules_text(w, TEXT_EBON, NULL); return 0; }
        if (w->no >= 33 && w->no <= 35) { talk_start(w, TALK_PALIMPSEST, -1); return 0; }
        return 2;
    case 94: summon(w); return 0;
    case 81: talk_start(w, TALK_RUKN, -1); return 0;
    case 82: talk_start(w, TALK_WARMONGER, -1); return 0;
    case 83: case 84: case 85: case 86: case 87: case 88: case 89: case 90: talk_start(w, TALK_SKULLS + fx - 83, -1); return 0;
    case 1: case 2: case 3:
        if (m->points >= m->points_max) { rules_text(w, TEXT_POINTS_FULL, NULL); return 0; }
        m->points += fx == 1 ? dice(w, 2, 6) : fx == 2 ? dice(w, 4, 6) : m->points_max;
        if (m->points > m->points_max) m->points = m->points_max;
        break;
    case 5: case 6: case 7: case 8: case 32: {
        int cls = fx == 32 ? (int)(rules_roll(w) & 3) : fx - 5;
        if (m->skill[cls] < 10) m->skill[cls]++;
        class_text(w, TEXT_GAINED, cls);
        break;
    }
    case 17: if (!teleport(w, 0x21)) return 0; break;
    case 38: if (!teleport(w, 0x22)) return 0; break;
    case 26: if (!teleport(w, 0x23)) return 0; break;
    case 19: effect(w, 3, 20, 0); break;
    case 25: effect(w, 4, 20, 0); break;
    case 27: { /* any ordinary object */
        int it = rules_new_item(w, 0);
        if (it < 0) return 0;
        w->pack[slot] = (int16_t)it; /* the rune itself goes in magic_use */
        char name[80];
        item_name(w, it, name, sizeof name);
        rules_text(w, TEXT_CREATED, name);
        return 1;
    }
    case 28: rules_text(w, TEXT_FIRE_SHIELD, NULL); run_for(w, T_FIRE_SHIELD, 10); break;
    case 39: rules_text(w, TEXT_LIGHT_SHIELD, NULL); run_for(w, T_LIGHT_SHIELD, 10); break;
    case 18: monsters_slay(w); break;
    case 20: { /* the Odin rune: for better or worse */
        int a = (int)(rules_roll(w) % ATTRIBUTES), up = (int)(rules_roll(w) & 1);
        change(w, a, up ? 1 : -1);
        attribute_text(w, up ? TEXT_GAIN : TEXT_LOSE, a);
        break;
    }
    case 92: effect(w, 5, strike_power(w, item), 0); break;
    case 93: effect(w, 6, -1, 0); break;
    case 21: case 36:
        if (!w->fight.poisoned) { rules_text(w, fx == 21 ? TEXT_NOT_POISONED2 : TEXT_NOT_POISONED, NULL); return 0; }
        w->fight.poisoned = 0;
        break;
    case 72: case 73: case 74: { /* the books of weapons */
        Fight *f = &w->fight;
        if (f->skill[fx - 72] < 10) f->skill[fx - 72]++;
        char *name = text_load(&w->game->text, (uint32_t)(0x2E + fx - 72));
        rules_text(w, TEXT_GAINED, name);
        free(name);
        break;
    }
    case 77: w->fight.saved = 1; rules_text(w, 0x3C, NULL); break;
    case 30: effect(w, SPELL_KANO, 0, 0); break;
    case 33: rules_text(w, TEXT_FREEZE, NULL); monsters_freeze(w, 200); break;
    case 41: effect(w, 14, 20, 0); break;
    case 42: timer = STRENGTH; break;
    case 43: timer = AGILITY; break;
    case 44: timer = ENDURANCE; break;
    case 45: timer = ACCURACY; break;
    case 46: timer = TALENT; break;
    case 29: case 40: case 69: case 70:
        if (m->health >= m->health_max) { rules_text(w, TEXT_HEALED, NULL); return 0; }
        m->health += fx == 69 ? m->health_max : fx == 40 ? dice(w, 5, 10) : fx == 70 ? dice(w, 4, 20) : dice(w, 6, 6);
        if (m->health > m->health_max) m->health = m->health_max;
        break;
    case 68:
        if (!w->fight.tired) { rules_text(w, TEXT_RESTED, NULL); return 0; }
        rested(w, dice(w, 1, 3));
        break;
    default: rules_say(w, "That can't be used in this version yet."); return 0;
    }
    if (timer >= 0) {
        if (m->timer[timer]) rules_text(w, TEXT_EXTENDED, NULL);
        else { change(w, timer, 2); attribute_text(w, TEXT_GAIN, timer); }
        run_for(w, timer, 10);
    }
    return 1;
}

int magic_use(World *w, int slot)
{
    if (slot < 0 || slot >= PACK_MAX || w->pack[slot] < 0 || !item_usable(w, w->pack[slot])) return 0;
    int item = w->pack[slot], done = magic_power(w, slot);
    if (done != 1) return done;
    if (info(w, item)[4] > 10 && --w->item[item].charges > 0) return 1; /* a wand with something left */
    int type = w->item[item].type, left = -1;
    if (info(w, item)[4] == 9 && (type == JERA || w->item[item].charges > 0)) /* CODE.2 1f74:3efd: a potion leaves its flask, an apple its core */
        left = (info(w, item)[OB_KIND] & 0x3F) == 8 ? FLASK : type + 1;
    rules_free_item(w, item);
    if (w->pack[slot] == item) w->pack[slot] = (int16_t)(left < 0 ? -1 : rules_new_item(w, left));
    return 1;
}
