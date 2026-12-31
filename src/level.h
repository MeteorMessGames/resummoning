/* LEVELS: one dungeon floor. Format: docs/formats.md */
#ifndef LEVEL_H
#define LEVEL_H
#include "archive.h"

#define LEVEL_MAX 64
#define TILE_SOLID 0xFF

/* Per-square flags, as the original keeps them (record byte +2). */
enum {
    SQ_ACTIVE = 0x02, SQ_LINK = 0x04, SQ_PLATE = 0x08,
    SQ_GATE = 0x10, SQ_MARK = 0x20, SQ_DECOR = 0x40,
    SQ_THING = 0x80 /* ours: a sign or ladder stands here */
};

typedef struct { uint8_t flags, value; int16_t items; } Square; /* items: first Item, or -1 */

/* Floor plate, lever or key slot. */
typedef struct { uint8_t want, script[2]; int load; } Plate;
/* Portal: flags, two row steps, two column steps. Archway, ladder or pit: flags, level, row, column. */
typedef struct { uint8_t b[5]; } Link;
/* state bits 0-2: 0 shut to 4 open; 8 opening; 0x10 moving; 0x40 runs along columns. */
typedef struct { uint8_t row, col, state; } Gate;
enum { KIND_HARMFUL = 1, KIND_BURNING }; /* header word 11: what the floor tiles 0x1B to 0x1E do */
enum { THING_SIGN = 1, THING_LADDER };
typedef struct { uint8_t row, col, kind, value; } Thing;
typedef struct { uint8_t row, col, count; const uint8_t *type; } StartItems;

typedef struct {
    int h, w;
    uint16_t art[32];                      /* header words, relative to the tile art base */
    uint8_t tile[LEVEL_MAX][LEVEL_MAX];    /* [row][column] */
    Square sq[LEVEL_MAX][LEVEL_MAX];
    Plate plates[256];
    Link links[256];
    Gate gates[256];
    Thing things[256];
    StartItems start[512];
    int plate_count, link_count, gate_count, thing_count, start_count;
    const uint8_t *text, *scripts;         /* inside the archive */
    size_t text_len, scripts_len;
    uint8_t seen[LEVEL_MAX][LEVEL_MAX];    /* lit by the last level_light() */
    uint8_t known[LEVEL_MAX][LEVEL_MAX];   /* ever lit, for the map */
    uint8_t shape[LEVEL_MAX][LEVEL_MAX];   /* tile to draw, set by level_shape() */
    uint8_t halves[LEVEL_MAX][LEVEL_MAX];  /* floor halves under it: 1 top, 2 bottom */
} Level;

/* Wall shaping rules, read from the player's CODE.2 and INIT. */
typedef struct {
    uint8_t rule[18][10], swap[3][15], over[13];
    int8_t dir[8][2]; /* row, column step for each facing */
} WallRules;

int level_load(const Archive *levels, uint32_t index, Level *lv);
void level_light(Level *lv, int row, int col);
/* Reshapes walls that border unseen squares. Call after level_light(). */
void level_shape(Level *lv, const WallRules *wr);
int level_walkable(const Level *lv, int row, int col);
int level_sewage(const Level *lv);          /* the whole floor is sewage, 0x1B the shallowest */
int level_harms(const Level *lv, int row, int col); /* a square worth walking round */
/* Boulders and pillars, which only the start of a level needs. Returns how many. */
typedef struct { uint8_t row, col, pillar, state, dir; } RockStart;
int level_rocks(const Archive *levels, uint32_t index, RockStart *out, int max);
const Thing *level_thing(const Level *lv, int row, int col);

#endif
