#include "rules.h"
#include <string.h>

enum { TEXT_VANISHES = 0x32, TEXT_HEALTH = 0x4A, TEXT_POINTS = 0x4B, OB_EFFECT = 12, SPECIAL = 114, SPECIAL_END = 123 };

static int effect_in(const World *w, int slot) { return w->pack[slot] < 0 ? 0 : object_info(w->game, w->item[w->pack[slot]].type)[OB_EFFECT]; }

/* CODE.2 1f74:43c3: the hands count as well. */
int gear_worn(const World *w, int effect)
{
    int n = 0;
    for (int s = SLOT_HEAD; s <= SLOT_LEFT; s++) n += effect_in(w, s) == effect;
    return n;
}

int hero_unseen(const World *w) { return w->magic.timer[T_INVISIBLE] || gear_worn(w, GEAR_UNSEEN); }

static int skill_bonus(const World *w, int k) { return k == MISSILES ? 3 * gear_worn(w, GEAR_ARCHER) : k == AXES ? 2 * gear_worn(w, GEAR_AXES) : 0; }

int hero_skill(const World *w, int k) { return w->fight.skill[k] + skill_bonus(w, k); }

/* Amulets: three strengths for each attribute. */
static void bonuses(const World *w, int8_t to[ATTRIBUTES])
{
    memset(to, 0, ATTRIBUTES);
    for (int s = SLOT_HEAD; s <= SLOT_LEFT; s++) {
        int n = effect_in(w, s) - GEAR_AMULET;
        if (n >= 0 && n <= GEAR_AMULET_END - GEAR_AMULET) to[n / 3] = (int8_t)(to[n / 3] + n % 3 + 1);
    }
}

/* CODE.2 1f74:1d06 and 1f74:230e. What was counted in is kept in Story, so this may be called at any time. */
void gear_changed(World *w)
{
    int8_t now[ATTRIBUTES];
    bonuses(w, now);
    for (int i = 0; i < ATTRIBUTES; i++) {
        w->magic.attribute[i] = (int8_t)(w->magic.attribute[i] + now[i] - w->story.gear[i]);
        w->story.gear[i] = now[i];
    }
    int up = gear_worn(w, GEAR_LEVITATE) > 0;
    if (up == w->story.aloft) return;
    w->story.aloft = (uint8_t)up;
    if (up) rules_weigh(w, w->no, w->row, w->col, -HERO_WEIGHT);
    else rules_land(w);
}

void gear_loaded(World *w)
{
    bonuses(w, w->story.gear);
    w->story.aloft = gear_worn(w, GEAR_LEVITATE) > 0;
    for (int k = 0; k < WEAPONS; k++) {
        int n = w->fight.skill[k] - skill_bonus(w, k);
        w->fight.skill[k] = (uint8_t)(n < 0 ? 0 : n);
    }
}

static int wears_off(int fx)
{
    return fx == 139 || fx == GEAR_LEVITATE || fx == GEAR_PROTECT || fx == GEAR_HEAL || (fx >= GEAR_AMULET && fx <= GEAR_AMULET_END) ||
           fx == GEAR_UNSEEN || fx == GEAR_POINTS;
}

/* CODE.2 1f74:4086. Nothing left to begin with lasts for ever. */
void gear_beat(World *w)
{
    for (int s = SLOT_HEAD; s <= SLOT_LEFT; s++) {
        if (!wears_off(effect_in(w, s))) continue;
        Item *it = &w->item[w->pack[s]];
        int left;
        if (it->type >= SPECIAL && it->type <= SPECIAL_END) {
            uint8_t *c = &w->fight.charge[it->type - SPECIAL];
            if (!*c) continue;
            left = --*c;
        } else {
            if (!it->charges) continue;
            left = --it->charges;
        }
        if (left) continue;
        char name[80];
        item_name(w, w->pack[s], name, sizeof name);
        rules_text(w, TEXT_VANISHES, name);
        rules_free_item(w, w->pack[s]);
        w->pack[s] = -1;
    }
    gear_changed(w);
}

static int two_dice(World *w) { return 2 + (int)(rules_roll(w) & 1) + (int)(rules_roll(w) & 1); }

/* CODE.2 0048:bde2. Only Classic says so each time. */
void gear_turn(World *w)
{
    Magic *m = &w->magic;
    if (gear_worn(w, GEAR_HEAL) && rules_roll(w) % 30 == 0 && m->health > 0) {
        int by = two_dice(w);
        if (by > m->health_max - m->health) by = m->health_max - m->health;
        if (by > 0) m->health += by;
        if (by > 1 && w->small_pack) rules_numbers(w, TEXT_HEALTH, by, 0);
    }
    if (gear_worn(w, GEAR_POINTS) && rules_roll(w) % 30 == 0) {
        int by = two_dice(w);
        if (by > m->points_max - m->points) by = m->points_max - m->points;
        if (by > 0) m->points += by;
        if (by > 2 && w->small_pack) rules_numbers(w, TEXT_POINTS, by, 0);
    }
}
