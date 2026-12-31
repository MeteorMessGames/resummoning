#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *slurp(const char *folder, const char *name, size_t *n)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    long len = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    uint8_t *d = len > 0 ? malloc((size_t)len) : NULL;
    rewind(f);
    if (d && fread(d, 1, (size_t)len, f) != (size_t)len) { free(d); d = NULL; }
    fclose(f);
    *n = d ? (size_t)len : 0;
    return d;
}

static int word(const uint8_t *p, int i) { return p[2 * i] | p[2 * i + 1] << 8; }

const char *game_open(Game *g, const char *folder)
{
    memset(g, 0, sizeof *g);
    char path[1200];
    size_t n;
    snprintf(path, sizeof path, "%s/RESOURCE", folder);
    if (archive_open(&g->res, path)) { game_close(g); return "RESOURCE is missing or damaged."; }
    snprintf(path, sizeof path, "%s/LEVELS", folder);
    if (archive_open(&g->levels, path)) { game_close(g); return "LEVELS is missing or damaged."; }
    snprintf(path, sizeof path, "%s/TEXT", folder);
    if (archive_open(&g->text, path)) { game_close(g); return "TEXT is missing or damaged."; }
    uint8_t *c = slurp(folder, "COLORS", &n);
    if (!c || n < 769) { free(c); game_close(g); return "COLORS is missing or damaged."; }
    for (int i = 0; i < 768; i++) g->palette[i] = (uint8_t)((c[1 + i] & 63) * 255 / 63);
    free(c);
    g->init = slurp(folder, "INIT", &g->init_len);
    if (!g->init || g->init_len != 3210) { game_close(g); return "INIT is missing, or is not from version 1.2."; }
    g->art_hero = word(g->init, 9);
    g->art_tiles = word(g->init, 11);
    g->art_npc = word(g->init, 12);
    g->art_decor = word(g->init, 13);
    g->art_icon = word(g->init, 3);
    g->art_floor_item = word(g->init, 5);
    g->art_worn = word(g->init, 4);
    g->art_portrait = word(g->init, 6);
    g->art_page = word(g->init, 8);
    g->art_missile = word(g->init, 10) + 0x2E;
    g->start_level = g->init[g->init_len - 4];
    g->start_row = g->init[g->init_len - 3];
    g->start_col = g->init[g->init_len - 2];
    memcpy(g->edge, g->init + g->init_len - 24, 20);
    for (int i = 0; i < 16; i++) g->walls.dir[i / 2][i % 2] = (int8_t)g->init[g->init_len - 51 + i];
    /* Tables inside the game program: DS starts 0x22260 into the load image. */
    enum { DS = 0x3400 + 0x22260 };
    uint8_t *code = slurp(folder, "CODE.2", &n);
    if (!code || n != 159374) { free(code); game_close(g); return "CODE.2 is missing, or is not from version 1.2."; }
    memcpy(g->walls.swap, code + DS + 0x578, sizeof g->walls.swap);
    memcpy(g->walls.rule, code + DS + 0x5a5, sizeof g->walls.rule);
    memcpy(g->walls.over, code + DS + 0x659, sizeof g->walls.over);
    memcpy(g->page, code + DS + 0x82e, sizeof g->page);
    memcpy(g->brew, code + DS + 0x758, 12);
    for (int i = 0; i < 12; i++) g->joins[i] = word(code + DS + 0xace, i);
    memcpy(g->body, code + DS + 0x78a, sizeof g->body);
    free(code);
    g->objects = slurp(folder, "OBJECTS", &n);
    g->object_count = g->objects && n >= 19 ? word(g->objects, 0) : 0;
    if (g->object_count < 2 || g->object_count > 256 || n < 4 + 15 * (size_t)g->object_count) { game_close(g); return "OBJECTS is missing or damaged."; }
    g->object_text = word(g->objects, 1);
    g->cache = calloc(g->res.count, sizeof *g->cache);
    g->cached = calloc(g->res.count, 1);
    if (!g->cache || !g->cached) { game_close(g); return "Out of memory."; }
    return NULL;
}

void game_close(Game *g)
{
    if (g->cache)
        for (uint32_t i = 0; i < g->res.count; i++) image_free(&g->cache[i]);
    free(g->cache);
    free(g->cached);
    free(g->init);
    free(g->objects);
    archive_close(&g->res);
    archive_close(&g->levels);
    archive_close(&g->text);
    memset(g, 0, sizeof *g);
}

const Image *game_image(Game *g, int id)
{
    if (id < 0 || (uint32_t)id >= g->res.count) return NULL;
    if (!g->cached[id]) {
        g->cached[id] = 1;
        image_load(&g->res, (uint32_t)id, &g->cache[id]);
    }
    return g->cache[id].pixels ? &g->cache[id] : NULL;
}

void draw_image(Screen *s, Game *g, int id, int frame, int x, int y)
{
    const Image *im = game_image(g, id);
    if (!im || frame < 0 || frame >= im->frames) return;
    const uint8_t *src = im->pixels + (size_t)frame * im->w * im->h;
    for (int j = 0; j < im->h; j++) {
        if (y + j < 0 || y + j >= s->h) continue;
        for (int i = 0; i < im->w; i++) {
            int c = src[j * im->w + i];
            if (c != im->transparent && x + i >= 0 && x + i < s->w)
                s->px[(y + j) * s->w + x + i] = (uint8_t)c;
        }
    }
}

/* CODE.2 0048:38f7: a floor square is two 32x16 halves. */
static void floor_square(Screen *s, Game *g, const Level *lv, int variant, int halves, int x, int y)
{
    int id = g->art_tiles + lv->art[1];
    if (halves & 1) draw_image(s, g, id, variant * 2, x, y);
    if (halves & 2) draw_image(s, g, id, variant * 2 + 1, x, y + 16);
}

static int is_wall(const Level *lv, int r, int c)
{
    return r >= 0 && c >= 0 && r < lv->h && c < lv->w && lv->seen[r][c] && lv->shape[r][c] < 0x0F;
}

/* CODE.2 0048:543e and 0048:215b */
static void wall_square(Screen *s, Game *g, const Level *lv, int r, int c, int x, int y)
{
    int t = lv->shape[r][c], id = g->art_tiles + lv->art[0];
    const Square *q = &lv->sq[r][c];
    if (q->flags & SQ_LINK) {
        int f = t == 3 ? 4 : 1;
        id = g->art_tiles + lv->art[5];
        draw_image(s, g, id, f - 1, x, y - 16);
        draw_image(s, g, id, f, x, y);
        draw_image(s, g, id, f + 1, x, y + 16);
        return;
    }
    int e = g->edge[t];
    if (e & 2) draw_image(s, g, id + 1, 0, x, y - 8);
    if (e & 1) draw_image(s, g, id + 1, 1, x + 16, y - 8);
    draw_image(s, g, id, t, x, y);
    draw_image(s, g, id, t + 15, x, y + 16);
    if (is_wall(lv, r + 1, c + 1)) {
        e = g->edge[lv->shape[r + 1][c + 1]];
        if (e & 2) draw_image(s, g, id + 1, 0, x, y + 24);
        if (e & 1) draw_image(s, g, id + 1, 1, x + 16, y + 24);
    }
    if ((q->flags & SQ_DECOR) &&
        ((t == 1 && c + 0 < lv->w && r + 1 < lv->h && lv->seen[r + 1][c]) ||
         (t == 3 && c + 1 < lv->w && lv->seen[r][c + 1])))
        draw_image(s, g, g->art_decor + lv->art[6 + (q->value & 15)], q->value >> 4, x + 8, y + 8);
}

/* CODE.2 1f74:2d13: legs, feet, body, head. Starting clothes only. */
/* The art's first facing is straight up, one turn before direction 0. */
static void draw_hero(Screen *s, Game *g, const Hero *h, int x, int y)
{
    int d = (h->facing + 1) & 7, f = h->step * 8 + d;
    draw_image(s, g, g->art_hero, f, x, y + 13);
    draw_image(s, g, g->art_hero + 1, f, x, y + 18);
    draw_image(s, g, g->art_hero + 31, g->body[h->step] + d, x, y + 5);
    draw_image(s, g, g->art_hero + 2, d, x + 8, y);
}

/* CODE.2 0048:2aa7: a gate is two pictures that slide apart. */
static void draw_gate(Screen *s, Game *g, const Level *lv, const Gate *q, int x, int y)
{
    int k = q->state & 7, id = g->art_tiles + lv->art[3];
    if (k == 4) return;
    if (k > 4) {
        draw_image(s, g, g->art_tiles + 0x39, (k - 5) * 4, x - 17, y - 3);
        draw_image(s, g, g->art_tiles + 0x39, (k - 5) * 4 + 1, x + 15, y - 14);
    } else if (q->state & 0x40) {
        draw_image(s, g, id + 1, k * 2, x - 14, y - 14);
        draw_image(s, g, id + 1, k * 2 + 1, x + 18, y - 3);
    } else {
        draw_image(s, g, id, k * 2, x - 17, y - 3);
        draw_image(s, g, id, k * 2 + 1, x + 15, y - 14);
    }
}

void draw_level(Screen *s, Game *g, const Level *lv, const Hero *hero, int camx, int camy, FloorItems items, void *who)
{
    memset(s->px, 0, (size_t)s->w * s->h);
    int last = lv->h + lv->w - 2;
    for (int pass = 0; pass < 3; pass++)
        for (int k = 0; k <= last; k++) {
            int y = k * 16 - camy;
            if (y < -64 || y > s->h + 32) {
                if (pass < 2 || !hero || hero->row + hero->col != k) continue;
            }
            for (int r = k < lv->w ? 0 : k - lv->w + 1; r < lv->h && r <= k; r++) {
                int c = k - r, x = (c - r) * 32 - camx, t = lv->shape[r][c];
                if (x < -64 || x > s->w + 32 || !lv->seen[r][c] || t == TILE_SOLID) continue;
                if (pass == 0) {
                    floor_square(s, g, lv, t >= 0x1B && t < 0x1F ? t - 0x1B : 0, lv->halves[r][c], x, y);
                    if (t >= 0x17 && t < 0x1B)
                        draw_image(s, g, g->art_tiles + lv->art[4], t - 0x17, x + 4, y + 11);
                    else if (t >= 0x29 && t < 0x36)
                        draw_image(s, g, 0x43, t - 0x29, x, y);
                } else if (pass == 1) {
                    if (t >= 0x1F && t < 0x27 && (t != 0x24 || lv->sq[r][c].flags & SQ_ACTIVE))
                        draw_image(s, g, g->art_tiles + lv->art[2], t - 0x1F, x - 16, y + 8);
                    else if (t == 0x28)
                        draw_image(s, g, g->art_tiles + 0x37, 0, x - 1, y + 16);
                    int art[8], n = items && t >= 0x16 && t <= 0x28 ? items(who, r, c, art, 8) : 0;
                    for (int i = 0; i < n; i++) draw_image(s, g, art[i], 0, x + 8, y + 13 + (t == 0x20 ? 4 : 0));
                } else {
                    if (t < 0x0F) wall_square(s, g, lv, r, c, x, y);
                    if (lv->sq[r][c].flags & SQ_GATE) draw_gate(s, g, lv, &lv->gates[lv->sq[r][c].value], x, y);
                    if (lv->sq[r][c].flags & SQ_THING)
                        draw_image(s, g, level_thing(lv, r, c)->kind == THING_SIGN ? 0x38 : 0x63, 0, x + 8, y - 20);
                }
            }
            if (pass == 2 && hero && hero->row + hero->col == k)
                draw_hero(s, g, hero, square_x(hero->row, hero->col) + hero->dx - camx,
                          square_y(hero->row, hero->col) + hero->dy - camy);
        }
}
