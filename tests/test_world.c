/* Usage: test_world <game folder>. Plays the rules without a window. */
#include "../src/create.h"
#include "../src/ogsave.h"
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
    size_t n = (size_t)ftell(f) - 8 - sizeof(Story), tail = levels * sizeof(Level), keep = sizeof((World *)0)->item + sizeof((World *)0)->pack;
    size_t magic = version[6] == '4' ? sizeof(Magic) + sizeof(Fight) : version[6] == '3' ? sizeof(Magic) : 0, head = n - tail - keep - sizeof(Magic) - sizeof(Fight);
    uint8_t *b = malloc(n);
    rewind(f);
    size_t got = b ? fread(b, 1, n, f) : 0;
    fclose(f);
    if (got != n) { free(b); return -1; }
    keep += magic; /* 03 kept the spells, 04 the creatures too; none kept the time played */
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

/* Reads on until they wait for a question. */
static void listen(World *w) { for (int i = 0; i < 40 && w->talk.show && w->talk.show != TALK_ASK; i++) talk_next(w); }

/* Asks about everything until nothing new comes up. Returns how many questions. */
static int chat(World *w)
{
    int n = 0;
    for (; n < 80; n++) {
        int k = -1;
        listen(w);
        if (w->talk.show != TALK_ASK) break;
        for (int i = 0; i < TOPICS && k < 0; i++) k = w->talk.topic[i];
        if (k < 0) { talk_stop(w, 1); break; }
        if (!talk_word(w, k)) for (int i = 0; i < TOPICS; i++) if (w->talk.topic[i] == k) w->talk.topic[i] = -1; /* nothing to say */
    }
    while (w->talk.show) talk_stop(w, 1);
    return n;
}

static int in_pack(const World *w, int type)
{
    for (int i = 0; i < PACK_MAX; i++) if (w->pack[i] >= 0 && w->item[w->pack[i]].type == type) return i;
    return -1;
}

static int ask_otto(World *w)
{
    for (int i = 0; i < w->fight.count; i++) if (w->fight.c[i].id == 8) { talk_start(w, 8, i); break; }
    CHECK(w->talk.show && !(w->story.npc[8] & NPC_MET));
    CHECK(chat(w) > 1 && (w->story.npc[8] & NPC_MET) && w->story.var[2] == 2); /* 1 once given, 2 after the last question */
    return in_pack(w, 230);
}

/* Everybody in the game, twice: they must come to an end, and lose or double nothing. */
static void test_talk(Game *g)
{
    static World w;
    int all = 0;
    CHECK(world_open(&w, g) == 0);
    magic_starting_gear(&w);
    CHECK(talk_keyword(&w, "BRIG") == talk_keyword(&w, "brigands.") && talk_keyword(&w, "brigands") >= 0 && talk_keyword(&w, "qqqq") < 0 && talk_keyword(&w, "") < 0);
    CHECK(talk_keyword(&w, "on") >= 0 && talk_keyword(&w, "on") != talk_keyword(&w, "old"));
    world_go(&w, 1, 22, 24);
    for (int round = 0; round < 2; round++)
        for (int i = 0; i < w.fight.count; i++) {
            if (!creature_talks(&w, &w.fight.c[i]) || !creature_info(&w, w.fight.c[i].id)[0]) continue;
            talk_start(&w, w.fight.c[i].id, i);
            CHECK(w.talk.show);
            CHECK(chat(&w) < 80 && !w.talk.show);
            all++;
        }
    for (int id = 68; id < 120; id++) { talk_start(&w, id, -1); CHECK(chat(&w) < 80); }
    CHECK(all > 100);
    static uint8_t seen[ITEMS_MAX];
    int twice = 0;
    memset(seen, 0, sizeof seen);
    for (int k = 0; k < PACK_MAX; k++) if (w.pack[k] >= 0) { twice += seen[w.pack[k]]++ || !w.item[w.pack[k]].used; for (int it = w.item[w.pack[k]].inside; it >= 0; it = w.item[it].next) twice += seen[it]++ || !w.item[it].used; }
    CHECK(!twice);
    printf("%d conversations\n", all);
    world_close(&w);
}

/* Learns Kano the way a player does, then tries every door in the game. */
static void test_magic(Game *g)
{
    static World w;
    CHECK(world_open(&w, g) == 0);
    magic_starting_gear(&w);
    CHECK(w.magic.known[10] && !w.magic.known[SPELL_KANO] && w.pack[SLOT_RIGHT] >= 0);
    world_go(&w, 1, 22, 26);
    CHECK(level_walkable(w.levels[1], 22, 26));
    int slot = ask_otto(&w);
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

/* How fast the hero is. The original's own saves hold 2 for agility 15 or more, boots and a light load. */
static void test_speed(Game *g)
{
    CHECK(world_open(&w, g) == 0);
    for (int i = 0; i < PACK_MAX; i++) w.pack[i] = -1;
    Magic *m = &w.magic;
    m->attribute[STRENGTH] = 16; m->attribute[AGILITY] = 16; m->attribute[ENDURANCE] = 15;
    CHECK(hero_delay(&w) == 4 && hero_agility(&w) == 17); /* barefoot, with nothing to carry */
    w.pack[SLOT_FEET] = (int16_t)rules_new_item(&w, 35); CHECK(hero_delay(&w) == 3); /* sandals */
    w.pack[SLOT_FEET] = (int16_t)rules_new_item(&w, 36); CHECK(hero_delay(&w) == 2); /* leather boots */
    m->timer[T_SWIFT] = 1; CHECK(hero_delay(&w) == 1);
    m->timer[T_RAGE] = 1; CHECK(hero_delay(&w) == 1);
    m->timer[T_SWIFT] = m->timer[T_RAGE] = 0;
    m->attribute[AGILITY] = 12; CHECK(hero_delay(&w) == 3);
    m->attribute[AGILITY] = 6; CHECK(hero_delay(&w) == 6); /* 7 with the light load */
    m->attribute[AGILITY] = 12;
    m->attribute[ENDURANCE] = 7; CHECK(hero_delay(&w) == 5);
    m->attribute[ENDURANCE] = 15;
    /* too much to carry */
    int load = pack_weight(&w), n = 0;
    while (load < 170 && n < SHELF_MAX) { w.pack[n] = (int16_t)rules_new_item(&w, 26); load = pack_weight(&w); n++; }
    int over = (load - 160) / 20 + 1, agility = 12 - over;
    CHECK(load >= 160 && hero_agility(&w) == agility);
    CHECK(hero_delay(&w) == 5 - 2 + over + 1 + (agility < 10 ? 10 - agility : 0));
    /* What the panel sets beside a changed attribute */
    for (int i = 0; i < PACK_MAX; i++) w.pack[i] = -1;
    CHECK(hero_now(&w, AGILITY) == 13 && hero_normal(&w, AGILITY) == 12);
    w.fight.tired = 3; CHECK(hero_normal(&w, ENDURANCE) == 18 && hero_now(&w, ENDURANCE) == 15); w.fight.tired = 0;
    m->timer[POWER] = 1; CHECK(hero_normal(&w, POWER) == m->attribute[POWER] - 2); m->timer[POWER] = 0;
    m->timer[T_RAGE] = 1;
    CHECK(hero_normal(&w, STRENGTH) == 14 && hero_normal(&w, ENDURANCE) == 13 && hero_normal(&w, AGILITY) == 14);
    m->timer[T_RAGE] = 0;
    /* Attacks recover on the hero's turns: 6 turns of 2 clock ticks are 6 ticks here, of 4 are 12. */
    for (int i = 0; i < PACK_MAX; i++) w.pack[i] = -1;
    for (int d = 2; d <= 4; d += 2) {
        m->attribute[AGILITY] = 16;
        w.pack[SLOT_FEET] = (int16_t)(d == 2 ? rules_new_item(&w, 36) : -1);
        w.fight.cool[0] = 6;
        w.turn = 0;
        int ticks = 0;
        while (w.fight.cool[0] && ticks < 99) { world_tick(&w); ticks++; }
        CHECK(ticks == 3 * d);
    }
    world_close(&w);
}

/* Creatures and fighting, on level 1 with the mercenary at (7,9). */
static void test_fight(Game *g)
{
    CHECK(world_open(&w, g) == 0);
    Fight *f = &w.fight;
    int merc = -1, person = -1, bodies = 0, carried = 0;
    for (int i = 0; i < f->count; i++) {
        int r, c;
        creature_square(&f->c[i], &r, &c);
        CHECK(r >= 0 && c >= 0 && r < w.levels[f->c[i].level]->h && c < w.levels[f->c[i].level]->w);
        if (f->c[i].level == 1 && r == 7 && c == 9) merc = i;
        if (f->c[i].level == 1 && r == 22 && c == 26) person = i;
        bodies += f->c[i].hp <= 0;
        carried += f->c[i].items >= 0;
    }
    printf("%d creatures, %d of them bodies, %d carry something\n", f->count, bodies, carried);
    CHECK(f->count == 1350 && merc >= 0 && person >= 0 && bodies > 50 && carried > 50);
    Creature *c = &f->c[merc];
    int drop = rules_new_item(&w, 180);
    c->items = (int16_t)drop;
    CHECK(c->hp >= 29 && c->hp <= 38 && creature_person(&w, &f->c[person]));
    /* It finds the hero and hurts them. */
    world_go(&w, 1, 7, 10);
    level_light(w.levels[1], 7, 10);
    int health = w.magic.health, low;
    for (int i = 0; i < 600 && w.magic.health == health; i++) world_tick(&w);
    CHECK(w.magic.health < health);
    CHECK(attack_near(&w, merc));
    /* And the hero wins with a falchion, once they are patient. */
    magic_starting_gear(&w);
    w.magic.health = w.magic.health_max = 5000;
    int swings = 0, ticks = 0, exp = w.magic.exp;
    for (; c->hp > 0 && ticks < 5000; ticks++) { swings += attack_near(&w, merc) && hero_attack(&w, 0, 0, merc); world_tick(&w); }
    printf("mercenary: %d swings in %d ticks, hero lost %d, gained %d\n", swings, ticks, 5000 - (int)w.magic.health, (int)w.magic.exp - exp);
    CHECK(c->hp == 0 && swings > 2 && w.magic.exp > exp && c->live && c->items < 0);
    int r, k, found = 0;
    creature_square(c, &r, &k);
    for (int i = w.levels[1]->sq[r][k].items; i >= 0; i = w.item[i].next) found |= i == drop;
    CHECK(found);
    CHECK(w.item[w.pack[SLOT_RIGHT]].charges < 1000);
    /* People are left alone. */
    low = f->c[person].hp;
    w.small_pack = 1;
    f->cool[0] = 0;
    CHECK(hero_attack(&w, 0, 0, person) && f->c[person].hp == low && strstr(w.say, "violent"));
    /* A thrown weapon lands somewhere on the level, and is not lost. */
    int blade = w.pack[SLOT_RIGHT];
    f->cool[0] = 0;
    for (w.facing = 0; w.facing < 8 && !hero_attack(&w, 0, 2, -1); w.facing++) f->cool[0] = 0;
    CHECK(w.pack[SLOT_RIGHT] < 0);
    for (int i = 0; i < 100; i++) world_tick(&w);
    found = 0;
    for (int y = 0; y < w.levels[1]->h; y++)
        for (int x = 0; x < w.levels[1]->w; x++)
            for (int i = w.levels[1]->sq[y][x].items; i >= 0; i = w.item[i].next) found += i == blade;
    CHECK(found == 1);
    /* Every level runs for a while without trouble. */
    for (int l = 0; l < w.count; l++) {
        for (int i = 0; i < f->count; i++) {
            if (f->c[i].level != l || f->c[i].hp <= 0) continue;
            creature_square(&f->c[i], &r, &k);
            if (!level_walkable(w.levels[l], r, k)) continue;
            world_go(&w, l, r, k);
            level_light(w.levels[l], r, k);
            w.magic.health = 5000;
            break;
        }
        for (int i = 0; i < 1500; i++) world_tick(&w);
        for (int i = 0; i < f->count; i++) {
            if (!f->c[i].live || f->c[i].level != l) continue;
            creature_square(&f->c[i], &r, &k);
            CHECK(r >= 0 && k >= 0 && r < w.levels[l]->h && k < w.levels[l]->w);
        }
    }
    world_close(&w);
}

/* The original's own saves, if this copy of the game has any. */
static void original_saves(const char *folder)
{
    static OgSave s[OG_SLOTS];
    int n = og_list(folder, s, OG_SLOTS);
    printf("%d saves from the original\n", n);
    for (int i = 0; i < n; i++) {
        CHECK(og_load(&w, folder, s[i].slot) == 0);
        CHECK(w.story.name[0] && strlen(w.story.name) < HERO_NAME);
        CHECK(w.no == s[i].level && w.played == s[i].played && w.moved == 2);
        CHECK(level_walkable(w.levels[w.no], w.row, w.col) && w.levels[w.no]->known[w.row][w.col]);
        CHECK(((w.hx + 10) >> 5) == w.row && ((w.hy + 28) >> 5) == w.col);
        CHECK(w.magic.health > 0 && w.magic.health <= w.magic.health_max && w.magic.exp < w.fight.goal);
        CHECK(w.fight.goal == 500 << (w.fight.level - 1) || w.fight.level > 10);
        static uint8_t seen[ITEMS_MAX]; /* every item is in one place only */
        int twice = 0;
        memset(seen, 0, sizeof seen);
        for (int l = 0; l < w.count; l++)
            for (int k = 0; k < LEVEL_MAX * LEVEL_MAX; k++)
                for (int it = w.levels[l]->sq[k / LEVEL_MAX][k % LEVEL_MAX].items; it >= 0; it = w.item[it].next) twice += seen[it]++ || !w.item[it].used;
        for (int k = 0; k < w.fight.count; k++) for (int it = w.fight.c[k].items; it >= 0; it = w.item[it].next) twice += seen[it]++ || !w.item[it].used;
        for (int k = 0; k < PACK_MAX; k++) if (w.pack[k] >= 0) twice += seen[w.pack[k]]++ || !w.item[w.pack[k]].used;
        CHECK(!twice);
        for (int k = 0; k < 500; k++) world_tick(&w);
    }
    int no = w.no;
    CHECK(og_load(&w, "no such folder", 7) && w.no == no && w.count);
}

static int spend(Create *c)
{
    int gave = 0;
    for (int i = 0; i < ATTRIBUTES; i++, create_key(c, KEY_DOWN)) for (int k = 0; k < MOST; k++) { int was = c->pool; create_key(c, KEY_RIGHT); gave += was - c->pool; }
    return gave;
}

/* The ways to get attributes, both modes' screens from first to last, and what the hero then has. */
static void test_create(Game *g, const char *path)
{
    static World w;
    static uint8_t px[TALL_W * TALL_H], palette[768];
    static const int arms[] = { 97, 106, 103, 110 }, first[] = { 0, 10, 20, 30 };
    Screen s = { TALL_W, TALL_H, px };
    uint32_t seed = 5;
    Person p = { .name = "" };
    CHECK(g->face_count == 42 && g->ready_count == 3);
    for (int i = 0; i < 2000; i++) {
        int pool = person_roll(&p, i % 3, &seed), low = MOST, high = 0;
        for (int k = 0; k < ATTRIBUTES; k++) { if (p.attribute[k] < low) low = p.attribute[k]; if (p.attribute[k] > high) high = p.attribute[k]; }
        CHECK(i % 3 == BY_CHANCE ? !pool && low >= 5 && high <= 20 : i % 3 == BY_POOL ? !high && pool >= 28 && pool <= 140 : low >= 2 && high <= 10 && pool >= 14 && pool <= 70);
    }
    Hud hud;
    CHECK(hud_open(&hud, g) == 0);
    for (int run = 0; run < 24; run++) {
        Create c;
        int classic = run < 12, magic = run % 4, weapon = (run / 2) % 4;
        CHECK(create_open(&c, g, &hud, classic, (uint32_t)run) == 0);
        s.h = create_height(&c);
        if (classic) {
            int seen = 0;
            CHECK(c.step == STEP_TITLE);
            create_key(&c, KEY_ENTER);
            for (int n = 0; n < 4000 && c.step != STEP_FACE; n++) { create_draw(&c, &s, palette); create_tick(&c, 0.05); }
            CHECK(c.step == STEP_FACE);
            create_key(&c, run % 2 ? KEY_LEFT : KEY_RIGHT);
            CHECK(c.who.face == (run % 2 ? 41 : 1));
            create_mouse(&c, 160, 70);
            create_click(&c, 0);
            create_key(&c, KEY_ENTER);
            CHECK(c.step == STEP_NAME);
            create_type(&c, " Ad%*a");
            create_type(&c, "xx");
            create_key(&c, KEY_BACK);
            create_draw(&c, &s, palette);
            create_key(&c, KEY_ENTER);
            CHECK(!strcmp(c.who.name, "Adax"));
            create_key(&c, KEY_ESCAPE);
            CHECK(c.step == STEP_WAY);
            create_draw(&c, &s, palette);
            create_key(&c, "rab"[run % 3]);
            CHECK(c.step == STEP_POINTS);
            create_draw(&c, &s, palette);
            if (run % 3) {
                int pool = c.pool;
                create_key(&c, 'k');
                CHECK(c.step == STEP_POINTS); /* not while there are points */
                CHECK(spend(&c) == pool - c.pool);
                if (c.pool) for (int i = 0; i < ATTRIBUTES; i++) CHECK(c.who.attribute[i] == MOST);
                for (int i = 0; i < ATTRIBUTES; i++) create_key(&c, KEY_UP);
                create_key(&c, KEY_LEFT);
                CHECK(c.pool > 0);
                create_key(&c, KEY_RIGHT);
            }
            create_key(&c, 'k');
            for (; c.step != STEP_WEAPON && seen < 20; seen++) { create_draw(&c, &s, palette); create_key(&c, KEY_ENTER); }
            for (int i = 0; i < weapon; i++) create_key(&c, KEY_RIGHT);
            create_draw(&c, &s, palette);
            create_key(&c, KEY_ENTER);
            create_draw(&c, &s, palette);
            create_key(&c, KEY_ENTER);
            CHECK(c.step == STEP_MAGIC);
            for (int i = 0; i < magic; i++) create_key(&c, KEY_DOWN);
            create_draw(&c, &s, palette);
            create_key(&c, KEY_ENTER);
            CHECK(!c.result);
            create_draw(&c, &s, palette);
            create_key(&c, KEY_ENTER);
        } else {
            CHECK(c.step == STEP_SHEET);
            create_draw(&c, &s, palette);
            for (int i = 0; i < 2; i++) create_key(&c, KEY_BEFORE); /* round to Begin */
            create_key(&c, KEY_ENTER);
            CHECK(!c.result && c.pool > 0);
            for (int i = 0; i < 2; i++) create_key(&c, KEY_NEXT);
            c.who.magic = (uint8_t)magic;
            c.who.weapon = (uint8_t)weapon;
            for (int y = 0; y < SHEET_H; y += 3) for (int x = 0; x < TALL_W; x += 5) { create_mouse(&c, x, y); create_draw(&c, &s, palette); }
            for (int i = 0; i < ATTRIBUTES; i++) for (int k = 0; k < 25; k++) { create_mouse(&c, 202, 94 + 11 * i); create_click(&c, 0); }
            create_mouse(&c, 260, 185);
            create_click(&c, 0);
        }
        CHECK(c.result == CREATE_DONE && c.who.name[0] && c.who.magic == magic && c.who.weapon == weapon);
        CHECK(world_open(&w, g) == 0);
        hero_make(&w, &c.who);
        CHECK(w.item[w.pack[SLOT_RIGHT]].type == arms[weapon] && w.magic.known[first[magic]] && w.magic.skill[magic] == 1 && w.fight.skill[weapon] == 1);
        CHECK(w.magic.skill[(magic + 1) % 4] == 0 && w.fight.skill[(weapon + 1) % 4] == 0);
        CHECK(w.magic.health == 20 + c.who.attribute[STRENGTH] + c.who.attribute[ENDURANCE]);
        int arrows = 0;
        if (weapon == MISSILES) for (int i = w.item[w.pack[SLOT_BACK]].inside; i >= 0; i = w.item[i].next) arrows++;
        CHECK(arrows == (weapon == MISSILES ? 4 : 0));
        CHECK(hero_portrait(&w) == c.who.face && w.story.portrait != w.story.twin);
        if (run % 12 == 3) {
            Story was = w.story;
            CHECK(world_save(&w, path) == 0);
            memset(&w.story, 0, sizeof w.story);
            CHECK(world_load(&w, path) == 0 && !memcmp(&was, &w.story, sizeof was));
            remove(path);
        }
        world_close(&w);
        create_close(&c);
    }
    hud_close(&hud);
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
    for (int i = 0; i < w.fight.count; i++) creature_hurt(&w, i, 9999, 0, HIT_WEAPON, 1); /* some carry the keys */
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
    w.played = 4000;
    CHECK(world_save(&w, path) == 0);
    static Level before; before = *w.levels[1];
    world_close(&w);
    CHECK(world_open(&w, &g) == 0 && world_load(&w, path) == 0);
    CHECK(w.no == 1 && w.row == row && w.col == col && pack_weight(&w) == load && w.played == 4000);
    CHECK(!memcmp(before.tile, w.levels[1]->tile, sizeof before.tile) && !memcmp(before.sq, w.levels[1]->sq, sizeof before.sq));
    int n0 = 0, n1 = 0;
    for (int i = 0; i < PACK_MAX; i++) n0 += w.pack[i] >= 0;
    int worn = w.pack[SLOT_BODY];
    CHECK(old_save(path, w.count, "RESUM04") == 0 && world_load(&w, path) == 0 && w.played == 0 && w.fight.count == 1350);
    CHECK(world_save(&w, path) == 0);
    CHECK(old_save(path, w.count, "RESUM03") == 0 && world_load(&w, path) == 0 && w.fight.count == 1350 && w.magic.known[10] == 0);
    CHECK(world_save(&w, path) == 0);
    CHECK(old_save(path, w.count, "RESUM02") == 0 && world_load(&w, path) == 0 && w.pack[SLOT_BODY] == worn);
    CHECK(w.magic.points_max == 50 && world_load(&w, path) == 0);
    n0 = 0;
    for (int i = 0; i < PACK_MAX; i++) n0 += w.pack[i] >= 0;
    w.story.var[5] = 7;
    CHECK(world_save(&w, path) == 0);
    w.story.var[5] = 0;
    CHECK(world_load(&w, path) == 0 && w.story.var[5] == 7 && w.story.name[0]);
    CHECK(world_save(&w, path) == 0 && old_save(path, w.count, "RESUM01") == 0);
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
    if (!game_open(&g, argv[1])) { test_talk(&g); test_magic(&g); test_speed(&g); test_fight(&g); test_create(&g, path); game_close(&g); }
    if (!game_open(&g, argv[1])) { if (world_open(&w, &g) == 0) original_saves(argv[1]); world_close(&w); game_close(&g); }
    printf("%s\n", bad ? "FAILED" : "all rules ok");
    return bad != 0;
}
