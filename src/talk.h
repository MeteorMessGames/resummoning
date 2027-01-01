/* Conversations: runs the player's INTERACT scripts. Part of the rules: no windows or drawing. */
#ifndef TALK_H
#define TALK_H
#include <stdint.h>

enum { STORY_VARS = 98, STORY_KINDS = 128, HERO_NAME = 26, TOPICS = 6, TALK_LEN = 1200, WORD_LEN = 40, NO_WORD = -1 };
enum { NPC_MET = 1, NPC_DEAD = 2, NPC_SILENT = 4 /* turned against the hero */ };

/* Those who speak without being there, by their number in NPC. The eight skulls follow TALK_SKULLS. */
enum { TALK_RUKN = 48, TALK_WARMONGER = 70, TALK_SKULLS = 72, TALK_WEAVER = 121, TALK_PALIMPSEST = 125, TALK_GUARDS };
enum { STAFF_STORY = 32, AFTER_BOREL = 34 }; /* variables. The Staff's: 1 and 2 mended, 3 to 5 used */

/* What conversations remember. Kept in saves as it is: only ever add to the end. */
typedef struct {
    uint8_t var[STORY_VARS], npc[STORY_KINDS];
    uint8_t face[STORY_KINDS];           /* portrait after a change, 0 for the one in NPC */
    char name[HERO_NAME];                /* the hero's */
    uint8_t home[3];                     /* level, row, column to be sent back to; row 0 for none */
    /* What the hero looks like; all 0 for one from before heroes could be made. */
    uint8_t made, portrait, second;      /* second: their portrait should they change shape */
    uint8_t twin;                        /* what somebody else with the hero's portrait wears instead */
    uint8_t woman, turned;               /* turned: the portrait looks the other way */
    uint8_t hair[8];                     /* four colours, then those of the second */
    uint8_t gate[3];                     /* the open gateway: level, row, column; row 0 for none */
    int8_t gear[6];                      /* what worn gear has added to each attribute */
    uint8_t aloft;                       /* levitating: the hero weighs nothing and falls down nothing */
} Story;

enum { TALK_NONE, TALK_SAY, TALK_HERO, TALK_AS, TALK_SIGNS, TALK_ASK }; /* AS: somebody else's portrait, in the hero's window */

/* The conversation going on. After each window: talk_next(), or talk_word() when it asks for one. */
typedef struct {
    uint8_t show;                        /* what the window is, TALK_NONE when there is no conversation */
    uint8_t special;                     /* TALK_SAY: opens with the crystal ball's pictures */
    uint8_t start, met, over, leave;
    int16_t id, who, script, rule, at;   /* who: the creature, or -1. at: next action, or -1 */
    int16_t person;                      /* the portrait they have now */
    int16_t face;                        /* this window's portrait, added to the INIT base; -1 the hero's */
    int16_t word, spell;                 /* spell: TALK_SIGNS */
    int16_t topic[TOPICS];               /* keyword numbers, -1 when empty */
    int16_t next[4], next_count;         /* conversations waiting for this one to end */
    char text[TALK_LEN];                 /* '*' before a word that can be asked about */
} Talk;

struct World;
struct Person;
int hero_portrait(const struct World *w);                /* added to the INIT base */
void story_start(struct World *w);
void talk_start(struct World *w, int id, int who);       /* waits its turn if somebody is talking */
void talk_next(struct World *w);                         /* the window has been read */
int talk_word(struct World *w, int keyword);             /* asks. 0 if there was nothing to say to that */
void talk_stop(struct World *w, int finish);             /* finish: do the rest of what was going to happen */
int talk_keyword(const struct World *w, const char *s);  /* its number by the first four letters, or -1 */
int talk_topic(const struct World *w, char out[WORD_LEN], int keyword); /* its spelling. 0 if there is no such word */
int talk_signs(const struct World *w, uint8_t signs[8]); /* TALK_SIGNS: how many, and which, from 0 */
#endif
