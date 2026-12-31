#include "level.h"
#include <string.h>

enum { HEADER = 0x42 };

/* Extra bytes in a square record, by record type (CODE.2 0048:17d5). */
static const int extra[12] = { 0, 1, 1, 5, 1, 0, 2, 5, 4, 1, 1, 1 };

int level_load(const Archive *a, uint32_t index, Level *lv)
{
    size_t n;
    const uint8_t *p = archive_entry(a, index, &n);
    memset(lv, 0, sizeof *lv);
    memset(lv->tile, TILE_SOLID, sizeof lv->tile);
    if (!p || n < HEADER) return -1;
    lv->h = p[0];
    lv->w = p[1];
    if (!lv->h || !lv->w || lv->h > LEVEL_MAX || lv->w > LEVEL_MAX) return -1;
    size_t at = HEADER + (size_t)lv->h * lv->w;
    if (at > n) return -1;
    for (int i = 0; i < 32; i++) lv->art[i] = (uint16_t)(p[2 + 2 * i] | p[3 + 2 * i] << 8);
    for (int r = 0; r < lv->h; r++) memcpy(lv->tile[r], p + HEADER + r * lv->w, (size_t)lv->w);

    for (int r = 0; r < LEVEL_MAX; r++)
        for (int c = 0; c < LEVEL_MAX; c++) lv->sq[r][c].items = -1;

    for (;;) {
        if (at + 2 > n) return -1;
        uint8_t row = p[at], col = p[at + 1];
        if (row == 0xFF || col == 0xFF) break;
        if (row >= lv->h || col >= lv->w || at + 3 > n) return -1;
        uint8_t items = p[at + 2];
        if (at + 4 + items < n && (items || p[at + 4 + items] == 9) && lv->start_count < 512) lv->start[lv->start_count++] = (StartItems){ row, col, items, p + at + 3 };
        at += 3 + (size_t)items;
        if (at + 2 > n) return -1;
        int type = p[at + 1];
        const uint8_t *e = p + at + 2;
        at += 2;
        if (type > 11) continue;
        at += (size_t)extra[type];
        if (at > n) return -1;
        Square *s = &lv->sq[row][col];
        if (lv->plate_count > 255 || lv->link_count > 255 || lv->gate_count > 255 || lv->thing_count > 255) return -1;
        switch (type) {
        case 1: /* wall decoration: decimal digits are picture set, frame */
            s->flags |= SQ_DECOR;
            s->value = (uint8_t)(e[0] % 10 * 16 + e[0] / 10);
            break;
        case 3: /* portal to a nearby square */
            s->flags |= SQ_LINK | (e[0] & 0x80 ? SQ_ACTIVE : 0);
            s->value = (uint8_t)lv->link_count;
            memcpy(lv->links[lv->link_count++].b, e, 5);
            break;
        case 4:
            s->flags |= SQ_GATE;
            s->value = (uint8_t)lv->gate_count;
            lv->gates[lv->gate_count++] = (Gate){ row, col, e[0] };
            break;
        case 7:
            s->flags |= SQ_PLATE | (e[1] ? 0 : SQ_ACTIVE);
            s->value = (uint8_t)lv->plate_count;
            lv->plates[lv->plate_count++] = (Plate){ e[2], { e[3], e[4] }, 0 };
            break;
        case 8: /* way to another level; e[0] == 0 is a ladder going up */
            s->flags |= SQ_LINK | SQ_ACTIVE;
            s->value = (uint8_t)lv->link_count;
            lv->links[lv->link_count++] = (Link){ { 0xFF, e[1], e[2], e[3], 0 } };
            if (e[0]) break;
            s->flags |= SQ_THING;
            lv->things[lv->thing_count++] = (Thing){ row, col, THING_LADDER, 0 };
            break;
        case 10: s->flags |= SQ_MARK; s->value = 0; break;
        case 11:
            s->flags |= SQ_THING;
            lv->things[lv->thing_count++] = (Thing){ row, col, THING_SIGN, e[0] };
            break;
        }
    }
    at += 2;
    for (int i = 0; i < 2; i++) {
        if (at + 2 > n) return -1;
        size_t len = (size_t)(p[at] | p[at + 1] << 8);
        at += 2;
        if (len > n - at) return -1;
        if (i) { lv->scripts = p + at; lv->scripts_len = len; }
        else { lv->text = p + at; lv->text_len = len; }
        at += len;
    }
    return 0;
}

/* A square's flag byte is a pillar on it; type 6 is a boulder. CODE.2 0048:1782, 0048:198b */
int level_rocks(const Archive *a, uint32_t index, RockStart *out, int max)
{
    size_t n;
    const uint8_t *p = archive_entry(a, index, &n);
    int k = 0;
    if (!p || n < HEADER) return 0;
    for (size_t at = HEADER + (size_t)p[0] * p[1]; at + 5 <= n && p[at] != 0xFF && p[at + 1] != 0xFF;) {
        const uint8_t *q = p + at;
        at += 5 + (size_t)q[2];
        if (at + 2 > n) break;
        int type = p[at - 1];
        if (p[at - 2] && k < max) out[k++] = (RockStart){ q[0], q[1], 1, 0, 0 };
        if (type == 6 && k < max) out[k++] = (RockStart){ q[0], q[1], 0, p[at], p[at + 1] };
        if (type <= 11) at += (size_t)extra[type];
    }
    return k;
}

const Thing *level_thing(const Level *lv, int row, int col)
{
    for (int i = 0; i < lv->thing_count; i++)
        if (lv->things[i].row == row && lv->things[i].col == col) return &lv->things[i];
    return NULL;
}

/* Flood fill from the player; walls are lit but stop the fill. CODE.2 0048:2554 */
void level_light(Level *lv, int row, int col)
{
    static int16_t stack[LEVEL_MAX * LEVEL_MAX];
    int top = 0;
    memset(lv->seen, 0, sizeof lv->seen);
    if (row < 0 || col < 0 || row >= lv->h || col >= lv->w) return;
    lv->seen[row][col] = 1;
    stack[top++] = (int16_t)(row * LEVEL_MAX + col);
    while (top) {
        int at = stack[--top], r = at / LEVEL_MAX, c = at % LEVEL_MAX;
        if (lv->tile[r][c] <= 0x11 || lv->tile[r][c] == TILE_SOLID) continue;
        for (int dr = -1; dr <= 1; dr++)
            for (int dc = -1; dc <= 1; dc++) {
                int y = r + dr, x = c + dc;
                if (y < 0 || x < 0 || y >= lv->h || x >= lv->w || lv->seen[y][x]) continue;
                lv->seen[y][x] = 1;
                stack[top++] = (int16_t)(y * LEVEL_MAX + x);
            }
    }
}

static int inside(const Level *lv, int r, int c)
{
    return r >= 0 && c >= 0 && r < lv->h && c < lv->w;
}

/* CODE.2 0048:27c3: is the neighbour lit, and not a solid block? */
static int opens(const Level *lv, const WallRules *wr, int d, int r, int c)
{
    if (d > 7) return 0;
    r += wr->dir[d][0];
    c += wr->dir[d][1];
    return inside(lv, r, c) && lv->seen[r][c] && !(lv->shape[r][c] >= 0x29 && lv->shape[r][c] <= 0x35);
}

/* CODE.2 0048:2926 */
void level_shape(Level *lv, const WallRules *wr)
{
    memcpy(lv->shape, lv->tile, sizeof lv->shape);
    memset(lv->halves, 0, sizeof lv->halves);
    for (int i = 0; i < LEVEL_MAX * LEVEL_MAX; i++) lv->known[i / LEVEL_MAX][i % LEVEL_MAX] |= lv->seen[i / LEVEL_MAX][i % LEVEL_MAX];
    for (int r = 0; r < lv->h; r++)
        for (int c = 0; c < lv->w; c++) {
            int t = lv->tile[r][c];
            if (!lv->seen[r][c] || t == TILE_SOLID) continue;
            for (int guard = 0; t <= 0x11 && guard < 18; guard++) {
                const uint8_t *u = wr->rule[t];
                int k = 0, hit = 0;
                for (; k < 8 && u[k] < 8 && !hit; k += 2) {
                    int y = r + wr->dir[u[k]][0], x = c + wr->dir[u[k]][1];
                    if (inside(lv, y, x) && !lv->seen[y][x]) { t = u[k + 1]; hit = 1; }
                }
                if (!hit) break;
            }
            lv->shape[r][c] = (uint8_t)t;
            if (t == 0x15 || (t >= 0x16 && t <= 0x28)) {
                lv->halves[r][c] = 3;
            } else if (t >= 0x29 && t < 0x36) {
                lv->halves[r][c] = wr->over[t - 0x29] ? 2 : 0;
            } else if (t <= 0x11) {
                int e = t;
                if (t < 0x0F) {
                    if (r + 1 < LEVEL_MAX && lv->shape[r + 1][c] == 0x10) {
                        e = wr->swap[0][e];
                    } else {
                        if (c > 0 && lv->shape[r][c - 1] == 0x11) e = wr->swap[1][e];
                        if (e < 0x0F && c + 1 < LEVEL_MAX && lv->shape[r][c + 1] == 0x11) e = wr->swap[2][e];
                    }
                    if (e > 0x11) e = t;
                }
                lv->halves[r][c] = (uint8_t)(opens(lv, wr, wr->rule[e][8], r, c) |
                                             opens(lv, wr, wr->rule[e][9], r, c) << 1);
            }
        }
}

int level_sewage(const Level *lv) { return lv->art[1] == 0x1B; } /* CODE.2 0048:1627 */

/* Where every square burns there is no way round. */
int level_harms(const Level *lv, int row, int col)
{
    if (row < 0 || col < 0 || row >= lv->h || col >= lv->w) return 0;
    int t = lv->tile[row][col];
    return (lv->art[11] == KIND_HARMFUL && (t == 0x1D || t == 0x1E)) || (level_sewage(lv) && t == 0x1E);
}

/* CODE.2 0048:4697, without monsters. An open pit (0x26) can be walked into.
 * Signs and ladders blocked a few pixels in the original; here you can walk past them. */
int level_walkable(const Level *lv, int row, int col)
{
    if (row < 0 || col < 0 || row >= lv->h || col >= lv->w) return 0;
    int t = lv->tile[row][col];
    return t >= 0x17 && t <= 0x28 && t != 0x25;
}
