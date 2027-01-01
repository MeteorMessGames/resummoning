/* Each ending is worked out as a film when it begins, by going through the original's program; what the original
 * rolled dice for falls the same way every time. Addresses are CODE.1's, segment 0048, unless they say otherwise. */
#include "ending.h"
#include "frame.h"
#include <stdlib.h>
#include <string.h>

#define AT_ONCE 0.5  /* where the original did not wait at all */
enum { SECOND = 18, MORE = 1024 };
enum { PIC, BACK /* mirrored */, SIZED, PORTAL, VINES, DOORS };
enum { DARK = 1, DARK_EYES = 2 };

struct EndPut { int16_t kind, id, frame, y, x, part, of; };
struct EndFrame {
    float ticks;
    int first, count, skip;      /* skip: the frame a key goes to, or 0 */
    int16_t say, say_h;          /* where CODE.1's text is, or a TEXT entry's number in ENDING_LAST */
    uint8_t cycle, green, dark;  /* cycle: the portal's colours turn */
    uint8_t lo, hi, share, rgb[3]; /* lo to hi: only share eighths of their own colour, the rest rgb (0 to 63) */
};

/* Pictures, counted from INIT's third word. */
enum { ROOM, HER, HER_HEAD, HER_LOOK, GOD, GOD_ARM, GOD_CASTS, BALL, WITCH, WITCH_ARM, WITCH_CASTS, BOREL, GATE, GOD_FEET, BOREL_FEET, WITCH_FEET,
       KNEELS, ROBE, KNEEL_FEET = 19, SKY, SKY_LOW, SPARK, BOLT = 37, HER_WALK = 42, LEGS, HITS = 45 };
/* The fighters, and other tables, in CODE.1's data. */
enum { T_WITCH = 0x28D6, T_HER = 0x290C, T_GOD = 0x2942, T_LINES = 0x28A4, T_GLOW = 0x2874, T_GOD_AT = 0x297C, T_GOD_SIZE = 0x2994, T_WITCH_AT = 0x29AC, T_WITCH_SIZE = 0x29C0 };
enum { F_HOME_Y, F_HOME_X, F_Y, F_X, F_TO_Y, F_TO_X, F_H, F_W, F_BODY, F_BODY_Y, F_BODY_X, F_GOES, F_FACES, F_LOSES, F_BOLT_Y, F_ARM_Y = 16, F_ARM_X, F_ARM,
       F_HEAD_Y = 21, F_HEAD_X, F_HEAD, FIGHTER = 25 };

typedef struct { int16_t v[FIGHTER]; } Fighter;

typedef struct {
    Ending *e;
    int bad, room_f, room_p;     /* out of memory; room for frames and pictures */
    EndPut base[24];             /* what stays */
    int stays;
    EndFrame look;               /* what the next frame takes over */
    double t;                    /* clock ticks so far */
    uint32_t seed;
    int began;                   /* the first picture of the frame being made */
} Film;

static int read16(const Game *g, int at) { return (int16_t)((uint8_t)g->tale[at] | (uint8_t)g->tale[at + 1] << 8); }
static int any(Film *f, int n) { return (int)(((f->seed = f->seed * 1103515245u + 12345u) >> 16 & 0x7FFF) % (uint32_t)n); }
static int art(const Film *f, int pic) { const Game *g = f->e->pen.game; return g->init[4] + g->init[5] * 256 + pic; }

static void size_of(const Film *f, int pic, int *w, int *h)
{
    const Image *im = game_image(f->e->pen.game, art(f, pic));
    *w = im ? im->w : 8;
    *h = im ? im->h == 1 ? im->frames : im->h : 8;
}

/* ---- Making the film ---- */

static void put(Film *f, EndPut p)
{
    Ending *e = f->e;
    if (e->puts == f->room_p) {
        EndPut *more = realloc(e->put, (size_t)(f->room_p + 4 * MORE) * sizeof *more);
        if (!more) { f->bad = 1; return; }
        e->put = more;
        f->room_p += 4 * MORE;
    }
    e->put[e->puts++] = p;
}

static void stay(Film *f, EndPut p) { if (f->stays < (int)(sizeof f->base / sizeof *f->base)) f->base[f->stays++] = p; }
static EndPut pic(int id, int y, int x) { return (EndPut){ PIC, (int16_t)id, 0, (int16_t)y, (int16_t)x, 0, 0 }; }
static EndPut gate(int y, int x, int colours) { return (EndPut){ PORTAL, GATE, 0, (int16_t)y, (int16_t)x, (int16_t)colours, 0 }; }

/* Between begin() and end() come the pictures that are in this frame only. */
static void begin(Film *f)
{
    f->began = f->e->puts;
    for (int i = 0; i < f->stays; i++) put(f, f->base[i]);
}

static EndFrame *end(Film *f, double ticks)
{
    static EndFrame spare;
    Ending *e = f->e;
    if (e->frames == f->room_f) {
        EndFrame *more = realloc(e->frame, (size_t)(f->room_f + MORE) * sizeof *more);
        if (!more) { f->bad = 1; return &spare; }
        e->frame = more;
        f->room_f += MORE;
    }
    EndFrame *q = &e->frame[e->frames++];
    *q = f->look;
    q->ticks = (float)ticks;
    q->first = f->began;
    q->count = e->puts - f->began;
    q->skip = 0;
    f->t += ticks;
    return q;
}

static void hold(Film *f, double ticks, int cut)
{
    begin(f);
    EndFrame *q = end(f, ticks);
    if (cut) q->skip = f->e->frames;
}

/* Library 2907 and 29a8: eight steps to a colour, or from it. */
static void fade(Film *f, int lo, int hi, int r, int g, int b, int out)
{
    for (int i = 0; i < 8; i++) {
        begin(f);
        EndFrame *q = end(f, AT_ONCE);
        q->lo = (uint8_t)lo;
        q->hi = (uint8_t)hi;
        q->share = (uint8_t)(out ? 7 - i : i + 1);
        q->rgb[0] = (uint8_t)r; q->rgb[1] = (uint8_t)g; q->rgb[2] = (uint8_t)b;
    }
}

/* 1502. Returns the seconds it gives a text; line -1 clears it. */
static int say(Film *f, int line)
{
    const Tall *p = &f->e->pen;
    f->look.say = (int16_t)(line < 0 ? 0 : T_LINES + 2 * line);
    if (line < 0) return 0;
    int w = tall_wide(p, game_tale(p->game, f->look.say));
    return w / 320 * 3 + w % 320 / 150 + 3;
}

/* 8305 and aee8: a portal opens, colour by colour */
static void opens(Film *f, int y, int x, const EndPut *over, int n)
{
    for (int i = 0; i < 64; i += 4) {
        begin(f);
        put(f, gate(y, x, i + 4));
        for (int k = 0; k < n; k++) put(f, over[k]);
        end(f, AT_ONCE);
    }
}

static void closes(Film *f, int y, int x)
{
    for (int i = 64; i >= 0; i -= 4) {
        begin(f);
        put(f, gate(y, x, i));
        end(f, AT_ONCE);
    }
}

/* 8823: somebody comes out of a portal */
static void arrives(Film *f, int gate_y, int gate_x, int y, int x, int who, int arm, int feet_y, int feet_x, int feet, int line)
{
    int w, h, stays = f->stays;
    gate_y += 8;
    gate_x += 20;
    size_of(f, who, &w, &h);
    opens(f, gate_y, gate_x, NULL, 0);
    say(f, line);
    for (int i = 1; i <= 10; i++) {
        begin(f);
        put(f, gate(gate_y, gate_x, 64));
        for (int k = 0; k < 1 + (arm >= 0); k++)
            put(f, (EndPut){ SIZED, (int16_t)(k ? arm : who), 0, (int16_t)(y + h / 2 - (h * i + 5) / 10 / 2), (int16_t)(x + w / 2 - (w * i + 5) / 20), (int16_t)i, 10 });
        if (i == 10) put(f, pic(feet, feet_y, feet_x));
        end(f, AT_ONCE);
    }
    for (int i = 64; i >= 0; i -= 4) { /* and it closes behind them */
        begin(f);
        put(f, gate(gate_y, gate_x, i));
        put(f, pic(who, y, x));
        if (arm >= 0) put(f, pic(arm, y, x));
        put(f, pic(feet, feet_y, feet_x));
        end(f, AT_ONCE);
    }
    say(f, -1);
    f->stays = stays;
    stay(f, pic(who, y, x));
    if (arm >= 0) stay(f, pic(arm, y, x));
    stay(f, pic(feet, feet_y, feet_x));
}

/* 8cd3: sparks round somebody for ten seconds, or until a key. They are n areas: two tables of y, x. */
static void sparks(Film *f, int y, int x, int n, int at, int size, int hand_y, int left, int right)
{
    const Game *g = f->e->pen.game;
    int on[6] = { 0 }, age[6] = { 0 }, sy[6] = { 0 }, sx[6] = { 0 }, pair = 0, stop = 0, left_over = 0, first = f->e->frames, last = first;
    double start = f->t;
    while (left_over != 2 && !f->bad) {
        begin(f);
        for (int i = 0; i < 6; i++) {
            if (!stop && i < 5 && !on[i] && !on[i + 1] && !pair) { /* one in each hand */
                if (any(f, 100) < 20) {
                    on[i] = on[i + 1] = 1;
                    age[i] = age[i + 1] = 0;
                    sy[i] = sy[i + 1] = y + hand_y;
                    sx[i] = x + left;
                    sx[i + 1] = x + right;
                }
                pair = i + 1;
            }
            if (on[i]) {
                put(f, (EndPut){ PIC, SPARK, (int16_t)(age[i] < 5 ? age[i] : 8 - age[i]), (int16_t)(sy[i] - 4), (int16_t)(sx[i] - 8), 0, 0 });
                age[i]++;
            } else if (!stop && any(f, 100) < 25) {
                int k = any(f, n);
                on[i] = 1;
                age[i] = 0;
                sy[i] = y + read16(g, at + 4 * k) + any(f, read16(g, size + 4 * k));
                sx[i] = x + read16(g, at + 4 * k + 2) + any(f, read16(g, size + 4 * k + 2));
            }
            if (age[i] == 9) { on[i] = 0; if (i + 1 == pair) pair = 0; }
        }
        end(f, AT_ONCE);
        if (stop) { left_over++; for (int i = 0; i < 6; i++) left_over -= on[i]; }
        else if (f->t - start > 180) { stop = 1; last = f->e->frames; }
    }
    for (int i = first; i < last && !f->bad; i++) f->e->frame[i].skip = last;
}

/* 8438: light gathers before one or two of them, and then there is nothing else */
static void ball(Film *f, int two, int line)
{
    int w, h, steps = two ? 10 : 20;
    size_of(f, BALL, &w, &h);
    say(f, line);
    for (int i = 0; i < steps; i++) {
        int high = (h * (i + 1) + steps / 2) / steps, broad = ((w * (i + 1) + steps / 2) / steps + 7) / 8 * 8, y = 152 - high / 2;
        begin(f);
        for (int k = 0; k <= two; k++) {
            int x = i * 5 + (k ? 0x8B : 0x3B) - broad / 2;
            put(f, (EndPut){ SIZED, BALL, 0, (int16_t)(y < 100 ? 100 : y), (int16_t)(x < 8 ? 8 : x), (int16_t)(i + 1), (int16_t)steps });
        }
        end(f, AT_ONCE);
    }
    say(f, -1);
    if (f->bad) return;
    stay(f, f->e->put[f->e->puts - 1]);
    if (two) stay(f, f->e->put[f->e->puts - 2]);
    fade(f, 0, 255, 63, 63, 0, 1);
    f->look.cycle = 0;
    f->stays = 0;
    fade(f, 0, 255, 63, 63, 0, 1); /* what was yellow is black before the sky is seen */
    for (int i = 0; i < 8 && !f->bad; i++) { EndFrame *q = &f->e->frame[f->e->frames - 8 + i]; q->share = 0; q->rgb[0] = q->rgb[1] = (uint8_t)(63 * (7 - i) / 8); }
}

/* ---- The battle ---- */

static Fighter fighter(const Film *f, int at)
{
    Fighter r;
    for (int i = 0; i < FIGHTER; i++) r.v[i] = (int16_t)read16(f->e->pen.game, at + 2 * i);
    return r;
}

/* 900d: one step towards where they are going, or a new place to go to, near home */
static void sways(Film *f, Fighter *r)
{
    int16_t *v = r->v;
    if (!v[F_GOES]) {
        v[F_TO_Y] = (int16_t)(v[F_HOME_Y] + any(f, 15));
        v[F_TO_X] = (int16_t)(v[F_HOME_X] + any(f, 15));
        v[F_GOES] = v[F_Y] != v[F_TO_Y] || v[F_X] != v[F_TO_X];
        return;
    }
    int dy = v[F_TO_Y] - v[F_Y], dx = v[F_TO_X] - v[F_X];
    if (abs(dy) >= abs(dx) && dy) v[F_Y] = (int16_t)(v[F_Y] + (dy < 0 ? -1 : 1));
    if (abs(dx) >= abs(dy) && dx) v[F_X] = (int16_t)(v[F_X] + (dx < 0 ? -1 : 1));
    if (v[F_Y] == v[F_TO_Y] && v[F_X] == v[F_TO_X]) v[F_GOES] = 0;
}

/* 9493. Those who face left are mirrored, and their x is their right side. */
static void limb(Film *f, const Fighter *r, int id, int dy, int dx)
{
    int w, h, right = r->v[F_FACES] == 1;
    if (id < 0) return;
    size_of(f, id, &w, &h);
    put(f, (EndPut){ (int16_t)(right ? PIC : BACK), (int16_t)id, 0, (int16_t)(r->v[F_Y] + dy), (int16_t)(r->v[F_X] + (right ? dx : dx - w)), 0, 0 });
}

static void stands(Film *f, const Fighter *r, int head, int arm)
{
    const int16_t *v = r->v;
    limb(f, r, v[F_BODY], v[F_BODY_Y], v[F_BODY_X]);
    limb(f, r, v[F_ARM + arm], v[F_ARM_Y], v[F_ARM_X]);
    limb(f, r, v[F_HEAD + head], v[F_HEAD_Y], v[F_HEAD_X]);
}

/* 90ef: is a bolt at x up against somebody who faces that way? */
static int struck(Fighter *const r[], int n, int x, int faces)
{
    if (faces == -1) x += 24;
    for (int i = 0; i < n; i++) {
        const int16_t *v = r[i]->v;
        if (v[F_FACES] == faces && (faces == 1 ? x >= v[F_X] && x <= v[F_X] + v[F_W] - 32 : x >= v[F_X] - v[F_W] + 32 && x <= v[F_X])) return 1;
    }
    return 0;
}

/* 916d: a bolt flies while all else is still. arms: how each holds theirs. */
static void bolt(Film *f, Fighter *const r[], int n, int by, const int arms[])
{
    const int16_t *v = r[by]->v;
    int way = v[F_FACES], x = v[F_X] + v[F_W] * way - (way == 1 ? 24 : 0), y = v[F_Y] + v[F_BOLT_Y], kind = way == 1 ? BACK : PIC;
    for (int k = 0; k < 200; k++, x += way * 4) {
        begin(f);
        for (int i = 0; i < n; i++) stands(f, r[i], 0, arms[i]);
        put(f, (EndPut){ (int16_t)kind, BOLT, (int16_t)any(f, 2), (int16_t)y, (int16_t)x, 0, 0 });
        end(f, AT_ONCE);
        if (struck(r, n, x, -way)) break;
    }
    x = (x & ~7) + (way == 1 ? 8 : 0);
    for (int k = 0; k < 4; k++) {
        begin(f);
        for (int i = 0; i < n; i++) stands(f, r[i], 0, arms[i]);
        if (k < 2) put(f, (EndPut){ (int16_t)kind, (int16_t)(HITS + k), 0, (int16_t)(y - 32), (int16_t)x, 0, 0 });
        end(f, AT_ONCE);
    }
}

/* 961a: they fight for twenty seconds or until a key, and then one of them loses */
static void battle(Film *f, Fighter *const r[], int n, int fades, int line, int last_line)
{
    int arms[3] = { 0 }, shots = 0, by = -1, first = f->e->frames, start_of_end;
    say(f, line);
    if (fades) {
        int kept = f->stays, from;
        begin(f);
        from = f->e->puts;
        for (int i = 0; i < n; i++) stands(f, r[i], 0, 0);
        for (int i = from; i < f->e->puts && !f->bad; i++) stay(f, f->e->put[i]);
        fade(f, 0, 255, 0, 0, 0, 0);
        f->stays = kept;
        first = f->e->frames;
    }
    double start = f->t, next = f->t + (any(f, 3) + 1) * SECOND;
    while (f->t - start <= 360 && !f->bad) {
        int fires = f->t > next;
        if (fires && by >= 0) {
            bolt(f, r, n, by, arms);
            if (++shots == 2) say(f, -1);
            by = -1;
            next = f->t + (any(f, 3) + 1) * SECOND;
        } else if (fires) by = any(f, n);
        begin(f);
        for (int i = 0; i < n; i++) {
            sways(f, r[i]);
            arms[i] = by < 0 ? 0 : by == i ? 1 : 2;
            stands(f, r[i], 0, arms[i]);
        }
        end(f, AT_ONCE);
    }
    start_of_end = f->e->frames;
    for (int i = first; i < start_of_end && !f->bad; i++) f->e->frame[i].skip = start_of_end;
    do by = any(f, n); while (r[by]->v[F_LOSES]);
    int seconds = say(f, last_line);
    begin(f);
    for (int i = 0; i < n; i++) { arms[i] = i == by; stands(f, r[i], 0, arms[i]); }
    end(f, AT_ONCE);
    bolt(f, r, n, by, arms);
    begin(f);
    for (int i = 0; i < n; i++) stands(f, r[i], r[i]->v[F_LOSES], 0);
    /* The original means to leave time to read this, but compares it with the time of day. */
    EndFrame *q = end(f, f->e->classic ? AT_ONCE : seconds * SECOND);
    q->skip = f->e->frames;
    say(f, -1);
}

static void sky(Film *f)
{
    f->stays = 0;
    stay(f, (EndPut){ VINES, 0, 0, 0, 0, 21, 40 });
    stay(f, pic(SKY, 0x14, 8));
    stay(f, pic(SKY_LOW, 0xDC, 8));
}

/* The winner comes to the middle, ten steps a frame. them: who else is still there. */
static void crosses(Film *f, Fighter *who, Fighter *them, int turns)
{
    int first = f->e->frames, turned = !turns;
    for (int guard = 0; who->v[F_GOES] && guard < 500; guard++) {
        for (int i = 0; i < 10; i++) if (who->v[F_X] != who->v[F_TO_X]) sways(f, who);
        if (!turned && who->v[F_X] < 0xAA) { turned = 1; who->v[F_FACES] = 1; who->v[F_X] = 100; }
        begin(f);
        stands(f, who, 0, 0);
        if (them) stands(f, them, 0, 0);
        end(f, AT_ONCE);
        if (who->v[F_X] == who->v[F_TO_X]) break;
    }
    for (int i = first; i < f->e->frames && !f->bad; i++) f->e->frame[i].skip = f->e->frames;
}

/* 9aaa and a1eb, how both end: the sky goes, then the winner, and their eyes last */
static void world_ends(Film *f, const Fighter *winner, int x, int line)
{
    stay(f, pic(winner->v[15], 0x20, x));
    say(f, line);
    hold(f, 3 * SECOND, 1);
    fade(f, 0, 0xBF, 0, 0, 0, 1);
    f->look.dark = DARK;
    hold(f, 3 * SECOND, 1);
    fade(f, 0xD0, 0xDF, 0, 0, 0, 1);
    f->look.dark = DARK | DARK_EYES;
    hold(f, 3 * SECOND, 1);
    fade(f, 0, 0xFF, 0, 0, 0, 1);
}

/* ---- The four of them ---- */

/* 825e: her bedroom. HER_HEAD + 1 looks at the portal. */
static void room(Film *f)
{
    f->look.cycle = 1;
    stay(f, (EndPut){ VINES, 0, 0, 0x50, 0, 15, 40 });
    stay(f, pic(ROOM, 100, 8));
    stay(f, pic(HER, 0x97, 0xD4));
    stay(f, pic(HER_HEAD, 0x7E, 0xE3));
    fade(f, 0, 255, 0, 0, 0, 0);
    hold(f, 5 * SECOND, 1);
    f->base[3].id = HER_LOOK;
}

static void turn(Film *f, int from, int to) { for (int i = 0; i < f->stays; i++) if (f->base[i].id == from && f->base[i].kind == PIC) { f->base[i].id = (int16_t)to; return; } }
static void gone(Film *f, int id) { for (int i = 0; i < f->stays; i++) if (f->base[i].id == id && f->base[i].kind == PIC) { memmove(f->base + i, f->base + i + 1, (size_t)(--f->stays - i) * sizeof *f->base); return; } }

/* a01d, 9aaa: the god of Magic */
static void magic(Film *f)
{
    room(f);
    arrives(f, 100, 8, 0x6C, 0x29, GOD, GOD_ARM, 0x11A, 0x32, GOD_FEET, 11);
    sparks(f, 0x6C, 0x29, 6, T_GOD_AT, T_GOD_SIZE, 12, 42, 46);
    turn(f, GOD_ARM, GOD_CASTS);
    turn(f, HER_LOOK, HER_HEAD);
    ball(f, 0, 12);
    sky(f);
    Fighter god = fighter(f, T_GOD), her = fighter(f, T_HER), *both[2] = { &god, &her };
    her.v[F_LOSES] = 1;
    god.v[F_LOSES] = 0;
    battle(f, both, 2, 1, 13, 14);
    god.v[F_TO_Y] = (int16_t)(god.v[F_HOME_Y] - 16);
    god.v[F_TO_X] = 0x5A;
    god.v[F_GOES] = 1;
    say(f, 15);
    crosses(f, &god, NULL, 0);
    world_ends(f, &god, 0x5C, 16);
}

/* ac34, a1eb: Chesschantra */
static void witch(Film *f)
{
    room(f);
    arrives(f, 100, 8, 0x7A, 0x3C, WITCH, WITCH_ARM, 0x118, 0x3C, WITCH_FEET, 0);
    f->look.green = 1;
    say(f, 1);
    sparks(f, 100, 8, 5, T_WITCH_AT, T_WITCH_SIZE, 34, 70, 75);
    f->look.green = 0;
    arrives(f, 100, 0x58, 0x6C, 0x79, GOD, GOD_ARM, 0x11A, 0x82, GOD_FEET, 2);
    sparks(f, 0x6C, 0x79, 6, T_GOD_AT, T_GOD_SIZE, 12, 42, 46);
    turn(f, WITCH_ARM, WITCH_CASTS);
    turn(f, GOD_ARM, GOD_CASTS);
    turn(f, HER_LOOK, HER_HEAD);
    ball(f, 1, 3);
    sky(f);
    Fighter god = fighter(f, T_GOD), mother = fighter(f, T_WITCH), her = fighter(f, T_HER), *all[3] = { &god, &mother, &her }, *two[2] = { &mother, &her };
    god.v[F_LOSES] = 1;
    mother.v[F_LOSES] = her.v[F_LOSES] = 0;
    battle(f, all, 3, 1, 4, 5);
    mother.v[F_TO_X] = 0x12;
    mother.v[F_TO_Y] = 0x48;
    mother.v[F_GOES] = 1;
    say(f, 6);
    crosses(f, &mother, &her, 1);
    mother.v[F_HOME_Y] = mother.v[F_Y] = mother.v[F_TO_Y];
    mother.v[F_HOME_X] = mother.v[F_X] = mother.v[F_TO_X];
    mother.v[F_FACES] = her.v[F_LOSES] = 1;
    battle(f, two, 2, 0, 7, 8);
    mother.v[F_TO_Y] = (int16_t)(mother.v[F_HOME_Y] - 16);
    mother.v[F_TO_X] = 0x5A;
    mother.v[F_GOES] = 1;
    say(f, 9);
    crosses(f, &mother, NULL, 0);
    world_ends(f, &mother, 0x6E, 10);
}

/* b4a2: Borel */
static void borel(Film *f)
{
    room(f);
    arrives(f, 100, 8, 0x72, 0x34, BOREL, -1, 0x11A, 0x37, BOREL_FEET, 17);
    hold(f, 3 * SECOND, 1); /* its words are gone by now */
    for (int i = 18; i <= 20; i++) { int n = say(f, i); hold(f, n * SECOND, 1); }
    gone(f, HER);
    gone(f, HER_LOOK);
    int people = f->stays;
    stay(f, pic(LEGS + 1, 0xC0, 0xC9));
    stay(f, pic(KNEELS, 0x7E, 0xC0));
    stay(f, pic(KNEEL_FEET, 0x11C, 0xD0));
    stay(f, pic(ROBE, 0x10C, 0xDC));
    hold(f, AT_ONCE, 0);
    for (int i = 0; i < 4; i++) { /* she leaves her robe, and goes to him */
        f->stays = people;
        stay(f, pic(ROBE, 0x10C, 0xDC));
        stay(f, pic(LEGS + i % 2, 0xC0, 0xB5 - i * 20));
        stay(f, pic(HER_WALK, 0x7E, 0xAC - i * 20));
        stay(f, pic(KNEEL_FEET, 0x11C, 0xBC - i * 20));
        hold(f, 3, 0);
    }
    int n = say(f, 21);
    hold(f, n * SECOND, 1);
    say(f, -1);
    EndPut over[4] = { pic(BOREL, 0x72, 0x34), f->base[f->stays - 3], f->base[f->stays - 2], f->base[f->stays - 1] };
    opens(f, 0x6C, 0x34, over, 4);
    say(f, 22);
    f->stays = 2; /* the vines and the room */
    stay(f, pic(ROBE, 0x10C, 0xDC));
    int w1, h1, w2, h2;
    size_of(f, BOREL, &w1, &h1);
    size_of(f, HER_WALK, &w2, &h2);
    for (int i = 9; i >= 0; i--) { /* b22a */
        begin(f);
        put(f, gate(0x6C, 0x34, 64));
        if (i) {
            int broad = (w1 * i + 5) / 10 + (w2 * i + 5) / 10 - (i * 4 + 5) / 10, x = 0x6E - broad / 2, y = 0xD0 - (i * 160 + 5) / 20;
            int her_x = x + broad - ((w1 * i + 5) / 10 - (i * 4 + 5) / 10); /* the original's sum: 4 pixels nearer than they stood */
            put(f, (EndPut){ SIZED, BOREL, 0, (int16_t)(0xD0 - (h1 * i + 5) / 10 / 2), (int16_t)x, (int16_t)i, 10 });
            put(f, (EndPut){ SIZED, LEGS + 1, 0, (int16_t)(y + (i * 66 + 5) / 10), (int16_t)(her_x + (i * 9 + 5) / 10), (int16_t)i, 10 });
            put(f, (EndPut){ SIZED, HER_WALK, 0, (int16_t)y, (int16_t)her_x, (int16_t)i, 10 });
        }
        end(f, AT_ONCE);
    }
    closes(f, 0x6C, 0x34);
    for (int i = 23; i <= 24; i++) { int s = say(f, i); hold(f, s * SECOND, 1); }
    hold(f, SECOND, 1);
    fade(f, 0, 255, 0, 0, 0, 1);
}

/* CODE.2 1f74:6929: stone doors, a face in them, and who made it */
enum { WALL = 0x3E, STONE = 0x54, THE_END = 0x5A, FACE, LEDGE, CREDITS = 0x157, CREDITS_END = 0x171 };
static void the_end(Film *f)
{
    for (int i = 20; i >= 0; i--) {
        begin(f);
        put(f, (EndPut){ DOORS, STONE, 0, 0, 0, (int16_t)i, 0 });
        end(f, AT_ONCE);
    }
    stay(f, (EndPut){ DOORS, STONE, 0, 0, 0, 0, 0 });
    for (int i = 0; i < 3; i++) {
        static const uint8_t left[3] = { 3, 2, 0 };
        hold(f, AT_ONCE, 0);
        EndFrame *q = &f->e->frame[f->e->frames - 1];
        q->hi = 255;
        q->share = left[i];
        memset(q->rgb, 63, 3);
    }
    f->base[0].id = WALL;
    fade(f, 0, 0x1F, 63, 63, 63, 0);
    hold(f, 5 * SECOND, 0);
    stay(f, pic(THE_END, 10, 0x2C));
    hold(f, 5 * SECOND, 0);
    for (int i = 0; i < 5; i++) {
        EndPut p = i < 3 ? pic(FACE, 0x7C, 0x90) : pic(FACE, 0x72, 0x9F);
        p.frame = (int16_t)i;
        stay(f, p);
        hold(f, i < 3 ? 3 : SECOND, 0);
    }
    hold(f, 10 * SECOND, 1);
    stay(f, pic(LEDGE, 0xB4, 0));
    for (int i = CREDITS; i < CREDITS_END; i++) {
        f->look.say = (int16_t)i;
        hold(f, 45, 1);
    }
    fade(f, 0, 255, 0, 0, 0, 1);
}

/* ---- Showing it ---- */

int ending_open(Ending *e, Game *g, int which, int classic)
{
    static void (*const film[])(Film *) = { magic, witch, borel, the_end };
    memset(e, 0, sizeof *e);
    if (which < ENDING_MAGIC || which > ENDING_LAST || tall_open(&e->pen, g, which == ENDING_LAST)) return -1;
    e->which = which;
    if (which != ENDING_LAST) e->pen.ink = 0xC0; /* bad6 */
    e->classic = classic;
    Film f = { .e = e, .seed = 1992 };
    film[which - ENDING_MAGIC](&f);
    if (f.bad || !e->frames) { ending_close(e); return -1; }
    e->left = e->frame[0].ticks;
    return 0;
}

void ending_close(Ending *e)
{
    free(e->frame);
    free(e->put);
    tall_close(&e->pen);
    memset(e, 0, sizeof *e);
}

void ending_tick(Ending *e, double ticks)
{
    e->t += ticks;
    e->left -= ticks;
    while (e->left <= 0 && !e->over) {
        if (e->at + 1 >= e->frames) { e->over = 1; return; }
        e->left += e->frame[++e->at].ticks;
    }
}

void ending_skip(Ending *e)
{
    int to = e->frame[e->at].skip;
    if (!to) return;
    if (to >= e->frames) { e->over = 1; return; }
    e->at = to;
    e->left = e->frame[to].ticks;
}

int ending_height(const Ending *e) { return e->which == ENDING_LAST ? 200 : TALL_H; }

static void dot(Screen *s, int x, int y, int v) { if (x >= 0 && y >= 0 && x < s->w && y < s->h) s->px[y * s->w + x] = (uint8_t)v; }

static void draw_put(Ending *e, Screen *s, const EndPut *p)
{
    Game *g = e->pen.game;
    int id = (e->which == ENDING_LAST ? 0 : g->init[4] + g->init[5] * 256) + p->id;
    const Image *im;
    if (p->kind == VINES) { tall_vines(&e->pen, s, p->y, p->x, p->part, p->of, 0); return; }
    if (!(im = game_image(g, id))) return;
    int w = im->w, h = im->h == 1 ? im->frames : im->h;
    const uint8_t *px = im->pixels + (im->h > 1 && p->frame < im->frames ? (size_t)p->frame * w * h : 0);
    switch (p->kind) {
    case DOORS: /* 1f74:672f */
        for (int i = 0; i < 160; i++) {
            int col = i % 40, gap = p->part;
            if (col >= gap && col < 40 - gap) draw_image(s, g, id, i, (col < 20 ? col - gap : col + gap) * 8, i / 40 * 50);
        }
        break;
    case SIZED: {
        int broad = (w * p->part + p->of / 2) / p->of, high = (h * p->part + p->of / 2) / p->of;
        for (int r = 0; r < high; r++)
            for (int c = 0; c < broad; c++) {
                int v = px[(r * h / high) * w + c * w / broad];
                if (v != im->transparent) dot(s, p->x + c, p->y + r, v);
            }
        break;
    }
    default:
        for (int r = 0; r < h; r++)
            for (int c = 0; c < w; c++) {
                int v = px[r * w + (p->kind == BACK ? w - 1 - c : c)];
                if (v == im->transparent) continue;
                if (p->kind == PORTAL) {
                    if (v < 0xB0 || v >= 0xB0 + p->part) continue;
                    v = 0xE0 + (v & 15);
                }
                dot(s, p->x + c, p->y + r, v);
            }
    }
}

static void black(uint8_t *palette, int lo, int hi) { memset(palette + lo * 3, 0, (size_t)(hi - lo + 1) * 3); }

void ending_draw(Ending *e, Screen *s, uint8_t palette[768])
{
    const EndFrame *q = &e->frame[e->at];
    Game *g = e->pen.game;
    int last = e->which == ENDING_LAST;
    memcpy(palette, last ? g->palette : g->end_palette, 768);
    memset(s->px, last ? CLEAR : 0, (size_t)s->w * s->h);
    for (int i = 0; i < q->count; i++) draw_put(e, s, &e->put[q->first + i]);
    if (q->say && last) {
        char *t = text_load(&g->text, (uint32_t)q->say);
        if (t) tall_letters(&e->pen, s, (s->w - tall_wide(&e->pen, t)) / 2, 0xB4, t, TALL_GOLD);
        free(t);
    } else if (q->say) tall_tell(&e->pen, s, game_tale(g, q->say), 1, 0, 0x154, TALL_W);
    if (q->cycle) { /* 8686: sixteen colours and then eight move along every six ticks */
        uint8_t was[24 * 3];
        int by = (int)(e->t / 6);
        memcpy(was, palette + 0xE0 * 3, sizeof was);
        for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) was[(16 + i) * 3 + k] = (uint8_t)(q->green && !k ? 0 : read16(g, T_GLOW + 6 * i + 2 * k) * 255 / 63); /* 86e4 */
        for (int i = 0; i < 16; i++) memcpy(palette + (0xE0 + i) * 3, was + (i + by) % 16 * 3, 3);
        for (int i = 0; i < 8; i++) memcpy(palette + (0xF0 + i) * 3, was + (16 + (i + by) % 8) * 3, 3);
    }
    if (q->dark & DARK) black(palette, 0, 0xBF);
    if (q->dark & DARK_EYES) black(palette, 0xD0, 0xDF);
    for (int i = q->lo * 3; q->hi && i < (q->hi + 1) * 3; i++) palette[i] = (uint8_t)((palette[i] * q->share + q->rgb[i % 3] * 255 / 63 * (8 - q->share)) / 8);
}

/* Painted pictures have frames of their own where the original changed its colours: the portal's sixteen, and the glow of the
 * room's crystals. Whoever wins is drawn in colours that never fade before the end (DARK_EYES is for none of their pictures). */
int ending_list(Ending *e, EndShow out[ENDING_SHOWS], EndLight *light)
{
    enum { GLOW = 1, PHASES = 16, WIDE = 160, HIGH = 200 };
    const EndFrame *q = &e->frame[e->at];
    Game *g = e->pen.game;
    int last = e->which == ENDING_LAST, n = 0, fades = q->hi > 0, all = fades && q->lo == 0 && q->hi == 255;
    int phase = q->cycle ? (int)(e->t / 6) : 0;
    memset(light, 0, sizeof *light);
    if (all) {
        for (int i = 0; i < 3; i++) light->rgb[i] = (uint8_t)(q->rgb[i] * 255 / 63);
        light->part = (8 - q->share) * 255 / 8;
    }
    if (q->say && last) light->credit = text_load(&g->text, (uint32_t)q->say);
    else if (q->say) light->say = game_tale(g, q->say);
    for (int i = 0; i < q->count && n < ENDING_SHOWS - 1; i++) {
        const EndPut *p = &e->put[q->first + i];
        int base = last ? 0 : g->init[4] + g->init[5] * 256, far = p->kind == VINES || p->id == SKY || p->id == SKY_LOW, w = 0, h = 0;
        EndShow s = { .id = base + p->id, .frame = p->frame, .x = p->x, .y = p->y, .share = 8, .solid = 255, .mirror = p->kind == BACK };
        if (!last && far && (q->dark & DARK)) continue;
        if (!last && fades && !all && far && !q->lo) s.share = q->share;
        if (p->kind == VINES) {
            w = p->of * 8;
            h = p->part * 16;
            s.id = ENDING_FRAME;
            s.frame = w * 1000 + h;
        } else if (p->kind == DOORS) {
            s.full_w = WIDE; s.full_h = HIGH; s.w = WIDE; s.h = HIGH;
            s.x = (float)(-p->part * 8);
            s.frame = 0;
            out[n++] = s;
            s.x = (float)(WIDE + p->part * 8);
            s.frame = 1;
            out[n++] = s;
            continue;
        } else {
            const Image *im = game_image(g, s.id);
            if (!im) continue;
            w = im->w;
            h = im->h == 1 ? im->frames : im->h;
        }
        s.full_w = w;
        s.full_h = h;
        s.w = (float)w;
        s.h = (float)h;
        if (p->kind == SIZED) {
            s.w = (float)((w * p->part + p->of / 2) / p->of);
            s.h = (float)((h * p->part + p->of / 2) / p->of);
        }
        if (p->kind == PORTAL) { /* it grows from its middle */
            if (!p->part) continue;
            s.w = w * p->part / 64.0f;
            s.h = h * p->part / 64.0f;
            s.x += (w - s.w) / 2;
            s.y += (h - s.h) / 2;
            s.frame = phase % PHASES;
        }
        s.green = q->green && p->id == SPARK;
        out[n++] = s;
        if (!last && p->kind == PIC && p->id == ROOM && q->cycle) {
            static const uint8_t pulse[8] = { 0, 60, 130, 200, 255, 200, 130, 60 };
            s.frame = GLOW;
            s.solid = pulse[phase % 8];
            out[n++] = s;
        }
    }
    return n;
}
