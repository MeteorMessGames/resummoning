/* The original's endings: who the Staff summons, and The End. Knows nothing about windows. */
#ifndef ENDING_H
#define ENDING_H
#include "tall.h"

/* The first three are the original's 'E', 'F' and 'G'. The game goes on after ENDING_BOREL. */
enum { ENDING_NONE, ENDING_MAGIC, ENDING_WITCH, ENDING_BOREL, ENDING_LAST };

typedef struct EndFrame EndFrame;
typedef struct EndPut EndPut;
typedef struct {
    Tall pen;
    int which, classic, over;
    double t, left;              /* clock ticks since it began, and until the next frame */
    EndFrame *frame;
    EndPut *put;
    int frames, puts, at;
} Ending;

int ending_open(Ending *e, Game *g, int which, int classic); /* 0 on success */
void ending_close(Ending *e);
void ending_tick(Ending *e, double ticks);     /* sets over when it is done */
void ending_skip(Ending *e);                   /* what any key did: cuts a wait short */
int ending_height(const Ending *e);            /* 400, or 200 for ENDING_LAST */
/* Where s is left CLEAR the view of the dungeon shows. */
void ending_draw(Ending *e, Screen *s, uint8_t palette[768]);
#endif
