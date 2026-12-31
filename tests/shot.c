/* Usage: shot <game folder> <out.ppm> <level> <row> <col> [w h]
 * Draws a level without a window, for comparing with the original. */
#include "../src/game.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
    static Game g; static Level lv;
    if (argc < 6) return 2;
    const char *err = game_open(&g, argv[1]);
    if (err) { puts(err); return 1; }
    int row = atoi(argv[4]), col = atoi(argv[5]);
    if (level_load(&g.levels, (uint32_t)atoi(argv[3]), &lv)) { puts("bad level"); return 1; }
    Screen s = { argc > 6 ? atoi(argv[6]) : 640, argc > 7 ? atoi(argv[7]) : 400, NULL };
    s.px = malloc((size_t)s.w * s.h);
    level_light(&lv, row, col);
    level_shape(&lv, &g.walls);
    Hero h = { row, col, 0, 0, 4, 0, BARE_BODY, BARE_HEAD, { 0, 0 }, NULL, 0, 0, 0 };
    draw_level(&s, &g, &lv, &h, NULL, 0, square_x(row, col) - s.w / 2 + 16, square_y(row, col) - s.h / 2 + 16, NULL, NULL);
    FILE *f = fopen(argv[2], "wb");
    if (!f) return 1;
    fprintf(f, "P6 %d %d 255\n", s.w, s.h);
    for (int i = 0; i < s.w * s.h; i++) fwrite(g.palette + s.px[i] * 3, 1, 3, f);
    fclose(f); free(s.px); game_close(&g);
    return 0;
}
