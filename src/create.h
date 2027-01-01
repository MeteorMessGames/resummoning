/* Making a new hero: the rules of it, and its screens. Knows nothing about windows.
 * Classic tells the original's story (CODE.1) and asks as it goes; Modern asks for the face and the name in it, and then has everything on one sheet. */
#ifndef CREATE_H
#define CREATE_H
#include "hud.h"
#include "tall.h"

enum { MOST = 20 }; /* an attribute can not start higher */
enum { BY_CHANCE, BY_POOL, BY_BOTH }; /* the original's three ways to get attributes */

/* As in the player's file F. */
typedef struct Person { char name[HERO_NAME]; uint8_t face, attribute[ATTRIBUTES], magic, weapon; } Person;

/* Rolls attributes. Returns how many points there are left to give out. */
int person_roll(Person *p, int way, uint32_t *seed);
void person_ready(const Game *g, int i, Person *p); /* one of those the game came with */
int person_woman(const Game *g, const Person *p);
void person_name(const Game *g, Person *p, uint32_t *seed); /* one of the original's names, if they have none */
/* Turns the ordinary hero of world_open() into this one, with what they start with. */
void hero_make(World *w, const Person *p);

enum { STEP_TITLE, STEP_READY, STEP_TOLD, STEP_FACE, STEP_NAME, STEP_WAY, STEP_POINTS, STEP_WEAPON, STEP_MAGIC, STEP_SHEET };
enum { CREATE_GOING, CREATE_DONE, CREATE_LEFT, CREATE_RESTORE };
enum { SHEET_H = 200 };
enum { KEY_ENTER = 1, KEY_ESCAPE, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_BACK, KEY_NEXT, KEY_BEFORE };

/* How Modern's sheet puts its things down, for a window that draws them sharper than the original's pixels. */
typedef struct {
    void *who;
    int bare;                                                   /* the frame and the arrows are there already */
    int (*wide)(void *who, const char *t);
    void (*words)(void *who, int x, int y, const char *t, int tint, int ends); /* ends: x is where it ends */
    void (*outline)(void *who, int x, int y, int w, int h);
    int (*face)(void *who, int face, int x, int y);             /* 0: it has none, show the original's */
} Look;

typedef struct {
    Game *game;
    const Hud *hud;
    const Look *look;           /* or NULL for the original's pixels */
    Tall pen;
    int classic, step, at;      /* at: the chosen line, or -1 */
    int fresh;                  /* the sheet was just opened: the letter that did it is not for the name */
    int titled;                 /* Modern's sheet, after the original's title */
    int modern;                 /* Modern's story before the sheet, drawn as in Classic */
    int page;                   /* STEP_TOLD: which part of the story */
    double left;                /* seconds until it goes on by itself */
    int method, pool, line;     /* line: the attribute being changed */
    int ready;                  /* STEP_READY: which one */
    int x, y, pointing;         /* the mouse, in the picture's pixels; pointing: it moved last, not the keys */
    int result;
    double blink;
    uint32_t seed;
    uint8_t least[ATTRIBUTES];  /* points can not be taken from what was rolled */
    Person who;
} Create;

int create_open(Create *c, Game *g, const Hud *hud, int classic, uint32_t seed); /* 0 on success */
void create_title(Create *c);                    /* Modern: the original's title first, then the story and the sheet */
void create_close(Create *c);
enum { FACE_LESS = 68, FACE_MORE = 234, FACE_ROW = 38 }; /* Modern's arrows beside the orb, on 200 lines */
int create_telling(const Create *c);             /* Modern's story: which part of it, from 1, or 0 */
/* What that part, or the question for the face or the name, shows and says, for a window that draws it itself. */
enum { SHOW_COUNCIL, SHOW_HALL, SHOW_ARRIVE, SHOW_OFFER, SHOW_OATH, SHOW_KHAIL, SHOW_JAIRUS, SHOW_BOTH };
typedef struct { int show, face; char text[400]; const char *under; } Part; /* face: in the orb, or -1. under: a second text, below, or the name so far, or NULL */
void create_part(const Create *c, Part *p);
int create_height(const Create *c);
void create_draw(Create *c, Screen *s, uint8_t palette[768]);
void create_tick(Create *c, double dt);
/* A KEY_ value or a small letter. */
void create_key(Create *c, int key);
void create_type(Create *c, const char *text); /* only matters while a name is being typed */
void create_mouse(Create *c, int x, int y);
void create_click(Create *c, int right);
#endif
