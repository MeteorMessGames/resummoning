#include "tween.h"
#include <stdlib.h>
#include <string.h>

/* Limbs swing mostly sideways, so each row of one picture is lined up with the same row of the other
 * and every pixel put halfway between its two places. Colours always come from the pictures. */
enum { MAX_W = 48, MAX_H = 48, LONE = 230, LONE_CLEAR = 60, UNLIKE = 600, MANY = 14, SPECK = 6 };

typedef struct { int w, h, clear; const uint8_t *a, *b; const uint8_t *pal; } Pair;

static int unlike(const Pair *p, int y, int i, int j)
{
    int a = p->a[y * p->w + i], b = p->b[y * p->w + j], apart = abs(i - j) * 2;
    if (a == p->clear || b == p->clear) return (a == b ? 0 : UNLIKE) + apart;
    const uint8_t *s = p->pal + a * 3, *t = p->pal + b * 3;
    return abs(s[0] - t[0]) + abs(s[1] - t[1]) + abs(s[2] - t[2]) + apart;
}

/* Lines up row y and draws it. Returns how many pixels only one picture has. */
static int row_between(const Pair *p, int y, uint8_t *out)
{
    static const int weight[5] = { 1, 2, 4, 2, 1 };
    static int best[MAX_W + 1][MAX_W + 1];
    static uint8_t way[MAX_W + 1][MAX_W + 1];
    const uint8_t *a = p->a + y * p->w, *b = p->b + y * p->w;
    int w = p->w, lone = 0;
    for (int i = 0; i <= w; i++)
        for (int j = 0; j <= w; j++) {
            int least = i || j ? 1 << 28 : 0, from = 0;
            if (i && j) {
                int d = 0;
                for (int k = 0; k < 5; k++) { /* the rows around it count too */
                    int r = y + k - 2;
                    d += weight[k] * unlike(p, r < 0 ? 0 : r >= p->h ? p->h - 1 : r, i - 1, j - 1);
                }
                least = best[i - 1][j - 1] + d / 10;
            }
            if (i) { int v = best[i - 1][j] + (a[i - 1] != p->clear ? LONE : LONE_CLEAR); if (v < least) { least = v; from = 1; } }
            if (j) { int v = best[i][j - 1] + (b[j - 1] != p->clear ? LONE : LONE_CLEAR); if (v < least) { least = v; from = 2; } }
            best[i][j] = least;
            way[i][j] = (uint8_t)from;
        }
    for (int x = 0; x < w; x++) out[x] = (uint8_t)p->clear;
    for (int i = w, j = w; i || j;) {
        int from = way[i][j], c;
        if (from != 2) i--;
        if (from != 1) j--;
        c = from == 2 || (from == 0 && a[i] == p->clear) ? b[j] : a[i];
        if (c == p->clear) continue;
        lone += from != 0;
        int x = (i + j) / 2;
        if (x < w && (from == 0 || out[x] == p->clear)) out[x] = (uint8_t)c;
        if (from == 0 && (i + j) % 2 && x + 1 < w && out[x + 1] == p->clear) out[x + 1] = (uint8_t)c;
    }
    return lone;
}

static int at(const uint8_t *px, int w, int h, int clear, int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? clear : px[y * w + x]; }

static void fill_pinholes(uint8_t *px, int w, int h, int clear)
{
    uint8_t was[MAX_W * MAX_H];
    memcpy(was, px, (size_t)(w * h));
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            if (was[y * w + x] != clear) continue;
            int n = 0, left = at(was, w, h, clear, x - 1, y), up = at(was, w, h, clear, x, y - 1);
            for (int k = 0; k < 9; k++) n += at(was, w, h, clear, x + k % 3 - 1, y + k / 3 - 1) != clear;
            int across = left != clear && at(was, w, h, clear, x + 1, y) != clear, down = up != clear && at(was, w, h, clear, x, y + 1) != clear;
            if (n >= 5 && (across || down)) px[y * w + x] = (uint8_t)(left != clear ? left : up);
        }
}

static void drop_specks(uint8_t *px, int w, int h, int clear)
{
    uint8_t seen[MAX_W * MAX_H] = { 0 };
    int16_t list[MAX_W * MAX_H];
    for (int s = 0; s < w * h; s++) {
        if (seen[s] || px[s] == clear) continue;
        int n = 1;
        list[0] = (int16_t)s;
        seen[s] = 1;
        for (int k = 0; k < n; k++)
            for (int d = 0; d < 9; d++) {
                int x = list[k] % w + d % 3 - 1, y = list[k] / w + d / 3 - 1;
                if (at(px, w, h, clear, x, y) == clear || seen[y * w + x]) continue;
                seen[y * w + x] = 1;
                list[n++] = (int16_t)(y * w + x);
            }
        if (n < SPECK) while (n--) px[list[n]] = (uint8_t)clear;
    }
}

int tween_make(const Image *from, const uint8_t palette[768], Image *out)
{
    int w = from->w, h = from->h, hip = h * 19 / 32, lone, strides = from->frames >= 16 ? 2 : 1;
    size_t size = (size_t)w * h;
    if (from->frames < 8 || from->transparent < 0 || w < 1 || h < 1 || w > MAX_W || h > MAX_H) return -1;
    uint8_t *px = malloc(size * 4 * strides);
    if (!px) return -1;
    for (int f = 0; f < 4 * strides; f++) {
        Pair p = { w, h, from->transparent, from->pixels + size * (f & 3), from->pixels + size * (f + 4), palette };
        uint8_t *to = px + size * f;
        lone = 0;
        for (int y = 0; y < h; y++) { int n = row_between(&p, y, to + y * w); if (y < hip) lone += n; }
        fill_pinholes(to, w, h, p.clear);
        fill_pinholes(to, w, h, p.clear);
        drop_specks(to, w, h, p.clear);
        /* A swinging weapon would show twice: hold the upper body and move only the legs. */
        if (lone >= MANY) memcpy(to, p.a, (size_t)(hip * w));
    }
    *out = (Image){ 4 * strides, w, h, from->transparent, px };
    return 0;
}
