/* LEVELS: one dungeon floor. Format: docs/formats.md */
#ifndef LEVEL_H
#define LEVEL_H
#include "archive.h"

#define LEVEL_MAX 64
#define TILE_SOLID 0xFF

/* Per-square flags, as the original keeps them (record byte +2). */
enum {
    SQ_ACTIVE = 0x02, SQ_DOOR = 0x04, SQ_PLATE = 0x08,
    SQ_SPECIAL = 0x10, SQ_MARK = 0x20, SQ_DECOR = 0x40
};

typedef struct { uint8_t flags, value; } Square;

typedef struct {
    int h, w;
    uint16_t art[32];                      /* header words, relative to the tile art base */
    uint8_t tile[LEVEL_MAX][LEVEL_MAX];    /* [row][column] */
    Square sq[LEVEL_MAX][LEVEL_MAX];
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

#endif
