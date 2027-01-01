/* The rules: levels that remember changes, items, gates, plates, levers and links.
 * Nothing here knows about windows or drawing. */
#ifndef WORLD_H
#define WORLD_H
#include "effects.h"
#include "ending.h"
#include "game.h"
#include "gear.h"
#include "magic.h"
#include "monsters.h"
#include "rocks.h"
#include "talk.h"

enum { LEVELS_MAX = 64, ITEMS_MAX = 6000, PACK_MAX = 48, HERO_WEIGHT = 100 };

/* Pack slots: 20 shelves, the figure, then 20 more shelves in Modern. The figure's first six are
 * in the order of the kinds in OBJECTS. */
enum { SHELF_MAX = 20, SLOT_HEAD = 20, SLOT_BODY, SLOT_FEET, SLOT_GLOVES, SLOT_BACK, SLOT_NECK, SLOT_RIGHT, SLOT_LEFT, SLOT_MORE };

typedef struct { uint8_t type, used; uint16_t charges; int16_t next, inside; } Item;

/* Fields of a 15-byte OBJECTS record. */
enum { OB_SIZE, OB_NAME, OB_WEIGHT, OB_HOLDS, OB_CHARGES = 9, OB_ICON, OB_FLAGS, OB_KIND = 13 };

typedef struct World {
    Game *game;
    Level *levels[LEVELS_MAX];
    int count, no, row, col;     /* current level and the hero's square */
    Item item[ITEMS_MAX];
    int16_t pack[PACK_MAX];      /* carried items, -1 when empty */
    uint32_t seed;
    int small_pack;              /* the original's 20 shelves only */
    int shelf_page;              /* which 20 shelves show */
    int facing;                  /* which way the hero looks, 0-7 */
    int hx, hy;                  /* the hero's exact place, as in Creature */
    Magic magic;
    Fight fight;
    Story story;
    Rock rock[ROCKS_MAX];
    int rock_count;
    int tx, ty, stride;          /* not saved: where the floor was last felt, and units walked since */
    int effect, effect_row, effect_col; /* not saved: the picture effect to show now, and the square of a flash */
    int effect_who;              /* not saved: whose picture it is: 0 the hero, -1 somebody not there, else a creature and one */
    int ending;                  /* not saved: an ENDING_ value to show once nobody is talking */
    int warned;                  /* not saved: which floor the hero was told about */
    int bumped, heavy;           /* not saved: clock ticks until a push counts again; the hero is pushing a pillar */
    Talk talk;                   /* not saved */
    int turn;                    /* clock ticks saved up for the hero's next turn */
    int moved;                   /* the rules moved the hero: 1 same level, 2 new level */
    int dirty;                   /* walls or gates changed: light the level again */
    double played;               /* seconds played, over every session */
    char say[512];               /* message for the player; empty when read */
    char broke[96];              /* not saved: "Your ... breaks", which Modern keeps in sight; empty when read */
} World;

int world_open(World *w, Game *g);              /* 0 on success */
void world_close(World *w);
Level *world_level(World *w);
void world_go(World *w, int level, int row, int col);
void world_enter(World *w, int row, int col);   /* the hero stepped onto a square */
void world_walked(World *w);                    /* the hero walked to hx, hy: harmful floors */
void world_floor_beat(World *w);                /* every six seconds */
enum { DEEP = 3, OVER_HEAD };
int world_wade(const World *w);                 /* how deep in sewage: 0 not at all; from DEEP the arms are under */
enum { CLOCK_RATE = 182 };                      /* the original's clock: ticks in ten seconds */
void world_tick(World *w);                      /* two clock ticks: gates slide */

int world_blocked(const World *w, int row, int col); /* does a magic wall stand here? */
int world_walkable(const World *w, int row, int col); /* for the hero, who may levitate */

/* Archways, ladders: walking against the square in direction dr, dc. Returns 1 if it led somewhere. */
int world_push(World *w, int row, int col, int dr, int dc);

enum { USE_NONE, USE_SIGN, USE_LADDER, USE_LEVER, USE_SLOT, USE_ARCH, USE_TAKE, USE_PUSH, USE_SEAL };
int world_use_kind(World *w, int row, int col);  /* what using this square would do */
void world_use(World *w, int row, int col);
int world_take(World *w, int row, int col, int item); /* item -1: the top one. Returns pack slot or -1 */
int world_drop(World *w, int slot, int row, int col); /* 1 if dropped */
int shelf_slot(const World *w, int i);           /* pack slot shown on shelf i */
int shelf_more(const World *w);                  /* is there a second page? */
/* Moves an item to another slot: into a container, onto the figure, or swapping. 1 if moved. */
int world_place(World *w, int from, int to);
int world_wear(World *w, int slot);              /* puts on or takes off */
int world_pack_into(World *w, int slot, int box);  /* pack slot into a carried container */
int world_unpack(World *w, int slot);            /* moves a container's contents to the pack */

/* A save holds every level as the hero left it. 0 on success; a failed load changes nothing. */
int world_save(const World *w, const char *path);
enum { SAVE_NAME = 50 }; /* as many letters as the original allows, and the end */
typedef struct { char name[SAVE_NAME], hero[HERO_NAME]; int level, face; double played; int64_t when; } SaveInfo; /* face: -1 not known. when: seconds since 1970 */
int world_save_as(const World *w, const char *path, const char *name);
int world_peek(const char *path, SaveInfo *out);       /* what a save is, without loading it. 0 on success */
int world_rename(const char *path, const char *name);  /* 0 on success */
int world_load(World *w, const char *path);

const uint8_t *object_info(const Game *g, int type);
void item_name(const World *w, int item, char *out, size_t n);
int item_icon(const World *w, int item);        /* pack picture, counted from the first one */
int item_weight(const World *w, int item);
int pack_weight(const World *w);
#endif
