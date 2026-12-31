/* Boulders that roll and pillars that slide when pushed. Part of the rules: no windows or drawing. */
#ifndef ROCKS_H
#define ROCKS_H
#include <stdint.h>

enum { ROCKS_MAX = 256 };
enum { BOULDER, PILLAR };
enum { REST, ROLL_ONCE, ROLL_ON }; /* once: until it hits something; on: turns round there */

/* x and y as in Creature. Scripts know a boulder by the square it started on. dir: 0-3, as in Creature. */
typedef struct {
    int16_t x, y;
    uint8_t live, level, kind, state, dir, frame, row, col; /* row, col: where it started */
    uint8_t on_row, on_col;                                 /* the square its weight is on; 0xFF: none yet */
    uint8_t beam, wait;                                     /* beam: a portal is about to take it */
} Rock;

struct World;
void rocks_start(struct World *w);                       /* every level's, from the player's LEVELS */
void rocks_tick(struct World *w);                        /* 1/9 second */
void rocks_script(struct World *w, int op, int row, int col, int dir); /* script commands 5 to 7; dir is a facing */
void rocks_crush(struct World *w, int row, int col);     /* a gate closes here */
void rock_square(const Rock *r, int *row, int *col);
int rock_art(const struct World *w, const Rock *r);
void rock_roll(struct World *w, int i, int facing, int on); /* only along rows and columns */

int rock_touches(const Rock *r, int x, int y);           /* would a hero at (x, y) be up against it? */
int rocks_at(const struct World *w, int x, int y);       /* the one a hero at (x, y) would run into, or -1 */
int rocks_push(struct World *w, int i, int x, int y, int facing); /* the hero walks into it; 1 if it gave way */
int rocks_near(const struct World *w, int x, int y, int x0, int y0); /* does one stop a creature going from (x0, y0) to (x, y)? */
int rocks_hit_by(const struct World *w, int x, int y);   /* the one something flying at map pixel (x, y) touches, or -1 */
int rocks_resting(const struct World *w, int row, int col); /* a boulder lying still on this square, or -1 */

/* The Gateway spell's, which stands in Story.gate. */
int gateway_blocked(const struct World *w, int row, int col); /* is somebody or something in its way? */
int gateway_hit_by(const struct World *w, int x, int y); /* by something flying at map pixel (x, y) */
void gateway_tick(struct World *w);                      /* takes a hero who walks into it */
#endif
