/* Usage: test_world <game folder>. Plays the rules without a window. */
#include "../src/world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad;
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static World w;

/* Plays level 1 greedily: takes, pulls and unlocks everything within reach until nothing changes. */
static int solve(void)
{
    static uint8_t been[LEVEL_MAX][LEVEL_MAX], used[LEVEL_MAX][LEVEL_MAX];
    int best = 0;
    memset(used, 0, sizeof used);
    for (int round = 0; round < 60; round++) {
        static int q[LEVEL_MAX * LEVEL_MAX][2];
        int head = 0, tail = 0, no = w.no, act = 0, got = 0;
        memset(been, 0, sizeof been);
        q[tail][0] = w.row; q[tail++][1] = w.col;
        been[w.row][w.col] = 1;
        while (head < tail && !act) {
            int r = q[head][0], c = q[head++][1];
            Level *lv = w.levels[no];
            int k = world_use_kind(&w, r, c);
            while (k == USE_TAKE) {
                int s = world_take(&w, r, c, -1);
                if (s < 0) return -1;
                got = 1;
                if (w.item[w.pack[s]].inside >= 0) world_unpack(&w, s);
                for (int i = 0; i < PACK_MAX; i++) /* keep only keys and tokens */
                    if (w.pack[i] >= 0) { int t = w.item[w.pack[i]].type; if (t != 6 && (t < 177 || t > 184)) w.pack[i] = -1; }
                k = world_use_kind(&w, r, c);
            }
            if (((k == USE_LEVER || k == USE_SLOT) && !used[r][c]) || (lv->tile[r][c] == 0x1F && !used[r][c])) {
                int have = 0, left = 0;
                for (int i = 0; i < PACK_MAX; i++) have += w.pack[i] >= 0;
                world_enter(&w, r, c);
                if (k == USE_LEVER || k == USE_SLOT) world_use(&w, r, c);
                for (int i = 0; i < PACK_MAX; i++) left += w.pack[i] >= 0;
                if (k != USE_SLOT || left != have) { used[r][c] = 1; act = 1; }
                for (int i = 0; i < 6; i++) world_tick(&w);
                if (w.no != no) return best;
            }
            for (int d = 0; d < 4 && !act; d++) {
                int y = r + (d == 0 ? -1 : d == 1), x = c + (d == 2 ? -1 : d == 3);
                if (!level_walkable(lv, y, x) || been[y][x] || lv->tile[y][x] == 0x26) continue;
                been[y][x] = 1;
                q[tail][0] = y; q[tail++][1] = x;
            }
        }
        if (tail > best) best = tail;
        if (!act && !got) {
            if (getenv("SHOW")) for (int r = 0; r < w.levels[no]->h; r++) { for (int c = 0; c < w.levels[no]->w; c++) { int t = w.levels[no]->tile[r][c]; int k = world_use_kind(&w, r, c); putchar(been[r][c] ? (k == USE_SLOT ? 'S' : k == USE_LEVER ? 'L' : 'o') : t == 0xFF ? ' ' : t < 0xF ? '#' : t < 0x12 ? 'G' : k == USE_SLOT ? 's' : k == USE_LEVER ? 'l' : t == 0x24 ? 'P' : t == 0x1F ? '_' : k == USE_TAKE ? '*' : k == USE_SIGN ? '!' : '.'); } putchar('\n'); }
            break;
        }
    }
    return best;
}

int main(int argc, char **argv)
{
    static Game g;
    if (argc < 2) return 2;
    const char *e = game_open(&g, argv[1]);
    if (e) { puts(e); return 1; }
    CHECK(world_open(&w, &g) == 0);
    int n = 0, bad_link = 0;
    for (int i = 0; i < ITEMS_MAX; i++) n += w.item[i].used;
    for (int l = 0; l < w.count; l++)
        for (int r = 0; r < w.levels[l]->h; r++)
            for (int c = 0; c < w.levels[l]->w; c++) {
                const Square *s = &w.levels[l]->sq[r][c];
                if (!(s->flags & SQ_LINK) || w.levels[l]->tile[r][c] == 0x24) continue;
                const uint8_t *b = w.levels[l]->links[s->value].b;
                if (b[1] >= w.count || !level_walkable(w.levels[b[1]], b[2], b[3])) {
                    printf("  link on level %d (%d,%d) goes to %d (%d,%d)\n", l, r, c, b[1], b[2], b[3]);
                    bad_link++;
                }
            }
    printf("%d levels, %d items, %d links to blocked squares\n", w.count, n, bad_link);

    /* Archway from level 0 to 1, and back. */
    w.no = 0; w.row = 4; w.col = 24;
    CHECK(world_push(&w, 4, 25, 0, 1) && w.moved == 2 && w.no == 1 && w.row == 30 && w.col == 1);
    CHECK(!world_push(&w, 30, 0, 1, 0));
    CHECK(world_push(&w, 30, 0, 0, -1) && w.no == 0 && w.row == 4 && w.col == 24);

    /* Level 1: standing on the plate at (29,9) opens the gate at (30,9); leaving shuts (29,9)'s script 1. */
    Level *l1 = w.levels[1];
    world_go(&w, 1, 26, 39);
    CHECK(l1->tile[26][42] == 0x10);
    world_enter(&w, 26, 40);
    CHECK(l1->tile[26][40] == 0x20);
    CHECK(!level_walkable(l1, 26, 42));
    for (int i = 0; i < 6; i++) world_tick(&w);
    CHECK(level_walkable(l1, 26, 42));
    world_enter(&w, 26, 39);
    CHECK(l1->tile[26][40] == 0x1F);

    /* Lever at (26,34) opens (27,34). */
    CHECK(world_use_kind(&w, 26, 34) == USE_LEVER);
    world_use(&w, 26, 34);
    CHECK(l1->tile[26][34] == 0x1A);
    for (int i = 0; i < 6; i++) world_tick(&w);
    CHECK((l1->gates[l1->sq[27][34].value].state & 7) == 4 && level_walkable(l1, 27, 34));

    /* Key slot at (28,18) opens (28,19) and swallows the key. */
    world_use(&w, 28, 18);
    CHECK(!level_walkable(l1, 28, 19));
    world_go(&w, 2, 9, 9);
    int slot = world_take(&w, 9, 10, -1);
    CHECK(slot >= 0 && w.item[w.pack[slot]].type == 181);
    w.no = 1;
    world_use(&w, 28, 18);
    for (int i = 0; i < 6; i++) world_tick(&w);
    CHECK(level_walkable(l1, 28, 19) && w.pack[slot] < 0);

    /* Two plates toggle one gate: walking over both shuts it again, stepping back on one opens it. */
    world_go(&w, 1, 45, 31);
    static const int steps[] = { 32, 33, 34, 33, 34 };
    for (int k = 0; k < 5; k++) {
        world_enter(&w, 45, steps[k]);
        for (int i = 0; i < 12; i++) world_tick(&w);
        CHECK(level_walkable(l1, 45, 35) == (k == 0 || k >= 3));
    }

    /* Ladder down and up, level 3 to 4. */
    world_go(&w, 3, 4, 31);
    CHECK(world_push(&w, 4, 30, 0, -1) && w.no == 4 && w.row == 4 && w.col == 31);
    CHECK(world_push(&w, 4, 30, 0, -1) && w.no == 3 && w.row == 4 && w.col == 29);

    /* A sign, a container, and dropping. */
    world_go(&w, 1, 30, 1);
    world_use(&w, 29, 1);
    CHECK(strstr(w.say, "Labyrinth"));
    world_go(&w, 3, 18, 37);
    slot = world_take(&w, 18, 36, -1);
    CHECK(slot >= 0 && w.item[w.pack[slot]].type == 3 && world_unpack(&w, slot) == 2);
    int was = pack_weight(&w);
    CHECK(world_drop(&w, slot, 18, 37) && pack_weight(&w) < was && w.levels[3]->sq[18][37].items >= 0);

    world_close(&w);
    CHECK(world_open(&w, &g) == 0);
    world_go(&w, 1, 30, 1);
    int squares = solve();
    printf("level 1: %d squares opened up by playing\n", squares);
    CHECK(squares > 170);

    /* Wearing: things only go where they belong, two-handed weapons empty the other hand. */
    World *q = &w;
    int no0 = w.no, r0 = w.row, c0 = w.col;
    int16_t pack0[PACK_MAX];
    memcpy(pack0, w.pack, sizeof pack0);
    memset(w.pack, -1, sizeof w.pack);
    int kinds[] = { 27, 97, 103, 153, 2, 93 }; /* coif, falchion, spear, arrow, quiver, shield */
    for (int i = 0, k = 0; i < ITEMS_MAX && k < 6; i++)
        if (!w.item[i].used) { w.item[i] = (Item){ (uint8_t)kinds[k], 1, 0, -1, -1 }; w.pack[k++] = (int16_t)i; }
    int ids[6]; for (int i = 0; i < 6; i++) ids[i] = w.pack[i];
    CHECK(!world_place(q, 0, SLOT_BODY) && w.pack[0] == ids[0]);
    CHECK(world_wear(q, 0) && w.pack[SLOT_HEAD] == ids[0] && w.pack[0] < 0);
    CHECK(world_wear(q, 1) && w.pack[SLOT_RIGHT] == ids[1]);
    CHECK(world_wear(q, 5) && w.pack[SLOT_LEFT] == ids[5]);
    CHECK(world_wear(q, 2) && w.pack[SLOT_RIGHT] == ids[2] && w.pack[SLOT_LEFT] < 0);
    CHECK(world_wear(q, 4) && w.pack[SLOT_BACK] == ids[4]);
    CHECK(world_place(q, 3, SLOT_BACK) && w.item[ids[4]].inside == ids[3]);
    int left = 0;
    for (int i = 0; i < PACK_MAX; i++) if (w.pack[i] >= 0) { left++; w.item[w.pack[i]].used = 0; }
    CHECK(left == 5); /* the arrow is in the quiver, nothing lost */
    w.item[ids[3]].used = 0;
    memcpy(w.pack, pack0, sizeof pack0);
    w.no = no0; w.row = r0; w.col = c0; w.say[0] = 0;

    /* Saving brings back exactly the same world; a damaged save is refused. */
    char path[1200];
    snprintf(path, sizeof path, "%s", argc > 2 ? argv[2] : "test.save");
    CHECK(world_save(&w, path) == 0);
    int row = w.row, col = w.col, load = pack_weight(&w);
    static Level before; before = *w.levels[1];
    world_close(&w);
    CHECK(world_open(&w, &g) == 0 && world_load(&w, path) == 0);
    CHECK(w.no == 1 && w.row == row && w.col == col && pack_weight(&w) == load);
    CHECK(!memcmp(before.tile, w.levels[1]->tile, sizeof before.tile) && !memcmp(before.sq, w.levels[1]->sq, sizeof before.sq));
    int n0 = 0, n1 = 0;
    for (int i = 0; i < PACK_MAX; i++) n0 += w.pack[i] >= 0;
    FILE *o = fopen(path, "r+b");
    CHECK(o && fwrite("RESUM01", 1, 8, o) == 8);
    if (o) fclose(o);
    CHECK(world_load(&w, path) == 0);
    for (int i = 0; i < PACK_MAX; i++) { n1 += w.pack[i] >= 0; CHECK(w.pack[i] < 0 || i < SLOT_HEAD || i >= SLOT_MORE); }
    CHECK(n0 == n1);
    world_use(&w, 29, 1);
    FILE *f = fopen(path, "r+b");
    CHECK(f && !fseek(f, 5000, SEEK_SET) && fputc(77, f) == 77);
    if (f) fclose(f);
    CHECK(world_load(&w, path) == -1 && w.no == 1 && w.row == row);
    remove(path);
    world_close(&w);
    game_close(&g);
    printf("%s\n", bad ? "FAILED" : "all rules ok");
    return bad != 0;
}
