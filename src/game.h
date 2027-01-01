/* The player's own game folder, opened and ready to use. */
#ifndef GAME_H
#define GAME_H
#include "level.h"

typedef struct {
    Archive res, levels, text;
    uint8_t palette[768];       /* 8-bit RGB */
    uint8_t map_palette[768];   /* the parchment map has its own */
    uint8_t train_palette[768]; /* and so do the teachers in the story of a new hero */
    uint8_t end_palette[768];   /* and the endings */
    uint8_t *init;              /* INIT: tuning numbers and picture bases */
    size_t init_len;
    int art_tiles, art_hero, art_npc, art_decor, art_icon, art_floor_item, art_worn, art_portrait, art_page, art_missile, art_held, art_effect;
    uint8_t *talks, *words;     /* INTERACT: what people say; KEYWORDS: what can be asked */
    size_t talks_len, words_len;
    int talk_text;              /* TEXT number of the first line */
    uint8_t *faces;             /* F: faces to choose from, and heroes ready made */
    int face_count, ready_count;
    char *tale;                 /* the data part of CODE.1: what is said while a hero is made */
    int start_level, start_row, start_col;
    uint8_t edge[20];           /* which wall ends each wall shape has */
    uint8_t body[10];           /* first body frame for each step */
    WallRules walls;
    uint8_t page[26];           /* spell on each parchment page, 255 none */
    uint8_t brew[15];           /* pairs: what is in the other hand, potion made; 0 ends */
    uint16_t joins[12];         /* hand signs that need a pause before the next */
    uint8_t *objects;           /* OBJECTS: 4-byte header, then 15 bytes for each kind */
    int object_count, object_text; /* TEXT number of the first name */
    uint8_t *npcs;              /* NPC: 2-byte count, then 16 bytes for each kind */
    int npc_count;
    Image *cache;               /* one per RESOURCE entry, loaded on demand; then one more each for game_tween */
    uint8_t *cached;
} Game;

/* Returns NULL on success, or a message for the player. */
const char *game_open(Game *g, const char *folder);
void game_close(Game *g);
/* One of the texts in CODE.1, by where the program keeps its address. Never NULL. */
const char *game_tale(const Game *g, int at);
const Image *game_image(Game *g, int id);
/* The picture number of a creature's halfway steps, made from its art when first drawn (see tween.h). */
static inline int game_tween(const Game *g, int id) { return (int)g->res.count + id; }

typedef struct { int w, h; uint8_t *px; } Screen;

void draw_image(Screen *s, Game *g, int id, int frame, int x, int y);

/* facing: 0 is one row up (up-right on screen), then clockwise. step: 0-5 walk. */
/* step 6-8: attacking. The pictures are numbers from OBJECTS: body and helm as worn, then right and left hand, 0 empty. */
typedef struct { int row, col; int dx, dy; int facing, step; int body, helm, held[2]; const uint8_t *hair; int lift, unseen, wade; } Hero; /* hair: the four colours it has, or NULL. wade: world_wade() */
enum { BARE_MAN = 0x25, BARE_BODY = 0x26, BARE_HEAD = 2 };

/* A creature: its picture, where that goes in world pixels, and the square it stands on. */
typedef struct { int x, y, art, frame, row, col; } Actor;

/* Fills in the pictures of items lying on a square: up to max, top one last. */
typedef int (*FloorItems)(void *who, int row, int col, int *art, int max);

/* Draws the lit part of the level with world point (camx, camy) at top left. */
void draw_level(Screen *s, Game *g, const Level *lv, const Hero *hero, const Actor *actors, int count, int camx, int camy,
                FloorItems items, void *who);

/* World pixel position of a square's top left corner. */
static inline int square_x(int row, int col) { return (col - row) * 32; }
static inline int square_y(int row, int col) { return (col + row) * 16; }

#endif
