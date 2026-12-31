/* Usage: match <game folder> <ref.rgb> <out.ppm>
 * ref.rgb is a 320x128 RGB crop of the original's dungeon view. Finds the
 * level and square whose picture is closest and reports how close it is. */
#include "../src/game.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { W = 320, H = 128 };
static uint8_t ref[W * H * 3];
static long diff(const Game *g, const uint8_t *px, int step, long stop, int *same)
{
    long d = 0; int ok = 0, n = 0;
    for (int i = 0; i < W * H && d < stop; i += step, n++) {
        const uint8_t *p = g->palette + px[i] * 3, *q = ref + i * 3;
        int e = abs(p[0] - q[0]) + abs(p[1] - q[1]) + abs(p[2] - q[2]);
        ok += e <= 24; d += e;
    }
    if (same) *same = ok * 1000 / n;
    return d;
}
int main(int argc, char **argv)
{
    static Game g; static Level lv;
    if (argc < 4 || game_open(&g, argv[1])) return 2;
    FILE *f = fopen(argv[2], "rb");
    if (!f || fread(ref, 1, sizeof ref, f) != sizeof ref) return 2;
    fclose(f);
    Screen s = { W, H, malloc(W * H) };
    long best = LONG_MAX; int bl = 0, br = 0, bc = 0;
    for (int l = 0; l < (int)g.levels.count; l++) {
        if (level_load(&g.levels, (uint32_t)l, &lv)) continue;
        for (int r = 0; r < lv.h; r++) for (int c = 0; c < lv.w; c++) {
            if (!level_walkable(&lv, r, c)) continue;
            level_light(&lv, r, c); level_shape(&lv, &g.walls);
            draw_level(&s, &g, &lv, NULL, NULL, 0, square_x(r, c) - 160, square_y(r, c) - 48, NULL, NULL);
            long d = diff(&g, s.px, 37, best, NULL);
            if (d < best) { best = d; bl = l; br = r; bc = c; }
        }
    }
    level_load(&g.levels, (uint32_t)bl, &lv); level_light(&lv, br, bc); level_shape(&lv, &g.walls);
    int bx = 0, by = 0, same = 0; best = LONG_MAX;
    for (int dy = -24; dy <= 24; dy++) for (int dx = -40; dx <= 40; dx++) {
        draw_level(&s, &g, &lv, NULL, NULL, 0, square_x(br, bc) - 160 + dx, square_y(br, bc) - 48 + dy, NULL, NULL);
        long d = diff(&g, s.px, 1, best, &same);
        if (d < best) { best = d; bx = dx; by = dy; }
    }
    draw_level(&s, &g, &lv, NULL, NULL, 0, square_x(br, bc) - 160 + bx, square_y(br, bc) - 48 + by, NULL, NULL);
    diff(&g, s.px, 1, LONG_MAX, &same);
    printf("level %d row %d col %d, offset %d,%d: %d.%d%% of pixels match\n", bl, br, bc, bx, by, same / 10, same % 10);
    f = fopen(argv[3], "wb"); fprintf(f, "P6 %d %d 255\n", W, H);
    for (int i = 0; i < W * H; i++) fwrite(g.palette + s.px[i] * 3, 1, 3, f);
    fclose(f); return 0;
}
