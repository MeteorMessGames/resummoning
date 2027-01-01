#include "ogsave.h"
#include "rules.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The file is a text header, the save's name, then pieces of the original's memory: every level the hero has
 * left, the level they are on, the hero, and the items. CODE.2 1f74:0601. Addresses below are the original's. */
enum { NAME_AT = 0x100, COUNT_AT = 0x132, LEVELS_AT = 0x134,
       NOW = 0x1832, LEVEL = 0x2347, HERO = 0x6D29, HERO_END = 0x704F, OG_ITEMS = 2000,
       NOW_SIZE = HERO - NOW, LEVEL_SIZE = HERO - LEVEL, HERO_SIZE = HERO_END - HERO, FILE_MAX = 1 << 20 };
enum { SELF = 0x2325, CREATURE = 0x22, SQUARES = 0x306E, SQUARE_COUNT = 647, FALLING = 0x2131, VARS = 0x1863, KINDS = 0x18C9, HOME = 0x20F1 };
/* What an entry in the creature list is. */
enum { IS_CREATURE = 2, IS_FLYING, IS_BOULDER, IS_PILLAR, IS_LADDER, IS_SIGN, IS_WALL };

typedef struct {
    uint8_t *data;
    size_t size;
    const uint8_t *level[LEVELS_MAX]; /* from LEVEL on, or NULL when never visited */
    const uint8_t *now, *hero, *items;
} File;

static int u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static int s16(const uint8_t *p) { return (int16_t)u16(p); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) | (uint32_t)u16(p + 2) << 16; }

/* Where an address of the original's is in the file. */
static const uint8_t *mem(const File *f, int at) { return at < HERO ? f->now + (at - NOW) : f->hero + (at - HERO); }

static FILE *open_slot(const char *folder, int slot)
{
    static const char *const form[] = { "%s/SAVES/D2%02d.SAV", "%s/saves/d2%02d.sav", "%s/SAVES/d2%02d.sav", "%s/saves/D2%02d.SAV" };
    char path[1300];
    for (size_t i = 0; i < sizeof form / sizeof *form; i++) {
        if (snprintf(path, sizeof path, form[i], folder, slot) >= (int)sizeof path) return NULL;
        FILE *f = fopen(path, "rb");
        if (f) return f;
    }
    return NULL;
}

static int file_read(File *s, const char *folder, int slot)
{
    memset(s, 0, sizeof *s);
    FILE *f = open_slot(folder, slot);
    if (!f) return -1;
    s->data = malloc(FILE_MAX);
    if (s->data) s->size = fread(s->data, 1, FILE_MAX, f);
    fclose(f);
    size_t at = LEVELS_AT;
    if (!s->data || s->size < at || memcmp(s->data, "The Summoning", 13)) goto bad;
    for (;;) {
        if (at + 2 > s->size) goto bad;
        int no = u16(s->data + at);
        at += 2;
        if (no == 0xFFFF) break;
        if (no >= LEVELS_MAX || at + 4 + LEVEL_SIZE > s->size || u32(s->data + at) != LEVEL_SIZE) goto bad;
        s->level[no] = s->data + at + 4;
        at += 4 + LEVEL_SIZE;
    }
    if (s->size != at + NOW_SIZE + HERO_SIZE + OG_ITEMS * 5) goto bad;
    s->now = s->data + at;
    s->hero = s->now + NOW_SIZE;
    s->items = s->hero + HERO_SIZE;
    int no = *mem(s, 0x3F98);
    if (no >= LEVELS_MAX) goto bad;
    s->level[no] = mem(s, LEVEL); /* newer than the copy from the last time they left it */
    return 0;
bad:
    free(s->data);
    s->data = NULL;
    return -1;
}

/* It counts up every 109 clock ticks. */
static double seconds(const File *f) { return u32(mem(f, 0x183E)) * 1090.0 / CLOCK_RATE; }

int og_list(const char *folder, OgSave *out, int max)
{
    int n = 0;
    for (int slot = OG_SLOTS - 1; slot >= 0 && n < max; slot--) {
        File f;
        if (file_read(&f, folder, slot)) continue;
        OgSave *s = &out[n++];
        *s = (OgSave){ .slot = slot, .level = *mem(&f, 0x3F98), .played = seconds(&f) };
        memcpy(s->name, f.data + NAME_AT, OG_NAME - 1);
        for (char *c = s->name; *c; c++) if (*c < 32 || *c > 126) *c = '?';
        snprintf(s->hero, sizeof s->hero, "%.*s", HERO_NAME - 1, (const char *)mem(&f, HERO));
        s->face = u16(mem(&f, 0x6FCB));
        if (s->face >= 90) s->face = -1;
        free(f.data);
    }
    return n;
}

/* ---- Items ---- */

typedef struct { World *w; const File *f; int16_t to[OG_ITEMS]; } Import; /* to: their number here, once taken over */

static int16_t take_list(Import *m, int item, int depth);

/* One item and what is in it, or -1. A damaged list cannot give the same item twice. */
static int16_t take_item(Import *m, int item, int depth)
{
    if (item < 0 || item >= OG_ITEMS || m->to[item] >= 0 || depth > 8) return -1;
    const uint8_t *p = m->f->items + item * 5;
    if (p[0] == 0xFF || !p[0]) return -1;
    int16_t it = (int16_t)rules_new_item(m->w, p[0]);
    if (it < 0) return -1;
    m->to[item] = it;
    if (!object_info(m->w->game, p[0])[OB_HOLDS]) m->w->item[it].charges = (uint16_t)u16(p + 1);
    else m->w->item[it].inside = take_list(m, s16(p + 1), depth + 1);
    return it;
}

static int16_t take_list(Import *m, int item, int depth)
{
    int16_t first = -1, *end = &first;
    while (item >= 0 && item < OG_ITEMS) {
        int16_t it = take_item(m, item, depth);
        if (it < 0) break;
        *end = it;
        end = &m->w->item[it].next;
        item = s16(m->f->items + item * 5 + 3);
    }
    return first;
}

static void free_list(World *w, int16_t *list)
{
    for (int i = *list; i >= 0;) { int next = w->item[i].next; rules_free_item(w, i); i = next; }
    *list = -1;
}

/* ---- Levels ---- */

static void clear_level(World *w, int no)
{
    Level *lv = w->levels[no];
    Fight *f = &w->fight;
    int kept = 0;
    for (int i = 0; i < LEVEL_MAX * LEVEL_MAX; i++) {
        free_list(w, &lv->sq[i / LEVEL_MAX][i % LEVEL_MAX].items);
        lv->sq[i / LEVEL_MAX][i % LEVEL_MAX] = (Square){ 0, 0, -1 };
    }
    for (int i = 0; i < f->count; i++) {
        if (f->c[i].level == no) free_list(w, &f->c[i].items);
        else f->c[kept++] = f->c[i];
    }
    memset(&f->c[kept], 0, sizeof f->c[0] * (size_t)(f->count - kept));
    f->count = kept;
    lv->thing_count = 0;
    kept = 0;
    for (int i = 0; i < w->rock_count; i++) if (w->rock[i].level != no) w->rock[kept++] = w->rock[i];
    w->rock_count = kept;
}

static int inside(const Level *lv, int r, int c) { return r >= 0 && c >= 0 && r < lv->h && c < lv->w; }

static void take_creature(Import *m, int no, const uint8_t *p)
{
    World *w = m->w;
    Fight *f = &w->fight;
    if (f->count >= CREATURES_MAX || p[0x18] >= w->game->npc_count) return;
    const uint8_t *r = creature_info(w, p[0x18]);
    Creature *c = &f->c[f->count];
    *c = (Creature){ .x = (int16_t)s16(p), .y = (int16_t)s16(p + 2), .hp = (int16_t)s16(p + 0x1E), .live = 1, .level = (uint8_t)no,
                     .id = p[0x18], .frame = p[0x16], .dir = p[0x17], .timer = p[0x19] };
    int row, col;
    creature_square(c, &row, &col);
    if (!inside(w->levels[no], row, col)) return;
    f->count++;
    /* It does not say how healthy they were at first. */
    c->hp_max = c->hp > 0 ? c->hp : 1;
    c->wait = (int16_t)(1 + rules_roll(w) % (r[11] + 1u));
    c->flags = (uint8_t)((p[0x12] & 0x20 ? C_HOSTILE : 0) | (p[0x12] & 0x40 ? C_POISONED : 0));
    c->items = take_list(m, s16(p + 8), 0);
}

static void take_rock(World *w, int no, const uint8_t *p)
{
    int row, col;
    if (w->rock_count >= ROCKS_MAX) return;
    Rock r = { .x = (int16_t)s16(p), .y = (int16_t)s16(p + 2), .live = 1, .level = (uint8_t)no, .kind = p[10] == IS_PILLAR ? PILLAR : BOULDER,
               .dir = p[0x17] & 3, .row = p[0x1D], .col = p[0x1C], .on_row = p[0x20], .on_col = p[0x21], .beam = p[0xB] != 0 };
    rock_square(&r, &row, &col);
    if (!inside(w->levels[no], row, col)) return;
    if (r.kind == BOULDER) { r.state = p[0x18] > ROLL_ON ? REST : p[0x18]; r.frame = p[0x16] % 10; }
    if (r.on_row != 0xFF && !inside(w->levels[no], r.on_row, r.on_col)) r.on_row = r.on_col = 0xFF;
    w->rock[w->rock_count++] = r;
}

static int take_level(Import *m, int no)
{
    World *w = m->w;
    const uint8_t *from = m->f->level[no];
#define AT(address) (from + ((address) - LEVEL))
    Level *lv = w->levels[no];
    if (*AT(0x5F99) != lv->h || *AT(0x5F9A) != lv->w) return -1;
    clear_level(w, no);
    for (int r = 0; r < LEVEL_MAX; r++)
        for (int c = 0; c < LEVEL_MAX; c++) {
            if (r < lv->h && c < lv->w) lv->tile[r][c] = *AT(0x3F99 + r * 64 + c);
            lv->known[r][c] = *AT(0x4F99 + r * 64 + c) >> 7;
        }
    /* The original's tables have this much room. */
    int plates = *AT(0x5FDB), gates = *AT(0x6153), links = *AT(0x6361);
    if (plates > 75 || gates > 75 || links > 100) return -1;
    lv->plate_count = plates;
    lv->gate_count = gates;
    lv->link_count = links;
    for (int i = 0; i < plates; i++) {
        const uint8_t *p = AT(0x5FDC + i * 5);
        lv->plates[i] = (Plate){ p[2], { p[3], p[4] }, s16(p) };
    }
    for (int i = 0; i < gates; i++) {
        const uint8_t *p = AT(0x6154 + i * 7);
        lv->gates[i] = (Gate){ (uint8_t)(s16(p) >> 5), (uint8_t)(s16(p + 2) >> 5), p[4] };
        if (!inside(lv, lv->gates[i].row, lv->gates[i].col)) return -1;
    }
    for (int i = 0; i < links; i++) memcpy(lv->links[i].b, AT(0x6362 + i * 5), 5);
    for (int i = 0; i < SQUARE_COUNT; i++) {
        const uint8_t *p = AT(SQUARES + i * 6);
        if (!(p[2] & 1)) continue;
        if (!inside(lv, p[0], p[1])) return -1;
        Square *s = &lv->sq[p[0]][p[1]];
        s->flags = p[2] & 0x7E;
        s->value = p[5];
        if ((s->flags & SQ_LINK && s->value >= links) || (s->flags & SQ_PLATE && s->value >= plates) || (s->flags & SQ_GATE && s->value >= gates)) return -1;
        s->items = take_list(m, s16(p + 3), 0);
    }
    int count = *AT(0x306D);
    for (int i = 0; i < count - 1 && i < 99; i++) {
        const uint8_t *p = AT(LEVEL + i * CREATURE);
        int row = (s16(p) + 16) >> 5, col = (s16(p + 2) + 24) >> 5;
        if (p[10] == IS_CREATURE) take_creature(m, no, p);
        else if (p[10] == IS_BOULDER || p[10] == IS_PILLAR) take_rock(w, no, p);
        else if ((p[10] == IS_SIGN || p[10] == IS_LADDER) && inside(lv, row, col)) {
            lv->sq[row][col].flags |= SQ_THING;
            lv->things[lv->thing_count++] = (Thing){ (uint8_t)row, (uint8_t)col, p[10] == IS_SIGN ? THING_SIGN : THING_LADDER, p[10] == IS_SIGN ? p[0x18] : 0 };
        } else if (p[10] == IS_WALL) {
            row = (s16(p) + 10) >> 5;
            col = (s16(p + 2) + 28) >> 5;
            for (int k = 0; k < BLOCKS_MAX && inside(lv, row, col); k++) {
                if (w->magic.block[k].live) continue;
                w->magic.block[k] = (Block){ 1, (uint8_t)no, (uint8_t)row, (uint8_t)col, p[0x16] > 2 ? 2 : p[0x16], (int16_t)s16(p + 0x1E) };
                break;
            }
        }
    }
    return 0;
}

/* Things in the air come down where they are. Spells in the air are gone. */
static void land(Import *m)
{
    World *w = m->w;
    int count = *mem(m->f, 0x306D);
    for (int i = 1; i < count && i < 100; i++) {
        const uint8_t *p = mem(m->f, SELF + i * CREATURE);
        int row = (s16(p) + 10) >> 5, col = (s16(p + 2) + 20) >> 5;
        if (p[10] != IS_FLYING || !(p[0x1E] & 1)) continue;
        int it = take_item(m, s16(p + 0x1C), 0);
        if (it < 0) continue;
        if (!level_walkable(world_level(w), row, col)) { row = w->row; col = w->col; }
        rules_put_item(w, w->no, row, col, it);
    }
    /* Things on their way down to a level nobody has been to since. */
    for (int i = 0; i < 100; i++) {
        const uint8_t *p = mem(m->f, FALLING + i * 5);
        if (s16(p) < 0 || p[2] >= w->count || !inside(w->levels[p[2]], p[3], p[4])) continue;
        int it = take_item(m, s16(p), 0);
        if (it >= 0) rules_put_item(w, p[2], p[3], p[4], it);
    }
}

/* ---- The hero ---- */

/* For what has no place of its own: a free shelf, or the floor. */
static void put_away(World *w, int it)
{
    if (it < 0) return;
    int slot = rules_free_slot(w);
    if (slot >= 0) w->pack[slot] = (int16_t)it;
    else rules_put_item(w, w->no, w->row, w->col, it);
}

static void take_pack(Import *m)
{
    enum { SLOTS = 0x6FD3, OG_RIGHT = 0x16, OG_LEFT = 0x17, OG_FIGURE = 0x14, OPENED = 0x1C };
    World *w = m->w;
    int spare[8], spares = 0;
    memset(w->pack, -1, sizeof w->pack);
    for (int i = 0; i < OPENED; i++) {
        int it = take_item(m, s16(mem(m->f, SLOTS + i * 2)), 0);
        if (it < 0) continue;
        int kind = object_info(w->game, w->item[it].type)[OB_KIND] & 0x3F;
        int slot = i < OG_FIGURE ? i : i == OG_RIGHT ? SLOT_RIGHT : i == OG_LEFT ? SLOT_LEFT : kind < 6 ? SLOT_HEAD + kind : -1;
        if (slot >= 0 && w->pack[slot] < 0) w->pack[slot] = (int16_t)it;
        else spare[spares++] = it;
    }
    /* While a container in the left hand is open, what is in it has slots of its own. */
    int open = *mem(m->f, 0x7025) ? *mem(m->f, 0x7023) : 0, box = w->pack[SLOT_LEFT];
    int16_t *end = box >= 0 && open ? &w->item[box].inside : NULL;
    while (end && *end >= 0) end = &w->item[*end].next;
    for (int i = 0; i < open && OPENED + i < 40; i++) {
        int it = take_item(m, s16(mem(m->f, SLOTS + (OPENED + i) * 2)), 0);
        if (it < 0) continue;
        if (end) { *end = (int16_t)it; end = &w->item[it].next; }
        else put_away(w, it);
    }
    for (int i = 0; i < spares && i < 8; i++) put_away(w, spare[i]);
    put_away(w, take_item(m, s16(mem(m->f, 0x1836)), 0)); /* what the pointer holds */
}

static void take_hero(Import *m)
{
    const File *f = m->f;
    World *w = m->w;
    Magic *g = &w->magic;
    Fight *t = &w->fight;
    g->health = s16(mem(f, 0x6D78));
    g->health_max = s16(mem(f, 0x6D7A));
    g->points = s16(mem(f, 0x6D7C));
    g->points_max = s16(mem(f, 0x6D7E));
    g->exp = (int32_t)u32(mem(f, 0x6D70));
    t->goal = (int32_t)u32(mem(f, 0x6D74));
    t->level = *mem(f, 0x6D4F) + 1; /* it counts from 0 */
    for (int i = 0; i < ATTRIBUTES; i++) g->attribute[i] = (int8_t)*mem(f, 0x6D82 + i);
    g->attribute[AGILITY] = (int8_t)(g->attribute[AGILITY] - (int8_t)*mem(f, 0x6D8F)); /* what the load does is worked out here */
    for (int i = 0; i < TIMERS; i++) g->timer[i] = *mem(f, 0x1842 + i);
    for (int i = 0; i < CLASSES; i++) {
        int arms = *mem(f, 0x6D4B + i) - (g->timer[T_WEAPONS] != 0); /* the spell is added in the rules */
        g->skill[i] = *mem(f, 0x6D47 + i);
        g->practice[i] = (uint16_t)u16(mem(f, 0x6D50 + i * 2));
        g->practice_goal[i] = (uint16_t)u16(mem(f, 0x6D58 + i * 2));
        g->chosen[i] = *mem(f, 0x6FC5 + i) % 10;
        t->skill[i] = (uint8_t)(arms < 0 ? 0 : arms);
        t->practice[i] = (uint16_t)u16(mem(f, 0x6D60 + i * 2));
        t->practice_goal[i] = (uint16_t)u16(mem(f, 0x6D68 + i * 2));
    }
    for (int i = 0; i < SPELLS; i++) {
        g->ready[i] = *mem(f, 0x6D95 + i * 14);
        if (g->ready[i] && i < 36) g->known[i] = 1;
    }
    for (int i = 0; i < HANDS; i++) g->hands[i] = *mem(f, 0x7043 + i) != 0;
    g->rest = *mem(f, 0x1850) & 3;
    int poison = u16(mem(f, 0x6FC9));
    t->poisoned = (uint8_t)(poison > 255 ? 255 : poison);
    t->tired = *mem(f, 0x6D90);
    t->strain = *mem(f, 0x6D94);
    t->saved = (*mem(f, 0x6FD1) & 0x80) != 0;
    t->rust = (uint16_t)u16(mem(f, 0x703F));
    for (int i = 0; i < OG_ITEMS; i++) { /* these weapons keep their spells apart, once there is one */
        int k = m->f->items[i * 5] - 114;
        if (k >= 0 && k < 10) t->charge[k] = (uint8_t)u16(mem(f, 0x20F4 + k * 2));
    }
}

/* What was said and done. */
static void take_story(Import *m)
{
    Story *s = &m->w->story;
    memcpy(s->var, mem(m->f, VARS), sizeof s->var);
    memcpy(s->home, mem(m->f, HOME), sizeof s->home);
    for (int i = 0; i < STORY_KINDS && i < m->w->game->npc_count; i++) {
        const uint8_t *k = mem(m->f, KINDS + i * 16), *was = creature_info(m->w, i);
        s->npc[i] = (uint8_t)((k[14] & (NPC_MET | NPC_DEAD)) | ((was[14] & 8) && !(k[14] & 8) ? NPC_SILENT : 0));
        if (k[1] != was[1]) s->face[i] = k[1];
    }
    snprintf(s->name, sizeof s->name, "%.*s", HERO_NAME - 1, (const char *)mem(m->f, HERO));
    int face = u16(mem(m->f, 0x6FCB)), second = u16(mem(m->f, 0x6FCD)), twin = u16(mem(m->f, 0x6FCF)), about = u16(mem(m->f, 0x6FD1)), faces = m->w->game->face_count;
    if (face >= faces || second >= faces || twin >= faces) return;
    s->made = 1;
    s->portrait = (uint8_t)face;
    s->second = (uint8_t)second;
    s->twin = (uint8_t)twin;
    s->turned = about & 1;
    s->woman = (about & 2) != 0;
    memcpy(s->hair, mem(m->f, 0x7037), sizeof s->hair);
}

/* The original does not keep which parchments were read, only the signs. */
static void read_pages(World *w, int16_t list)
{
    for (int i = list; i >= 0; i = w->item[i].next) { magic_read(w, i); read_pages(w, w->item[i].inside); }
}

int og_load(World *w, const char *folder, int slot)
{
    File f;
    if (file_read(&f, folder, slot)) return -1;
    World *n = malloc(sizeof *n);
    Import m = { .w = n, .f = &f };
    memset(m.to, -1, sizeof m.to);
    int ok = n && world_open(n, w->game) == 0; /* levels never visited are as new */
    if (!ok) { free(n); free(f.data); return -1; }
    int no = *mem(&f, 0x3F98), row = *mem(&f, 0x7026), col = *mem(&f, 0x7027);
    n->seed = 2166136261u;
    for (size_t i = 0; i < f.size; i++) n->seed = (n->seed ^ f.data[i]) * 16777619u;
    for (int i = 0; i < LEVELS_MAX && ok; i++)
        if (f.level[i]) ok = i < n->count && take_level(&m, i) == 0;
    ok = ok && inside(n->levels[no], row, col) && s16(mem(&f, 0x6D78)) > 0;
    if (!ok) { world_close(n); free(n); free(f.data); return -1; }
    n->no = no;
    n->row = row;
    n->col = col;
    n->hx = s16(mem(&f, SELF));
    n->hy = s16(mem(&f, SELF + 2));
    n->facing = (*mem(&f, SELF + 0x17) - 1) & 7; /* the original counts from straight up */
    n->played = seconds(&f);
    take_hero(&m);
    take_pack(&m);
    land(&m);
    for (int i = 0; i < PACK_MAX; i++) if (n->pack[i] >= 0) { magic_read(n, n->pack[i]); read_pages(n, n->item[n->pack[i]].inside); }
    take_story(&m);
    gear_loaded(n);
    n->say[0] = 0;
    n->small_pack = w->small_pack;
    n->moved = 2;
    n->dirty = 1;
    free(f.data);
    world_close(w);
    *w = *n;
    free(n);
    return 0;
}
