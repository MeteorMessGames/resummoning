/* Spells, runes, parchments and potions. Part of the rules: no windows or drawing. */
#ifndef MAGIC_H
#define MAGIC_H
#include <stdint.h>

enum { SPELLS = 40, HANDS = 12, SPELL_LEN = 8, BOLTS_MAX = 24, BLOCKS_MAX = 8 };
enum { WIZARDRY, SORCERY, ENCHANTRY, HEALING, CLASSES };
enum { STRENGTH, AGILITY, ENDURANCE, ACCURACY, TALENT, POWER, ATTRIBUTES };
enum { SPELL_KANO = 11, SPELL_TELEPORT = 15 };
/* Things that wear off. The first six are attributes raised by runes. */
enum { T_SIGHT = 6, T_FIRE_SHIELD, T_LIGHT_SHIELD, T_RAGE, T_SWIFT, T_INVISIBLE, T_WEAPONS, T_MAGIC, TIMERS };

/* x and y are map pixels, 32 to a square: x down the rows, y along the columns. */
typedef struct { int16_t x, y, art, power; uint8_t live, kind, frame, dir, bounce, burst, steps, foe; } Bolt; /* foe: cast by a creature */
typedef struct { uint8_t live, level, row, col, frame; int16_t left; } Block;

typedef struct {
    int32_t health, health_max, points, points_max, exp;
    int8_t attribute[ATTRIBUTES];
    uint8_t skill[CLASSES];
    uint16_t practice[CLASSES], practice_goal[CLASSES];
    uint8_t ready[SPELLS];        /* how many of each are memorised */
    uint8_t chosen[CLASSES];      /* 0-9 */
    uint8_t hands[HANDS];         /* hand signs the hero has seen */
    uint8_t known[SPELLS];        /* spells the hero has read about */
    uint8_t timer[TIMERS];
    uint8_t casting, spell, sign, wait, blank; /* casting: signs in the spell, 0 when idle */
    uint8_t rest;
    int32_t clock;                /* ticks until the next six-second beat */
    Bolt bolt[BOLTS_MAX];
    Block block[BLOCKS_MAX];
} Magic;

struct World;
void magic_start(struct World *w);
void magic_starting_gear(struct World *w); /* the ordinary hero's: a falchion and a sorcerer's parchment */
void magic_give_gear(struct World *w, int magic, int weapon, int clothes);

/* Hand signs of a spell, 0-11 each. Returns how many. */
int spell_signs(const struct World *w, int spell, uint8_t signs[SPELL_LEN]);
int spell_cost(const struct World *w, int spell);
void spell_name(const struct World *w, int spell, char *out, int n);
int magic_room(const struct World *w, int cls);  /* spells of a class the hero can hold safely */
int magic_held(const struct World *w, int cls);  /* and how many they hold */
/* 1 if the signs made a spell. A wrong try costs a point a sign. */
int magic_memorise(struct World *w, const uint8_t *signs, int n);

void magic_cast(struct World *w, int cls);
void magic_cycle(struct World *w, int cls);
void magic_tick(struct World *w);                /* 1/9 second */
void magic_turn(struct World *w);                /* the hero's turn: the next hand sign */

int item_page(const struct World *w, int item);  /* parchment page, or 0 */
void magic_read(struct World *w, int item);
int item_usable(const struct World *w, int item); /* a rune, potion, food or the map */
/* 1 if something happened, 2 if it is the map. */
int magic_use(struct World *w, int slot);
int magic_power(struct World *w, int slot);      /* what the item does, without using it up. As above. */
void magic_after_borel(struct World *w);          /* the game goes on after ENDING_BOREL */
/* A trap in a level: a spell from a square, in the direction of a facing. */
void magic_trap(struct World *w, int spell, int row, int col, int dir);
/* A creature's spell, from map pixel (x, y). */
void magic_shoot(struct World *w, int spell, int x, int y, int dir, int power);
#endif
