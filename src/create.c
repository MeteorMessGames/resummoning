#include "create.h"
#include "frame.h"
#include "rules.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Places in CODE.1's data where it keeps the addresses of its texts. */
enum { TALE = 0xE92, LABELS = 0x12B3, HIS_NAMES = 0x12C9, HER_NAMES = 0x12D5, MAGICS = 0x12E4, WEAPONS_AT = 0x12EC,
       ON_FACES = 0xF00, ON_WAYS = 0xF4D, ON_WEAPONS = 0xF21, ON_MAGICS = 0xF6E, ON_TITLE = 0xF9A, RECORD = 11 };
/* And of texts themselves. */
enum { T_WHAT_IS = 0x26CB, T_HER = 0x26D5, T_HIS = 0x26D9, T_NAME = 0x26DD, T_SHEET_NAME = 0x2753, T_SHEET_MAGIC = 0x2759, T_SHEET_WEAPON = 0x2760 };
enum { LABEL_HITS = 6, LABEL_SPELLS, LABEL_POOL, LABEL_KEEP, LABEL_REDO };
/* Pictures, counted from INIT's first word. */
enum { P_POINTER = 0, P_COUNCIL = 1, P_COUNCIL_LOW, P_ORB_SHINE, P_KHAIL = 9, P_KHAIL_LOW, P_JAIRUS, P_JAIRUS_LOW, P_WEAPONS = 13, P_MAGICS = 17,
       P_SIGNS = 29, P_COUNCIL_GEM = 47, P_HALL, P_HANDS, P_HANDS_AGAIN, P_OATH, P_HALL_LOW, P_OFFER, P_OATHS };
enum { GOLD = TALL_GOLD, FIRE = 0x40, GREY = 0x00, BRIGHT = 0xE0 /* grey that does not go dark with the picture */ };

/* ---- The rules ---- */

static int chance(uint32_t *seed, int n) { return (int)(((*seed = *seed * 1103515245u + 12345u) >> 16 & 0x7FFF) % (uint32_t)n); }

static int throws(uint32_t *seed, int n, int sides)
{
    int sum = 0;
    while (n--) sum += chance(seed, sides) + 1;
    return sum;
}

/* CODE.1 0048:635b */
int person_roll(Person *p, int way, uint32_t *seed)
{
    for (int i = 0; i < ATTRIBUTES; i++) {
        int n = way == BY_CHANCE ? throws(seed, 3, 4) + throws(seed, 2, 5) : way == BY_BOTH ? throws(seed, 2, 5) : 0;
        p->attribute[i] = (uint8_t)(n > MOST ? MOST : n);
    }
    return way == BY_POOL ? throws(seed, 28, 5) : way == BY_BOTH ? throws(seed, 14, 5) : 0;
}

enum { F_TURNED, F_HAIR, F_SECOND = 5, F_TWIN, F_WOMAN, F_SIZE };
static const uint8_t *face_info(const Game *g, int i) { return g->faces + 8 + F_SIZE * i; }

int person_woman(const Game *g, const Person *p) { return face_info(g, p->face)[F_WOMAN] != 0; }

void person_ready(const Game *g, int i, Person *p)
{
    const uint8_t *r = g->faces + 8 + F_SIZE * g->face_count + 35 * i;
    snprintf(p->name, sizeof p->name, "%.*s", HERO_NAME - 1, (const char *)r);
    p->face = r[26];
    memcpy(p->attribute, r + 27, ATTRIBUTES);
    p->magic = r[33] % CLASSES;
    p->weapon = r[34] % WEAPONS;
}

void person_name(const Game *g, Person *p, uint32_t *seed)
{
    if (!p->name[0]) snprintf(p->name, sizeof p->name, "%s", game_tale(g, (person_woman(g, p) ? HER_NAMES : HIS_NAMES) + 2 * chance(seed, 6)));
}

/* CODE.2 1f74:5d88 */
void hero_make(World *w, const Person *p)
{
    Magic *m = &w->magic;
    Story *s = &w->story;
    const uint8_t *f = face_info(w->game, p->face), *other = face_info(w->game, f[F_SECOND] % w->game->face_count);
    for (int i = 0; i < ATTRIBUTES; i++) m->attribute[i] = (int8_t)p->attribute[i];
    m->health = m->health_max = 20 + p->attribute[STRENGTH] + p->attribute[ENDURANCE];
    m->points = m->points_max = 20 + p->attribute[TALENT] + p->attribute[POWER];
    memset(m->skill, 0, sizeof m->skill);
    memset(w->fight.skill, 0, sizeof w->fight.skill);
    m->skill[p->magic] = 1;
    w->fight.skill[p->weapon] = 1;
    snprintf(s->name, sizeof s->name, "%s", p->name);
    s->made = 1;
    s->portrait = p->face;
    s->second = f[F_SECOND];
    s->twin = f[F_TWIN];
    s->woman = f[F_WOMAN] != 0;
    s->turned = f[F_TURNED] != 0;
    memcpy(s->hair, f + F_HAIR, 4);
    memcpy(s->hair + 4, other + F_HAIR, 4);
    magic_give_gear(w, p->magic, p->weapon, (int)(rules_roll(w) % 4));
}

/* ---- Drawing ---- */

static const char *label(const Create *c, int i) { return game_tale(c->game, LABELS + 2 * i); }
static const char *said(const Create *c, int at) { return c->game->tale + at; }

static void art(const Create *c, Screen *s, int id, int row, int col) { frame_picture(s, c->game, c->game->init[0] + c->game->init[1] * 256 + id, col, row); }

static void fill(Screen *s, int x, int y, int w, int h, int v)
{
    for (int r = y; r < y + h && r < s->h; r++) if (r >= 0) memset(s->px + r * s->w + x, v, (size_t)w);
}

static void council(Create *c, Screen *s, int face)
{
    art(c, s, P_COUNCIL, 3, 0x18);
    art(c, s, P_COUNCIL_LOW, 0xCB, 0x18);
    art(c, s, P_COUNCIL_GEM, 0, 0x85);
    if (!face) return;
    fill(s, 0x88, 0x2C, 0x30, 0x60, 0x5D);
    tall_lines(&c->pen, s, c->game->art_portrait + c->who.face, 0x88, 0x2C, 2, 0);
    art(c, s, P_ORB_SHINE, 0x2C, 0x88);
}

/* ---- The story ---- */

enum { IN_ORB, IN_FACE, IN_HOPE, IN_HALL, IN_KHAIL, IN_JAIRUS, IN_BOTH };
/* What is told: in which picture, which of CODE.1's lines, and what comes after (or 0, the next one). */
static const struct { uint8_t scene, line, then; } told[] = {
    { IN_ORB, 8, 0 }, { IN_ORB, 9, 0 }, { IN_ORB, 10, 0 }, { IN_FACE, 11, 0 }, { IN_FACE, 12, 0 }, { IN_FACE, 16, STEP_FACE },
    { IN_FACE, 13, STEP_NAME }, { IN_HOPE, 14, STEP_WAY },
    { IN_HALL, 17, 0 }, { IN_HALL, 18, 0 }, { IN_HALL, 19, 0 }, { IN_HALL, 20, 0 }, { IN_HALL, 21, 0 }, { IN_HALL, 22, 0 }, { IN_HALL, 23, 0 },
    { IN_KHAIL, 24, STEP_WEAPON }, { IN_JAIRUS, 25, STEP_MAGIC }, { IN_BOTH, 26, STEP_TITLE /* the end */ } };
enum { TELL_COUNCIL = 0, TELL_CHOSEN = 6, TELL_HOPE = 7, TELL_HALL = 8, TELL_JAIRUS = 16, TELL_BOTH = 17 };

static void told_text(const Create *c, char *out, size_t n)
{
    const char *t = game_tale(c->game, TALE + 2 * told[c->page].line);
    if (told[c->page].scene == IN_HOPE) snprintf(out, n, "%s%s%s", t, c->who.name, game_tale(c->game, TALE + 2 * 15));
    else snprintf(out, n, "%s", t);
}

static const char *on_face(const Create *c) { return game_tale(c->game, ON_FACES + (c->at == 0 ? 1 : c->at == 1 ? 0 : 2) * RECORD); }

static void ask_name(const Create *c, char *out, size_t n)
{
    snprintf(out, n, "%s%s%s", said(c, T_WHAT_IS), said(c, person_woman(c->game, &c->who) ? T_HER : T_HIS), said(c, T_NAME));
}

void create_part(const Create *c, Part *p)
{
    if (c->step == STEP_FACE || c->step == STEP_NAME) {
        *p = (Part){ .show = SHOW_COUNCIL, .face = c->who.face };
        if (c->step == STEP_NAME) { ask_name(c, p->text, sizeof p->text); p->under = c->who.name; }
        else if (c->at >= 0) snprintf(p->text, sizeof p->text, "%s", on_face(c));
        return;
    }
    int scene = told[c->page].scene, line = told[c->page].line;
    p->show = scene == IN_KHAIL ? SHOW_KHAIL : scene == IN_JAIRUS ? SHOW_JAIRUS : scene == IN_BOTH ? SHOW_BOTH : scene != IN_HALL ? SHOW_COUNCIL
              : line == 17 ? SHOW_ARRIVE : line == 19 || line == 20 ? SHOW_OFFER : line >= 22 ? SHOW_OATH : SHOW_HALL;
    p->face = scene == IN_FACE || scene == IN_HOPE ? c->who.face : -1;
    p->under = scene == IN_BOTH ? game_tale(c->game, TALE + 2 * 27) : NULL;
    told_text(c, p->text, sizeof p->text);
}

static void tell_page(Create *c, int page)
{
    char t[400];
    c->step = STEP_TOLD;
    c->page = page;
    told_text(c, t, sizeof t);
    int w = tall_wide(&c->pen, t);
    c->left = w / 320 * 3 + w % 320 / 150 + 3; /* CODE.1 0048:1502 */
    if (told[page].scene == IN_BOTH) c->left *= 2;
}

static void go(Create *c, int step)
{
    c->step = step;
    c->at = step == STEP_TITLE || step == STEP_READY || (step == STEP_FACE && c->modern) ? 1 : 0;
    c->line = 0;
    c->pointing = 0;
}

static void roll(Create *c)
{
    c->pool = person_roll(&c->who, c->method, &c->seed);
    memcpy(c->least, c->who.attribute, sizeof c->least);
}

static void sheet(Create *c);
static void modern_story(Create *c);

void create_title(Create *c)
{
    c->titled = c->classic = 1;
    c->modern = 0;
    c->x = c->y = -1;
    go(c, STEP_TITLE);
}

static void next_page(Create *c)
{
    int then = told[c->page].then;
    if (c->modern) { /* the face and the name are asked in the orb, as in Classic; the rest is on the sheet */
        if (c->page == TELL_BOTH) sheet(c);
        else if (then == STEP_FACE || then == STEP_NAME) go(c, then);
        else tell_page(c, c->page + 1);
    } else if (c->page == TELL_BOTH) c->result = CREATE_DONE;
    else if (then) go(c, then);
    else tell_page(c, c->page + 1);
}

static void draw_told(Create *c, Screen *s)
{
    static const int16_t oaths[4][2] = { { 92, 135 }, { 90, 107 }, { 98, 167 }, { 92, 208 } };
    char t[400];
    int line = told[c->page].line;
    told_text(c, t, sizeof t);
    switch (told[c->page].scene) {
    case IN_HALL:
        art(c, s, P_HALL, 0x32, 0x68);
        if (line == 17) {
            art(c, s, P_HANDS, 0x74, 0xAE);
            tall_lines(&c->pen, s, c->game->init[0] + c->game->init[1] * 256 + P_HANDS, 0x6D, 0x7A, 1, 1);
        }
        if (line == 19 || line == 20) art(c, s, P_OFFER, 0x6A, 0x9D);
        if (line >= 22) {
            for (int i = 0; i < 4; i++) art(c, s, P_OATHS + i, oaths[i][0], oaths[i][1]);
            art(c, s, P_OATH, 0x45, 0xBF);
        }
        art(c, s, P_HALL_LOW, 0x8C, 0x68);
        fill(s, 0x68, 0x32 + 0x9D, 0x78, 0x18, 0); /* hands stop at the picture's edge */
        tall_tell(&c->pen, s, t, 1, 0, 0xFA, TALL_W);
        break;
    case IN_KHAIL: case IN_JAIRUS: case IN_BOTH:
        if (told[c->page].scene != IN_JAIRUS) { art(c, s, P_KHAIL_LOW, 0xF2, 0x20); art(c, s, P_KHAIL, 0x2A, 0x20); }
        if (told[c->page].scene != IN_KHAIL) { art(c, s, P_JAIRUS_LOW, 0xF2, 0xD0); art(c, s, P_JAIRUS, 0x2A, 0xD0); }
        if (told[c->page].scene == IN_KHAIL) tall_tell(&c->pen, s, t, 0, 0xA0, 0x2A, 0xA0);
        else if (told[c->page].scene == IN_JAIRUS) tall_tell(&c->pen, s, t, 0, 0, 0x2A, 200);
        else { tall_tell(&c->pen, s, t, 1, 0, 0, TALL_W); tall_tell(&c->pen, s, game_tale(c->game, TALE + 2 * 27), 1, 0, 0x177 - 15, TALL_W); }
        break;
    default:
        council(c, s, told[c->page].scene != IN_ORB);
        tall_tell(&c->pen, s, t, 1, 0, 0x154, TALL_W);
    }
}

/* ---- Classic's choices ---- */

/* Where the mouse chooses: row, column, height and width on 200 lines, and the pointer's picture there. */
typedef struct { int16_t row, col, h, w, look; } Zone;
static const Zone title_zone[] = { { 15, 8, 48, 160, 0 }, { 70, 80, 48, 160, 0 }, { 125, 152, 48, 160, 0 } },
    ready_zone[] = { { 33, 8, 48, 120, 1 }, { 33, 128, 48, 64, 0 }, { 33, 192, 48, 112, 2 } },
    face_zone[] = { { 20, 0, 60, 110, 1 }, { 20, 110, 60, 80, 0 }, { 20, 190, 60, 130, 2 } },
    way_zone[] = { { 73, 0, 8, 320, 0 }, { 98, 0, 8, 320, 0 }, { 123, 0, 8, 320, 0 } },
    points_zone[] = { { 17, 136, 16, 16, 1 }, { 17, 176, 16, 16, 2 }, { 190, 104, 6, 32, 0 }, { 190, 184, 6, 32, 0 } },
    weapon_zone[] = { { 40, 20, 60, 64, 0 }, { 86, 60, 77, 56, 0 }, { 126, 116, 64, 48, 0 }, { 116, 196, 61, 48, 0 } },
    magic_zone[] = { { 18, 76, 61, 48, 0 }, { 10, 156, 64, 48, 0 }, { 37, 204, 77, 64, 0 }, { 97, 236, 60, 64, 0 } };

static int zones(const Create *c, Zone z[4])
{
    const Zone *from = title_zone;
    int n = 3;
    switch (c->step) {
    case STEP_TITLE: break;
    case STEP_READY: from = ready_zone; break;
    case STEP_FACE: from = face_zone; break;
    case STEP_WAY: from = way_zone; break;
    case STEP_POINTS: from = points_zone; n = 4; break;
    case STEP_WEAPON: from = weapon_zone; n = 4; break;
    case STEP_MAGIC: from = magic_zone; n = 4; break;
    default: return 0;
    }
    memcpy(z, from, (size_t)n * sizeof *z);
    if (c->step == STEP_POINTS) z[0].row = z[1].row = (int16_t)((c->line * 35 + 34) / 2);
    return n;
}

static void number(const Create *c, Screen *s, int x, int y, int n)
{
    char t[12];
    snprintf(t, sizeof t, "%d", n);
    tall_letters(&c->pen, s, x, y, t, c->step == STEP_POINTS ? FIRE : GOLD);
}

static int hits(const Person *p) { return 20 + p->attribute[STRENGTH] + p->attribute[ENDURANCE]; }
static int spells(const Person *p) { return 20 + p->attribute[TALENT] + p->attribute[POWER]; }

/* CODE.1 0048:6734 and 5bf7 */
static void draw_points(const Create *c, Screen *s)
{
    for (int i = 0; i < 8 + (c->method != BY_CHANCE); i++) {
        int y = i * 35 + (i > 5 ? 10 : 0) + 0x22, v = i < 6 ? c->who.attribute[i] : i == 6 ? hits(&c->who) : i == 7 ? spells(&c->who) : c->pool;
        tall_letters(&c->pen, s, 0x36, y + 11, label(c, i), FIRE);
        number(c, s, 0xA0, y + 11, v);
        for (int r = 0; r < 32; r++) fill(s, 200, y + r, i < 6 ? v * 4 : (v + 1) / 2, 1, FIRE + (r < 16 ? r : 31 - r));
    }
    if (c->method != BY_CHANCE)
        for (int i = 0; i < 2; i++) draw_image(s, c->game, c->game->init[0] + c->game->init[1] * 256 + P_SIGNS, i, i ? 0xB3 : 0x8B, c->line * 35 + 0x23);
    tall_letters(&c->pen, s, 0x68, 0x17C, label(c, LABEL_KEEP), FIRE);
    tall_letters(&c->pen, s, 0xB8, 0x17C, label(c, LABEL_REDO), FIRE);
}

/* CODE.1 0048:79e7 */
static void draw_ready(Create *c, Screen *s)
{
    Person p;
    person_ready(c->game, c->ready, &p);
    tall_vines(&c->pen, s, 0x32, 0, 18, 40, 1);
    fill(s, 0x88, 0x42, 0x30, 0x60, 0);
    tall_vines(&c->pen, s, 0x32, 0x80, 8, 8, 0);
    tall_lines(&c->pen, s, c->game->art_portrait + p.face, 0x88, 0x42, 2, 0);
    tall_letters(&c->pen, s, 0x19, 0xB7, said(c, T_SHEET_NAME), GOLD);
    tall_letters(&c->pen, s, 0x6E, 0xB7, p.name, GOLD);
    tall_letters(&c->pen, s, 0x19, 0xC6, said(c, T_SHEET_MAGIC), GOLD);
    tall_letters(&c->pen, s, 0x6E, 0xC6, game_tale(c->game, MAGICS + 2 * p.magic), GOLD);
    tall_letters(&c->pen, s, 0x19, 0xD5, said(c, T_SHEET_WEAPON), GOLD);
    tall_letters(&c->pen, s, 0x6E, 0xD5, game_tale(c->game, WEAPONS_AT + 2 * p.weapon), GOLD);
    for (int i = 0; i < 6; i++) {
        tall_letters(&c->pen, s, i > 2 ? 0xB9 : 0x19, 0xF3 + i % 3 * 15, label(c, i), GOLD);
        number(c, s, i > 2 ? 0x118 : 0x78, 0xF3 + i % 3 * 15, p.attribute[i]);
    }
    tall_letters(&c->pen, s, 0x19, 0x12F, label(c, LABEL_HITS), GOLD);
    number(c, s, 0x78, 0x12F, hits(&p));
    tall_letters(&c->pen, s, 0xB9, 0x12F, label(c, LABEL_SPELLS), GOLD);
    number(c, s, 0x118, 0x12F, spells(&p));
}

static void darken(uint8_t palette[768], const uint8_t *from, int first, int n)
{
    for (int i = first * 3; i < (first + n) * 3; i++) palette[i] = (uint8_t)(from[i] / 8);
}

static void draw_classic(Create *c, Screen *s, uint8_t palette[768])
{
    static const int16_t weapon_at[4][2] = { { 0x3C, 0 }, { 0x98, 0x28 }, { 0xE8, 0x60 }, { 0xDE, 0xB0 } },
                         magic_at[4][2] = { { 0x10, 0x38 }, { 0, 0x88 }, { 0x36, 0xB8 }, { 0xAE, 0xD8 } };
    char t[200];
    int teacher = c->step == STEP_WEAPON || c->step == STEP_MAGIC || (c->step == STEP_TOLD && told[c->page].scene >= IN_KHAIL);
    const uint8_t *plain = c->game->palette;
    if (teacher) {
        static const uint8_t dim[3] = { 0x2F, 0x1C, 0 }, lit[3] = { 0x3C, 0x33, 0x1A }; /* CODE.1 DS:114c */
        memcpy(palette, c->game->train_palette, 768);
        for (int i = 0; i < 12; i++) palette[0xE0 * 3 + i] = (uint8_t)((i / 3 == c->at ? lit : dim)[i % 3] * 255 / 63);
    }
    switch (c->step) {
    case STEP_TITLE:
        for (int i = 0; i < 3; i++) {
            const char *name = game_tale(c->game, ON_TITLE + i * RECORD);
            int x = title_zone[i].col, y = title_zone[i].row * 2;
            tall_vines(&c->pen, s, y, x, 6, 20, 1);
            tall_letters(&c->pen, s, x + (160 - tall_wide(&c->pen, name)) / 2, y + 42, name, i == c->at ? GOLD : GREY);
        }
        break;
    case STEP_READY: draw_ready(c, s); break;
    case STEP_TOLD: draw_told(c, s); break;
    case STEP_FACE:
        council(c, s, 1);
        if (c->at >= 0) tall_tell(&c->pen, s, on_face(c), 1, 0, 0x154, TALL_W);
        if (c->modern) for (int i = 0; i < 2; i++) draw_image(s, c->game, c->game->init[0] + c->game->init[1] * 256 + P_POINTER, 1 + i, i ? FACE_MORE : FACE_LESS, FACE_ROW * 2);
        break;
    case STEP_NAME: {
        council(c, s, 1);
        ask_name(c, t, sizeof t);
        tall_letters(&c->pen, s, (TALL_W - tall_wide(&c->pen, t)) / 2, 0x154, t, GOLD);
        tall_letters(&c->pen, s, 0x50, 0x17C, c->who.name, GOLD);
        if (c->blink < 0.5) fill(s, 0x50 + tall_wide(&c->pen, c->who.name), 0x17C, 2, c->pen.big.h, OUTLINE_BLUE);
        break;
    }
    case STEP_WAY: case STEP_POINTS: /* CODE.1 0048:5ea0: the picture grows dark */
        council(c, s, 0);
        memcpy(palette + BRIGHT * 3, plain, 24 * 3);
        darken(palette, plain, 0, 0x40);
        darken(palette, plain, 0x50, 0x90);
        memcpy(palette + BRIGHT * 3, plain, 24 * 3);
        if (c->step == STEP_POINTS) { draw_points(c, s); break; }
        for (int i = 0; i < 3; i++) {
            const char *name = game_tale(c->game, ON_WAYS + i * RECORD);
            tall_letters(&c->pen, s, (TALL_W - tall_wide(&c->pen, name)) / 2, 0x92 + 0x32 * i, name, i == c->at ? FIRE : BRIGHT);
        }
        break;
    case STEP_WEAPON:
        for (int i = 0; i < 4; i++) art(c, s, P_WEAPONS + i, weapon_at[i][0], weapon_at[i][1]);
        if (c->at >= 0) tall_tell(&c->pen, s, game_tale(c->game, ON_WEAPONS + c->at * RECORD), 1, 0, 5, TALL_W);
        break;
    case STEP_MAGIC:
        for (int i = 0; i < 4; i++) art(c, s, P_MAGICS + i, magic_at[i][0], magic_at[i][1]);
        if (c->at >= 0) tall_tell(&c->pen, s, game_tale(c->game, ON_MAGICS + c->at * RECORD), 1, 0, 350, TALL_W);
        break;
    }
    /* The original's pointer goes to what the keys chose. */
    Zone z[4];
    int n = zones(c, z), x = c->x, y = c->y, look = 0;
    if (!n || c->modern) return; /* Modern has the computer's own pointer */
    if (c->at >= 0 && c->at < n) {
        look = z[c->at].look;
        if (c->step == STEP_POINTS) look = 0;
        if (!c->pointing) { x = z[c->at].col + z[c->at].w / 2; y = z[c->at].row * 2 + z[c->at].h; }
    } else if (!c->pointing) return;
    draw_image(s, c->game, c->game->init[0] + c->game->init[1] * 256 + P_POINTER, look, x, y);
}

/* ---- Modern's sheet ---- */

enum { I_FACE, I_NAME, I_MAGIC, I_WEAPON, I_WAY, I_POINTS, I_ROLL = I_POINTS + ATTRIBUTES, I_READY, I_BEGIN, ITEMS };
enum { SHEET_ARROWS = 2, UNDER = 160 };

/* One of the things to click. sub: which choice; for faces and points 0 is less and 1 is more; -1 is the whole. */
static int spot(int item, int sub, int r[4])
{
    int x, y, w, h = 11;
    if (item == I_FACE) { x = sub < 0 ? 20 : sub ? 63 : 9; y = sub < 0 ? 20 : 74; w = sub < 0 ? 48 : 16; h = sub < 0 ? 48 : 16; }
    else if (item == I_NAME) { if (sub > 0) return 0; x = 124; y = 11; w = 180; }
    else if (item == I_MAGIC || item == I_WEAPON) { if (sub < 0 || sub > 3) return 0; x = item == I_MAGIC ? 90 : 182; y = 36 + sub * 11; w = item == I_MAGIC ? 86 : 124; }
    else if (item == I_WAY) { if (sub < 0 || sub > 2) return 0; x = 12; y = 101 + sub * 11; w = 78; }
    else if (item < I_ROLL) { x = sub < 0 ? 96 : sub ? 197 : 184; y = 90 + (item - I_POINTS) * 11; w = sub < 0 ? 86 : 12; }
    else { if (sub > 0) return 0; x = item == I_ROLL ? 12 : item == I_READY ? 106 : 220; y = 180; w = item == I_READY ? 106 : 86; }
    r[0] = x; r[1] = y; r[2] = w; r[3] = h;
    return 1;
}

static int sheet_hit(const Create *c, int *sub)
{
    for (int i = 0; i < ITEMS; i++)
        for (int k = 3; k >= -1; k--) {
            int r[4];
            if (!spot(i, k, r) || (k > 1 && (i == I_FACE || (i >= I_POINTS && i < I_ROLL)))) continue;
            if (c->x < r[0] || c->y < r[1] || c->x >= r[0] + r[2] || c->y >= r[1] + r[3]) continue;
            *sub = k;
            return i;
        }
    return -1;
}

static int spent(const Create *c)
{
    for (int i = 0; i < ATTRIBUTES; i++) if (c->pool > 0 && c->who.attribute[i] < MOST) return 0;
    return 1;
}

static int wide(const Create *c, const char *t) { return c->look ? c->look->wide(c->look->who, t) : hud_text_width(c->hud, t); }

static void words(const Create *c, Screen *s, int x, int y, const char *t, int tint)
{
    if (c->look) c->look->words(c->look->who, x, y, t, tint, 0);
    else hud_text_tint(c->hud, s, x, y, t, tint);
}

/* Numbers in a column end at the same place. */
static void figure(const Create *c, Screen *s, int x, int y, int n, int tint)
{
    char t[16];
    snprintf(t, sizeof t, "%d", n);
    if (c->look) c->look->words(c->look->who, x, y, t, tint, 1);
    else words(c, s, x - wide(c, t), y, t, tint);
}

static void help(const Create *c, const char *out[2])
{
    static const char *const about[ATTRIBUTES][2] = {
        { "Strength: how hard you hit, how much you carry,", "and part of your hit points." },
        { "Agility: how fast you walk, fight and cast.", "" },
        { "Endurance: how long you fight before you tire,", "and part of your hit points." },
        { "Accuracy: how well and how hard you hit", "with arrows and thrown weapons." },
        { "Talent: how many spells you can memorize,", "and part of your spell points." },
        { "Power: how strong your spells are and how long", "they last, and part of your spell points." } };
    static const char *const page[CLASSES] = { "Your first parchment is Flame Arrow.", "Your first parchment is Sight.", "Your first parchment is Freeze.", "Your first parchment is Liquify." };
    static const char *const arms[WEAPONS] = { "You start with a falchion.", "You start with a war axe.", "You start with a spear.", "You start with a bow and a quiver of arrows." };
    static const char *const way[3][2] = { { "Random: every attribute is rolled for you.", "" }, { "Allocate: you share out all points yourself.", "" },
                                           { "Base and pool: low rolls,", "and points to add to them." } };
    out[0] = out[1] = "";
    int i = c->at;
    if (i == I_FACE) out[0] = "Left and right show other faces.";
    else if (i == I_NAME) { out[0] = "Type a name."; out[1] = "Without one, the game picks it."; }
    else if (i == I_MAGIC) { out[0] = "The kind of magic you are trained in."; out[1] = page[c->who.magic]; }
    else if (i == I_WEAPON) { out[0] = "The weapons you are trained in."; out[1] = arms[c->who.weapon]; }
    else if (i == I_WAY && c->method >= 0) { out[0] = way[c->method][0]; out[1] = way[c->method][1]; }
    else if (i == I_WAY) out[0] = "How attributes are made.";
    else if (i >= I_POINTS && i < I_ROLL) { out[0] = about[i - I_POINTS][0]; out[1] = about[i - I_POINTS][1]; }
    else if (i == I_ROLL) out[0] = "Rolls new attributes.";
    else if (i == I_READY) out[0] = "Shows the heroes that came with the game.";
    else if (i == I_BEGIN) out[0] = spent(c) ? "Starts the game." : "There are still points to give out.";
}

static void draw_sheet(Create *c, Screen *s)
{
    Game *g = c->game;
    char t[80];
    int r[4];
    const Person *p = &c->who;
    if (c->look && c->look->bare) memset(s->px, CLEAR, (size_t)s->w * s->h);
    else {
        frame_draw(s, g, 0, 0, 40, 25, 61);
        frame_draw(s, g, 12, 12, 8, 8, 7);
        fill(s, 20, 20, 48, 48, 0);
        draw_image(s, g, SHEET_ARROWS, 7, 9, 74);
        draw_image(s, g, SHEET_ARROWS, 3, 63, 74);
    }
    if (!c->look || !c->look->face(c->look->who, p->face, 20, 20)) tall_lines(&c->pen, s, g->art_portrait + p->face, 20, 20, 1, 0);
    snprintf(t, sizeof t, "%d/%d", p->face + 1, g->face_count);
    words(c, s, 44 - wide(c, t) / 2, 78, t, TINT_GREY);
    words(c, s, 90, 14, "Name", TINT_GREY);
    words(c, s, 126, 14, p->name, TINT_NONE);
    if (c->at == I_NAME && c->blink < 0.5) fill(s, 127 + wide(c, p->name), 13, 2, 8, OUTLINE_BLUE);
    words(c, s, 92, 27, "Magic", TINT_GREY);
    words(c, s, 184, 27, "Weapon", TINT_GREY);
    for (int i = 0; i < 4; i++) {
        spot(I_MAGIC, i, r);
        words(c, s, r[0] + 3, r[1] + 2, game_tale(g, MAGICS + 2 * i), i == p->magic ? TINT_NONE : TINT_GREY);
        spot(I_WEAPON, i, r);
        words(c, s, r[0] + 3, r[1] + 2, game_tale(g, WEAPONS_AT + 2 * i), i == p->weapon ? TINT_NONE : TINT_GREY);
    }
    static const char *const ways[3] = { "Random", "Allocate", "Base and pool" };
    words(c, s, 15, 92, "Attributes", TINT_GREY);
    for (int i = 0; i < 3; i++) { spot(I_WAY, i, r); words(c, s, r[0] + 3, r[1] + 2, ways[i], i == c->method ? TINT_NONE : TINT_GREY); }
    for (int i = 0; i < ATTRIBUTES; i++) {
        spot(I_POINTS + i, -1, r);
        words(c, s, r[0] + 3, r[1] + 2, label(c, i), TINT_NONE);
        figure(c, s, 179, r[1] + 2, p->attribute[i], TINT_NONE);
        if (c->method != BY_POOL && c->method != BY_BOTH) continue;
        spot(I_POINTS + i, 0, r);
        words(c, s, r[0] + 4, r[1] + 2, "-", p->attribute[i] > c->least[i] ? TINT_NONE : TINT_GREY);
        spot(I_POINTS + i, 1, r);
        words(c, s, r[0] + 3, r[1] + 2, "+", c->pool > 0 && p->attribute[i] < MOST ? TINT_NONE : TINT_GREY);
    }
    const char *const total[3] = { label(c, LABEL_HITS), label(c, LABEL_SPELLS), "Points left:" };
    for (int i = 0; i < 2 + (c->method == BY_POOL || c->method == BY_BOTH); i++) {
        words(c, s, 217, 92 + 11 * i, total[i], i == 2 && c->pool ? TINT_RED : TINT_NONE);
        figure(c, s, 306, 92 + 11 * i, i == 0 ? hits(p) : i == 1 ? spells(p) : c->pool, i == 2 && c->pool ? TINT_RED : TINT_NONE);
    }
    const char *note[2];
    help(c, note);
    words(c, s, 15, UNDER, note[0], TINT_GREY);
    words(c, s, 15, UNDER + 9, note[1], TINT_GREY);
    static const char *const does[3] = { "Roll again", "Ready-made heroes", "Begin" };
    for (int i = 0; i < 3; i++) {
        spot(I_ROLL + i, -1, r);
        words(c, s, r[0] + (r[2] - wide(c, does[i])) / 2, r[1] + 1, does[i], i == 2 && !spent(c) ? TINT_GREY : TINT_NONE);
    }
    if (c->at == I_MAGIC) spot(I_MAGIC, p->magic, r);
    else if (c->at == I_WEAPON) spot(I_WEAPON, p->weapon, r);
    else if (c->at == I_WAY) spot(I_WAY, c->method < 0 ? 0 : c->method, r);
    else spot(c->at, -1, r);
    if (c->at == I_FACE) { r[0] -= 1; r[1] -= 1; r[2] += 2; r[3] += 2; }
    if (c->look) c->look->outline(c->look->who, r[0], r[1], r[2], r[3]);
    else frame_outline(s, r[0], r[1], r[2], r[3], OUTLINE_BLUE);
}

/* ---- What the player does ---- */

static void change_face(Create *c, int by) { c->who.face = (uint8_t)((c->who.face + c->game->face_count + by) % c->game->face_count); }

static void change_points(Create *c, int i, int by)
{
    uint8_t *v = &c->who.attribute[i];
    if (c->method != BY_POOL && c->method != BY_BOTH) return;
    if (by > 0 ? *v >= MOST || c->pool <= 0 : *v <= c->least[i]) return;
    *v = (uint8_t)(*v + by);
    c->pool -= by;
}

static void finish(Create *c)
{
    person_name(c->game, &c->who, &c->seed);
    c->result = CREATE_DONE;
}

/* The line at `at`, chosen. */
static void choose(Create *c)
{
    if (c->at < 0) return;
    switch (c->step) {
    case STEP_TITLE:
        if (c->at == 0) c->result = CREATE_RESTORE;
        else if (c->at == 1 && c->titled) modern_story(c);
        else if (c->at == 1) tell_page(c, TELL_COUNCIL);
        else { c->ready = 0; go(c, STEP_READY); }
        break;
    case STEP_READY:
        if (c->at == 1) { person_ready(c->game, c->ready, &c->who); c->result = CREATE_DONE; }
        else c->ready = (c->ready + (c->at ? 1 : c->game->ready_count - 1)) % c->game->ready_count;
        break;
    case STEP_FACE:
        if (c->at == 1) tell_page(c, TELL_CHOSEN);
        else change_face(c, c->at ? 1 : -1);
        break;
    case STEP_WAY:
        c->method = c->at;
        roll(c);
        go(c, STEP_POINTS);
        c->at = c->method == BY_CHANCE ? 2 : 3;
        break;
    case STEP_POINTS:
        if (c->at < 2) change_points(c, c->line, c->at ? 1 : -1);
        else if (c->at == 3) roll(c);
        else if (spent(c)) tell_page(c, TELL_HALL);
        break;
    case STEP_WEAPON: c->who.weapon = (uint8_t)c->at; tell_page(c, TELL_JAIRUS); break;
    case STEP_MAGIC: c->who.magic = (uint8_t)c->at; tell_page(c, TELL_BOTH); break;
    }
}

static void sheet_change(Create *c, int by)
{
    if (c->at == I_FACE) change_face(c, by);
    else if (c->at == I_MAGIC) c->who.magic = (uint8_t)((c->who.magic + CLASSES + by) % CLASSES);
    else if (c->at == I_WEAPON) c->who.weapon = (uint8_t)((c->who.weapon + WEAPONS + by) % WEAPONS);
    else if (c->at == I_WAY) { c->method = c->method < 0 ? 0 : (c->method + 3 + by) % 3; roll(c); }
    else if (c->at >= I_POINTS && c->at < I_ROLL) change_points(c, c->at - I_POINTS, by);
    else if (c->at >= I_ROLL) c->at = I_ROLL + (c->at - I_ROLL + 3 + by) % 3;
}

static void sheet_do(Create *c)
{
    if (c->at == I_ROLL) { if (c->method < 0) c->method = BY_CHANCE; roll(c); }
    else if (c->at == I_READY) {
        person_ready(c->game, c->ready, &c->who);
        c->ready = (c->ready + 1) % c->game->ready_count;
        c->method = -1;
        c->pool = 0;
    } else if (c->at == I_BEGIN) { if (spent(c)) finish(c); }
    else c->at++;
}

static void sheet_key(Create *c, int key)
{
    if (key == KEY_ESCAPE && c->titled) create_title(c);
    else if (key == KEY_ESCAPE) c->result = CREATE_LEFT;
    else if (key == KEY_ENTER) sheet_do(c);
    else if (key == KEY_UP || key == KEY_BEFORE) c->at = (c->at + ITEMS - 1) % ITEMS;
    else if (key == KEY_DOWN || key == KEY_NEXT) c->at = (c->at + 1) % ITEMS;
    else if (c->at == I_NAME) return;
    else if (key == KEY_LEFT || key == '-') sheet_change(c, -1);
    else if (key == KEY_RIGHT || key == '+' || key == '=') sheet_change(c, 1);
}

void create_key(Create *c, int key)
{
    c->blink = 0;
    if (c->step == STEP_NAME || (c->step == STEP_SHEET && c->at == I_NAME)) {
        size_t n = strlen(c->who.name);
        if (key == KEY_BACK && n) c->who.name[n - 1] = 0;
    }
    if (c->step == STEP_SHEET) { sheet_key(c, key); return; }
    c->pointing = 0;
    if (c->step == STEP_TOLD) { /* Escape goes to the next choice */
        do next_page(c); while (key == KEY_ESCAPE && c->step == STEP_TOLD && !c->result);
        return;
    }
    if (c->step == STEP_NAME) {
        if (key == KEY_ENTER) { person_name(c->game, &c->who, &c->seed); tell_page(c, TELL_HOPE); }
        else if (key == KEY_ESCAPE && c->modern) go(c, STEP_FACE);
        return;
    }
    if (key == KEY_ESCAPE) {
        if (c->step == STEP_TITLE || (c->modern && !c->titled)) c->result = CREATE_LEFT;
        else if (c->modern) create_title(c);
        else if (c->step == STEP_READY || c->step == STEP_FACE) go(c, STEP_TITLE);
        else if (c->step == STEP_POINTS) go(c, STEP_WAY);
        return;
    }
    if (c->step == STEP_FACE && c->modern) c->at = 1; /* wherever the mouse is, Enter takes the face that shows */
    if (key == KEY_ENTER) { choose(c); return; }
    int less = key == KEY_LEFT || key == KEY_UP, more = key == KEY_RIGHT || key == KEY_DOWN;
    switch (c->step) {
    case STEP_TITLE:
        if (key == 'r' || key == 'c' || key == 's') { c->at = key == 'r' ? 0 : key == 'c' ? 1 : 2; choose(c); return; }
        break;
    case STEP_READY: case STEP_FACE: {
        int was = c->at;
        if (key == 'r' && c->step == STEP_FACE) { c->who.face = (uint8_t)chance(&c->seed, c->game->face_count); return; }
        if (key != KEY_LEFT && key != KEY_RIGHT) return;
        c->at = key == KEY_LEFT ? 0 : 2;
        choose(c);
        c->at = c->step == STEP_READY ? 1 : was;
        return;
    }
    case STEP_WAY:
        if (key == 'r' || key == 'a' || key == 'b') { c->at = key == 'r' ? 0 : key == 'a' ? 1 : 2; choose(c); return; }
        break;
    case STEP_POINTS: /* CODE.1 0048:64b5 */
        if (key == 'k' || key == 'r') { c->at = key == 'k' ? 2 : 3; choose(c); }
        else if (c->method == BY_CHANCE) return;
        else if (key == KEY_UP || key == KEY_DOWN) {
            c->at = 0;
            if (key == KEY_UP && c->line > 0) c->line--;
            if (key == KEY_DOWN && c->line < ATTRIBUTES - 1) c->line++;
        } else if (less || key == '-') change_points(c, c->line, -1);
        else if (more || key == '+' || key == '=') change_points(c, c->line, 1);
        return;
    }
    int most = c->step == STEP_TITLE || c->step == STEP_WAY ? 2 : 3;
    if (less) c->at = c->at > 0 ? c->at - 1 : 0;
    if (more) c->at = c->at < 0 ? 0 : c->at < most ? c->at + 1 : most;
}

void create_type(Create *c, const char *text)
{
    if (c->fresh) return;
    int sheet = c->step == STEP_SHEET;
    if (sheet && isalpha((unsigned char)*text)) c->at = I_NAME; /* wherever the mouse is */
    if (c->step != STEP_NAME && !(sheet && c->at == I_NAME)) return;
    for (; *text; text++) {
        size_t n = strlen(c->who.name);
        if (*text < ' ' || *text > '~' || strchr("*@%^!\\", *text) || (*text == ' ' && !n) || n + 1 >= sizeof c->who.name) continue; /* those mean something in what people say */
        c->who.name[n] = *text;
        c->who.name[n + 1] = 0;
        if (sheet ? wide(c, c->who.name) > 172 : tall_wide(&c->pen, c->who.name) >= 0xA5 || (c->modern && wide(c, c->who.name) > 172)) c->who.name[n] = 0;
    }
}

void create_mouse(Create *c, int x, int y)
{
    int sub, first = c->x < 0; /* where the mouse happened to be */
    c->x = x;
    c->y = y;
    if (c->step == STEP_SHEET && first) return;
    if (c->step == STEP_SHEET) { int i = sheet_hit(c, &sub); if (i >= 0 && i != I_NAME) c->at = i; return; }
    Zone z[4];
    int n = zones(c, z);
    c->pointing = 1;
    c->at = -1;
    for (int i = 0; i < n; i++)
        if (y >= z[i].row * 2 && y < (z[i].row + z[i].h) * 2 && x >= z[i].col && x < z[i].col + z[i].w &&
            !(c->step == STEP_POINTS && c->method == BY_CHANCE && i < 2)) c->at = i;
}

void create_click(Create *c, int right)
{
    if (c->step == STEP_SHEET) {
        int sub = -1, i = right ? -1 : sheet_hit(c, &sub);
        if (i < 0) return;
        c->at = i;
        if (i == I_FACE) change_face(c, sub == 0 ? -1 : 1);
        else if (i == I_MAGIC) c->who.magic = (uint8_t)sub;
        else if (i == I_WEAPON) c->who.weapon = (uint8_t)sub;
        else if (i == I_WAY) { c->method = sub; roll(c); }
        else if (i >= I_POINTS && i < I_ROLL) { if (sub >= 0) change_points(c, i - I_POINTS, sub ? 1 : -1); }
        else if (i >= I_ROLL) sheet_do(c);
        return;
    }
    if (c->step == STEP_TOLD) { create_key(c, right ? KEY_ESCAPE : KEY_ENTER); c->pointing = 1; return; }
    if (right) return;
    if (c->step == STEP_POINTS && c->at < 0 && c->method != BY_CHANCE) { /* the row clicked on */
        int row = (c->y - 0x22) / 35;
        if (c->y >= 0x22 && row < ATTRIBUTES) c->line = row;
        return;
    }
    choose(c);
    c->pointing = 1;
}

void create_tick(Create *c, double dt)
{
    c->fresh = 0;
    if ((c->blink += dt) >= 1) c->blink = 0;
    if (c->step == STEP_TOLD && (c->left -= dt) <= 0) next_page(c);
}

int create_telling(const Create *c) { return c->modern && c->step == STEP_TOLD ? c->page + 1 : 0; }

int create_height(const Create *c) { return c->classic ? TALL_H : SHEET_H; }

void create_draw(Create *c, Screen *s, uint8_t palette[768])
{
    memcpy(palette, c->game->palette, 768);
    memset(s->px, 0, (size_t)s->w * s->h);
    if (c->classic) draw_classic(c, s, palette);
    else draw_sheet(c, s);
}

/* Modern's one sheet */
static void sheet(Create *c)
{
    c->classic = c->modern = 0;
    c->fresh = 1;
    c->x = c->y = -1;
    c->pointing = 0;
    c->step = STEP_SHEET;
    c->at = I_MAGIC; /* the face and the name are there already, and can still be changed */
}

/* Modern: the original's story with the face and the name asked in the orb, and then the sheet for the rest. */
static void modern_story(Create *c)
{
    memset(&c->who, 0, sizeof c->who);
    c->who.face = (uint8_t)chance(&c->seed, c->game->face_count);
    c->who.magic = SORCERY;
    c->method = BY_BOTH;
    roll(c);
    c->classic = c->modern = 1;
    tell_page(c, TELL_COUNCIL);
}

int create_open(Create *c, Game *g, const Hud *hud, int classic, uint32_t seed)
{
    memset(c, 0, sizeof *c);
    c->game = g;
    c->hud = hud;
    c->classic = classic;
    c->seed = seed;
    c->x = c->y = -1;
    if (tall_open(&c->pen, g, 0)) return -1;
    if (classic) { go(c, STEP_TITLE); return 0; }
    modern_story(c);
    return 0;
}

void create_close(Create *c) { tall_close(&c->pen); }
