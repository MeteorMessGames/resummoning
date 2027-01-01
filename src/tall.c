#include "tall.h"
#include "frame.h"
#include <stdio.h>
#include <string.h>

int tall_open(Tall *t, Game *g, int font)
{
    memset(t, 0, sizeof *t);
    t->ink = TALL_GOLD;
    t->game = g;
    return font_load(&g->res, (uint32_t)font, &t->big, t->big_w) ? -1 : 0;
}

void tall_close(Tall *t) { image_free(&t->big); }

static int any(uint32_t *seed, int n) { return (int)(((*seed = *seed * 1103515245u + 12345u) >> 16 & 0x7FFF) % (uint32_t)n); }

int tall_wide(const Tall *p, const char *t)
{
    int w = 0;
    for (; *t; t++) w += p->big_w[*t & 127];
    return w;
}

/* The large lettering is gold; base puts another row of colours in its place. */
void tall_letters(const Tall *p, Screen *s, int x, int y, const char *t, int base)
{
    for (; *t; x += p->big_w[*t++ & 127])
        for (int i = 0; i < p->big.w * p->big.h; i++) {
            int v = p->big.pixels[(*t & 127) * p->big.w * p->big.h + i], X = x + i % p->big.w, Y = y + i / p->big.w;
            if (v == p->big.transparent || X < 0 || Y < 0 || X >= s->w || Y >= s->h) continue;
            s->px[Y * s->w + X] = (uint8_t)(v >> 4 == TALL_GOLD >> 4 ? v - TALL_GOLD + base : v);
        }
}

/* CODE.1 0048:1502. Returns the row after the last. */
int tall_tell(const Tall *p, Screen *s, const char *t, int middle, int x, int y, int w)
{
    char line[160];
    while (*t) {
        int fit = 0;
        for (int i = 1; i < (int)sizeof line; i++) {
            if (t[i] && t[i] != ' ') continue;
            snprintf(line, sizeof line, "%.*s", i, t);
            if (fit && tall_wide(p, line) >= w) break;
            fit = i;
            if (!t[i]) break;
        }
        if (!fit) break;
        snprintf(line, sizeof line, "%.*s", fit, t);
        tall_letters(p, s, middle ? x + (w - tall_wide(p, line)) / 2 : x, y, line, p->ink);
        y += p->big.h + 3;
        for (t += fit; *t == ' '; t++) ;
    }
    return y;
}

/* A picture stored a line at a time. up: each line drawn twice. back: mirrored. */
void tall_lines(const Tall *p, Screen *s, int id, int x, int y, int up, int back)
{
    const Image *im = game_image(p->game, id);
    if (!im) return;
    int h = im->h == 1 ? im->frames : im->h;
    for (int r = 0; r < h * up; r++)
        for (int i = 0; i < im->w; i++) {
            int v = im->pixels[r / up * im->w + (back ? im->w - 1 - i : i)], X = x + i, Y = y + r;
            if (v != im->transparent && X >= 0 && Y >= 0 && X < s->w && Y < s->h) s->px[Y * s->w + X] = (uint8_t)v;
        }
}

/* CODE.1 0048:008d: vines for pixels half as high as they are wide */
void tall_vines(const Tall *p, Screen *s, int row, int col, int rows, int cols, int glass)
{
    uint32_t seed = (uint32_t)(row * 31 + col);
    int id = p->game->init[0] + p->game->init[1] * 256 + TALL_VINES;
    if (glass) frame_glass(s, p->game, col + 8, row + 16, cols * 8 - 16, rows * 16 - 32, (unsigned)any(&seed, 100));
    for (int r = 0; r < rows; r++)
        for (int k = 0; k < cols; k++) {
            int edge = r == 0 || r == rows - 1, side = k == 0 || k == cols - 1, f;
            if (edge) f = side ? 0 : k == 1 || k == cols - 2 ? 1 : k > cols / 3 && k < cols - cols / 3 - 1 ? 2 : 4 + any(&seed, 9);
            else if (side) f = r == 1 || r == rows - 2 ? 1 : r > rows / 3 && r < rows - rows / 3 - 1 ? 3 : 13 + any(&seed, 9);
            else continue;
            draw_image(s, p->game, id, f, col + k * 8, row + r * 16);
        }
}
