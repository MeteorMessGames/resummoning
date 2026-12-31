#include "frame.h"

enum { ART_VINES = 63, INIT_SHINE = 0x1EF, SHINES = 254 };

static void dot(Screen *s, int x, int y, int c)
{
    if (x >= 0 && y >= 0 && x < s->w && y < s->h) s->px[y * s->w + x] = (uint8_t)c;
}

static int shine(const Game *g, unsigned i, int base)
{
    int c = g->init[INIT_SHINE + i % SHINES] + base;
    return c < 0 ? 0 : c;
}

/* CODE.2 1f74:62ca */
void frame_glass(Screen *s, const Game *g, int x, int y, int w, int h, unsigned seed)
{
    for (int r = 0; r < h; r++)
        for (int c = 0; c < w; c++) dot(s, x + c, y + r, shine(g, seed + (unsigned)(r + c), -3));
}

static int pick(unsigned *seed)
{
    *seed = *seed * 1103515245u + 12345u;
    return (int)(*seed >> 16 & 0x7FFF);
}

/* CODE.2 0048:6b08: from a corner to the middle of both sides */
static void corner(Screen *s, Game *g, int cols, int rows, int dx, int dy, int x, int y, unsigned *seed)
{
    draw_image(s, g, ART_VINES, 0, x, y);
    draw_image(s, g, ART_VINES, 1, x + dx, y);
    draw_image(s, g, ART_VINES, 1, x, y + dy);
    int bare = pick(seed) % 3 + cols / 4 - 1;
    for (int i = cols / 2 - 1, at = x + 2 * dx; i > 0; i--, at += dx) draw_image(s, g, ART_VINES, i < bare ? 2 : pick(seed) % 9 + 4, at, y);
    for (int i = rows / 2 - 1, at = y + 2 * dy; i > 0; i--, at += dy) draw_image(s, g, ART_VINES, i == rows / 2 - 1 ? pick(seed) % 9 + 13 : 3, x, at);
}

/* CODE.2 0048:6c11 */
void frame_draw(Screen *s, Game *g, int x, int y, int cols, int rows, unsigned seed)
{
    unsigned leaves = seed;
    int right = x + cols * 8 - 8, low = y + rows * 8 - 8;
    corner(s, g, cols, rows, 8, 8, x, y, &leaves);
    corner(s, g, cols, rows, 8, -8, x, low, &leaves);
    corner(s, g, cols, rows, -8, 8, right, y, &leaves);
    corner(s, g, cols, rows, -8, -8, right, low, &leaves);
    frame_glass(s, g, x + 8, y + 8, cols * 8 - 16, rows * 8 - 16, seed % 100);
}

void frame_tag(Screen *s, const Game *g, int x, int y, int w, int h, int bright)
{
    static const uint8_t green[3] = { 0xA3, 0xA1, 0x9E }, gold[3] = { 0x6C, 0x6A, 0x66 };
    const uint8_t *c = bright ? gold : green;
    frame_glass(s, g, x + 2, y + 2, w - 4, h - 4, 20);
    for (int i = 0; i < w; i++) {
        dot(s, x + i, y, 0); dot(s, x + i, y + h - 1, 0);
        if (i > 0 && i < w - 1) { dot(s, x + i, y + 1, c[0]); dot(s, x + i, y + h - 2, c[2]); }
    }
    for (int i = 0; i < h; i++) {
        dot(s, x, y + i, 0); dot(s, x + w - 1, y + i, 0);
        if (i > 1 && i < h - 2) { dot(s, x + 1, y + i, c[1]); dot(s, x + w - 2, y + i, c[1]); }
    }
    for (int i = 0; i < 4; i++) dot(s, i & 1 ? x + w - 1 : x, i & 2 ? y + h - 1 : y, CLEAR);
    for (int i = 0; i < 4; i++) dot(s, i & 1 ? x + w - 2 : x + 1, i & 2 ? y + h - 2 : y + 1, 0x6D);
}

/* CODE.2 0048:7394 */
void frame_outline(Screen *s, int x, int y, int w, int h, int colour)
{
    for (int i = 1; i < w - 1; i++) { dot(s, x + i, y, colour); dot(s, x + i, y + h - 1, colour); }
    for (int i = 1; i < h - 1; i++) { dot(s, x, y + i, colour); dot(s, x + w - 1, y + i, colour); }
    for (int i = 0; i < 4; i++) dot(s, i & 1 ? x + w - 2 : x + 1, i & 2 ? y + h - 2 : y + 1, colour);
}

void frame_underline(Screen *s, const Game *g, int x, int y, int w)
{
    for (int i = 0; i < w; i++) {
        int c = shine(g, (unsigned)(x + y * 3 + i), 0x34);
        dot(s, x + i, y, c > 0x3F ? 0x3F : c);
    }
}

void frame_picture(Screen *s, Game *g, int id, int x, int y)
{
    const Image *im = game_image(g, id);
    if (!im) return;
    if (im->h > 1) { draw_image(s, g, id, 0, x, y); return; }
    for (int r = 0; r < im->frames; r++) draw_image(s, g, id, r, x, y + r);
}
