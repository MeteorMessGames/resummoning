/* Creatures, people and fighting. Part of the rules: no windows or drawing. */
#ifndef MONSTERS_H
#define MONSTERS_H
#include <stdint.h>

enum { CREATURES_MAX = 1500, MISSILES_MAX = 24, WEAPONS = 4 };
enum { BLADES, AXES, SPEARS, MISSILES };
enum { HIT_WEAPON, HIT_FIRE, HIT_LIGHTNING, HIT_MISSILE, HIT_OTHER };
enum { C_HOSTILE = 1, C_POISONED = 2, C_PAUSE = 4, C_FIERCE = 8 /* turned hostile: attack pictures in use */ };

/* x and y are the original's: 32 to a square, x down the rows, y along the columns, and the picture's
 * corner is at screen (y - x + 16, (x + y) / 2). A hero in the middle of a square is at (row * 32 + 8, col * 32 - 8). */
typedef struct {
    int16_t x, y, hp, hp_max, wait, items; /* wait: clock ticks to the next turn; items: carried, or -1 */
    uint8_t live, level, id, flags, frame, dir, timer, frozen, step, shown, shown_for, spare;
} Creature;

/* A thrown thing or an arrow. x and y as in Bolt. */
typedef struct { int16_t x, y, item, power, art; uint8_t live, level, dir, frame, left, by_hero, arrow, spare; } Missile;

typedef struct {
    int32_t count;
    Creature c[CREATURES_MAX];
    Missile m[MISSILES_MAX];
    int32_t level, goal;                 /* experience */
    uint16_t practice[WEAPONS], practice_goal[WEAPONS];
    uint8_t skill[WEAPONS];
    uint8_t cool[2];                     /* ticks until each hand can be used again */
    uint8_t swing, swing_for;            /* attack picture 0-3 and ticks left */
    uint8_t poisoned, tired, strain;     /* tired: endurance lost; strain: on the way to the next point */
    uint8_t saved, dead;                 /* saved: the hero will come back once */
    uint8_t shown, shown_for;            /* damage number over the hero */
    uint8_t charge[10];                  /* spells left in weapons 114-123 */
    uint16_t rust;                       /* damage done with the Rusted Blade */
} Fight;

enum { DEAD = 1, DEAD_GAZE };

struct World;
void monsters_start(struct World *w, int with_items); /* fills every level from the player's LEVELS */
void monsters_tick(struct World *w);                  /* 1/9 second */
void hero_turn(struct World *w);                      /* every hero_delay clock ticks */
void monsters_leave(struct World *w);                 /* the hero leaves the level: things in the air land */
void monsters_beat(struct World *w);                  /* every six seconds */

const uint8_t *creature_info(const struct World *w, int id); /* 16-byte NPC record */
int creature_flags(const struct World *w, const Creature *c);
int creature_person(const struct World *w, const Creature *c); /* stands still and does not fight */
int creature_talks(const struct World *w, const Creature *c);  /* somebody to have a conversation with */
void creature_provoke(struct World *w, Creature *c);
void creature_vanish(struct World *w, Creature *c);
void creature_name(const struct World *w, const Creature *c, char *out, int n);
void creature_square(const Creature *c, int *row, int *col);

int creature_touches(const Creature *c, int x, int y); /* would a hero at (x, y) be up against it? */
/* The living creature a hero at (x, y) would run into, or -1. */
int monsters_at(const struct World *w, int x, int y);
int monsters_on(const struct World *w, int row, int col); /* does anything but a flyer stand on this square? */
void monsters_push(struct World *w, int x, int y, int dx, int dy); /* the hero walks into bodies */
int monsters_body(const struct World *w, int x, int y);   /* a body there, or -1 */
int monsters_seen(const struct World *w, const Creature *c);

/* hand 0 right, 1 left; button 0 and 1 are the weapon's two attacks, 2 throws it. */
int attack_action(const struct World *w, int hand, int button); /* OBJECTS action, or 255 for none */
int attack_near(const struct World *w, int creature);     /* close enough to hit, whichever way the hero faces */
/* target: who to hit, or -1 for whoever is in front. Returns 1 if the hero did something. */
int hero_attack(struct World *w, int hand, int button, int target);
/* Where the thing in a hand would fly: map pixels, a point a clock tick. hit: the creature it meets, or -1. */
int hero_throw_path(const struct World *w, int hand, int dir, int16_t at[][2], int max, int *hit);

int hero_agility(const struct World *w);                  /* with what the load adds or takes */
int hero_now(const struct World *w, int attribute);       /* what the rules use at this moment */
int hero_normal(const struct World *w, int attribute);    /* without load, tiredness, runes and rage */
/* Clock ticks between the hero's turns: how fast they walk, recover from a blow and cast. */
int hero_delay(const struct World *w);
int hero_armour(const struct World *w);
void hero_hurt(struct World *w, int damage, int poison, int kind);
void hero_tire(struct World *w, int by);
int hero_rest(struct World *w, int by);                   /* 1 if any was needed */
void hero_learn(struct World *w, int exp);
void hero_practise(struct World *w, int weapon, int points);
void creature_hurt(struct World *w, int i, int damage, int poison, int kind, int by_hero);

struct Bolt;
int monsters_hit_by(struct World *w, int x, int y, int by_hero, int fresh); /* creature a bolt at (x, y) touches, or -1 */
int hero_hit_by(const struct World *w, int x, int y);
void monsters_freeze(struct World *w, int ticks);
int monsters_slay(struct World *w);                       /* the Odin rune */
void monsters_zap(struct World *w, int i);
uint16_t item_wear(const struct World *w, int type);      /* how much a new weapon or armour lasts */
#endif
