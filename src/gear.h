/* What enchanted gear does while it is worn or held. Part of the rules: no windows or drawing. */
#ifndef GEAR_H
#define GEAR_H

/* Effect numbers in OBJECTS byte 12. Speed is in hero_delay. */
enum { GEAR_CHAIN = 140, GEAR_PLATE, GEAR_FEAR, GEAR_LEVITATE, GEAR_ARCHER, GEAR_PROTECT = 150, GEAR_HEAL = 151, GEAR_AXES = 159,
       GEAR_AMULET = 176, GEAR_AMULET_END = 193, GEAR_LUCK = 195, GEAR_UNSEEN = 199, GEAR_POINTS = 204, GEAR_FIREPROOF = 207, GEAR_MIRROR = 219 };

struct World;
int gear_worn(const struct World *w, int effect);  /* how many of the figure's things do this */
void gear_changed(struct World *w);                /* raises and lowers what follows from the gear; may drop the hero down a pit */
void gear_loaded(struct World *w);                 /* the hero comes from the original with all of it already counted in */
void gear_beat(struct World *w);                   /* six seconds: some of it wears off */
void gear_turn(struct World *w);                   /* the hero's turn */
int hero_unseen(const struct World *w);            /* by the spell or a cloak */
int hero_skill(const struct World *w, int k);      /* with a kind of weapon */
#endif
