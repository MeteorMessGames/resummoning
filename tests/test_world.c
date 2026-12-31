/* Usage: test_world <game folder>. Plays the rules without a window. */
#include "../src/rules.h"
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

static uint32_t mix(uint32_t h, const uint8_t *b, size_t n) { for (; n; n--) h = (h ^ *b++) * 16777619u; return h; }

/* Rewrites a save the way an earlier version wrote it: no spells, and the old name. */
static int old_save(const char *path, int levels, const char *version)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    size_t n = (size_t)ftell(f), tail = levels * sizeof(Level), keep = sizeof((World *)0)->item + sizeof((World *)0)->pack;
    size_t head = n - tail - keep - sizeof(Magic);
    uint8_t *b = malloc(n);
    rewind(f);
    size_t got = b ? fread(b, 1, n, f) : 0;
    fclose(f);
    if (got != n) { free(b); return -1; }
    uint32_t sum = mix(mix(2166136261u, b + head, keep), b + n - tail, tail);
    memcpy(b, version, 8);
    memcpy(b + head - 4, &sum, 4);
    f = fopen(path, "wb");
    int ok = f && fwrite(b, 1, head + keep, f) == head + keep && fwrite(b + n - tail, 1, tail, f) == tail;
    if (f) fclose(f);
    free(b);
    return ok ? 0 : -1;
}

static void ticks(World *w, int n) { while (n--) world_tick(w); }

/* Learns Kano the way a player does, then tries every door in the game. */
static void test_magic(Game *g)
{
    static World w;
    CHECK(world_open(&w, g) == 0);
    magic_starting_gear(&w);
    CHECK(w.magic.known[10] && !w.magic.known[SPELL_KANO] && w.pack[SLOT_RIGHT] >= 0);
    world_go(&w, 1, 22, 26);
    CHECK(level_walkable(w.levels[1], 22, 26));
    int slot = world_take(&w, 22, 26, -1);
    CHECK(slot >= 0 && item_page(&w, w.pack[slot]) == 6);
    magic_read(&w, w.pack[slot]);
    CHECK(w.magic.known[SPELL_KANO] && w.magic.hands[1] && w.magic.hands[3]);
    char name[40];
    spell_name(&w, SPELL_KANO, name, sizeof name);
    CHECK(!strcmp(name, "Kano"));
    const uint8_t kano[2] = { 3, 1 }, wrong[2] = { 1, 3 };
    int points = w.magic.points;
    CHECK(!magic_memorise(&w, wrong, 2) && w.magic.points == points - 2);
    CHECK(magic_memorise(&w, kano, 2) && w.magic.ready[SPELL_KANO] == 1 && w.magic.points == points - 2);
    for (int i = 0; i < 6; i++) magic_memorise(&w, kano, 2);
    CHECK(magic_held(&w, SORCERY) == magic_room(&w, SORCERY));

    world_go(&w, 1, 39, 14);
    w.facing = 0;
    Level *l = w.levels[1];
    int held = w.magic.ready[SPELL_KANO];
    points = w.magic.points;
    CHECK(!level_walkable(l, 36, 14));
    magic_cast(&w, SORCERY);
    CHECK(w.magic.points == points - 5 && w.magic.ready[SPELL_KANO] == held - 1);
    ticks(&w, 60);
    CHECK(level_walkable(l, 36, 14) && !w.magic.casting && !w.magic.bolt[0].live && w.magic.practice[SORCERY] >= 6);

    int opened = 0, kept = 0;
    for (int n = 0; n < w.count; n++)
        for (int i = 0; i < w.levels[n]->gate_count; i++) {
            Gate *q = &w.levels[n]->gates[i];
            int was = q->state;
            if (was & 7 || was & 0x10) continue;
            for (int d = 0; d < 8; d += 2) {
                const int8_t *v = g->walls.dir[d];
                if (!level_walkable(w.levels[n], q->row - v[0], q->col - v[1])) continue;
                world_go(&w, n, q->row - v[0], q->col - v[1]);
                w.facing = d;
                int kr = rules_new_item(&w, 63);
                CHECK(kr >= 0 && w.pack[47] < 0);
                w.pack[47] = (int16_t)kr;
                CHECK(magic_use(&w, 47) == 1 && w.pack[47] < 0);
                for (int t = 0; t < 12; t++) magic_tick(&w); /* the bolt only: scripts and gates stay put */
                int opens = (q->state & 0x18) == 0x18;
                CHECK(opens == !!(was & 0x20));
                if (opens) opened++; else kept++;
                break;
            }
        }
    printf("Kano opened %d doors, %d resisted\n", opened, kept);
    CHECK(opened > 250);

    /* A magic wall holds a plate down and then goes away. Teleport needs a Gebo floor. */
    world_go(&w, 1, 34, 7);
    w.magic.points = w.magic.points_max;
    memset(w.magic.ready, 0, sizeof w.magic.ready);
    w.magic.ready[12] = 1;
    w.magic.chosen[SORCERY] = 2;
    w.facing = 2;
    int row = w.row + g->walls.dir[2][0], col = w.col + g->walls.dir[2][1];
    int room = w.levels[1]->tile[row][col] >= 0x17 && w.levels[1]->tile[row][col] <= 0x23;
    magic_cast(&w, SORCERY);
    ticks(&w, 20);
    CHECK(world_blocked(&w, row, col) == room);
    ticks(&w, 55 * 40);
    CHECK(!world_blocked(&w, row, col) && w.magic.points == w.magic.points_max);

    /* Liquify: an empty flask alone makes Jera, with a ruby Algit. */
    w.magic.ready[30] = 2;
    w.magic.chosen[HEALING] = 0;
    for (int ruby = 0; ruby < 2; ruby++) {
        w.pack[SLOT_RIGHT] = (int16_t)rules_new_item(&w, 7);
        w.pack[SLOT_LEFT] = (int16_t)(ruby ? rules_new_item(&w, 173) : -1);
        magic_cast(&w, HEALING);
        ticks(&w, 30);
        CHECK(w.item[w.pack[SLOT_RIGHT]].type == (ruby ? 131 : 129) && w.pack[SLOT_LEFT] < 0);
    }
    world_close(&w);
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
    int worn = w.pack[SLOT_BODY];
    CHECK(old_save(path, w.count, "RESUM02") == 0 && world_load(&w, path) == 0 && w.pack[SLOT_BODY] == worn);
    CHECK(w.magic.points_max == 50 && world_load(&w, path) == 0);
    n0 = 0;
    for (int i = 0; i < PACK_MAX; i++) n0 += w.pack[i] >= 0;
    CHECK(world_save(&w, path) == 0 && old_save(path, w.count, "RESUM01") == 0);
    CHECK(world_load(&w, path) == 0);
    for (int i = 0; i < PACK_MAX; i++) { n1 += w.pack[i] >= 0; CHECK(w.pack[i] < 0 || i < SLOT_HEAD || i >= SLOT_MORE); }
    CHECK(n0 + !w.magic.known[SPELL_KANO] == n1); /* and Otto's parchment */
    world_use(&w, 29, 1);
    FILE *f = fopen(path, "r+b");
    CHECK(f && !fseek(f, 5000, SEEK_SET) && fputc(77, f) == 77);
    if (f) fclose(f);
    CHECK(world_load(&w, path) == -1 && w.no == 1 && w.row == row);
    remove(path);
    world_close(&w);
    game_close(&g);
    if (!game_open(&g, argv[1])) { test_magic(&g); game_close(&g); }
    printf("%s\n", bad ? "FAILED" : "all rules ok");
    return bad != 0;
}
