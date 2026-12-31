/* Resummoning: window, controls and the walk-around loop. */
#define _XOPEN_SOURCE 700
#include "world.h"
#include "rules.h"
#include "ui.h"
#include "hud.h"
#include <SDL.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

enum { MAX_ZOOM = 16 };

/* The original moves the hero 8 pixels each turn, along whichever screen axis is longer.
 * Turns come every hero_delay ticks of its clock; the rules here run on every second tick. */
#define TICK_RATE (CLOCK_RATE / 20.0)
#define STEP_PIXELS 8.0
#ifdef TEST_BUILD
#define RUN_FACTOR 1.75   /* Shift to run: for testing only, players move at the original's speed */
#endif
#define BODY 0.19         /* half the hero's footprint, in squares */

/* Modern: a creature on its way between two places its turns put it. left and len are rules ticks. */
typedef struct { int16_t x, y, from_x, from_y; float left, len; uint8_t frame, from_frame; } Glide;

enum { QUICK = 4 };

typedef struct {
    Game game;
    World world;
    Ui ui;
    Hero hero;
    double row, col;                      /* exact position in squares; .0 is a square's middle */
    double walked, idle;                  /* pixels walked, seconds since the last step */
    double cam_x, cam_y;                  /* world pixel in the middle of the window */
    int16_t path[LEVEL_MAX * LEVEL_MAX];  /* click-to-move route, last square first */
    int path_len;
    double hold;                          /* seconds until a held click aims again */
    Uint32 wheel_at;                      /* when the wheel may zoom again */
    int zoom_by;                          /* player's change from the automatic zoom */
    int zoom, map_open, full;
    int hud_lines;                        /* world pixels hidden by the panel at rest (Modern) */
    int view_w, view_h, view_x, view_y;   /* world pixels shown, and where on the window */
    int classic;                          /* setting */
    double beat, gate_beat;               /* time left over from the last tick */
    int want, want_row, want_col;         /* what to use on arrival, a USE_ value */
    Hud hud;
    SDL_Texture *panel, *memo;
    int memo_open, memo_n;                /* memorising a spell, and the signs so far */
    uint8_t memo_sign[SPELL_LEN];
    double lift, lift_to, slide_beat;     /* panel lines raised above the smallest size */
    double slide_was;
    int sliding, slide_from;              /* dragging the panel by its top edge */
    int menu_open, menu_at;
    int drag, drag_x, drag_y;             /* pack slot being carried, or -1, and where it was picked up */
    int mx, my;                           /* mouse, in window pixels */
    char toast[512], page[512];           /* passing message; sign being read */
    double toast_left;
    int keep;                             /* write saves and settings */
    int quit;
    int target, target_button;            /* creature being fought (Modern), or -1, and which attack */
    double chase;                         /* seconds until the route to it is found again */
    int fire;                             /* mouse button held to fight with (Modern), or 0 */
    int throwing, throw_dir;              /* aiming a throw: hand + 1. Direction once let go, or -1 */
    int last_spell, aim;                  /* class cast last; where a spell being cast will go, or -1 */
    int quick[QUICK];                     /* object type in each quick slot, 0 for none */
    double lift_was;                      /* where the panel was before [ or ] */
    Image big;                            /* the original's large lettering, for what skulls say */
    uint8_t big_w[128];
    int about;                            /* V: which of the original's three lines is next, or 0 */
    int packing, pack_at;                 /* Classic: the keys move the pointer over the pack, and the slot it is on */
    double since_save;
    Glide glide[CREATURES_MAX];
    int glide_level;                      /* the level they were last worked out for */
    int slant;                            /* last direction made with two keys, or -1 */
    Uint32 slant_at;
    int trace;                            /* testing: print position, facing and view each frame */
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    Screen scr;
} App;

/* Row and column step for each facing, clockwise from screen up-left. */
static const int8_t face_step[8][2] = { {-1,0}, {-1,1}, {0,1}, {1,1}, {1,0}, {1,-1}, {0,-1}, {-1,-1} };

static Level *lv_of(App *a) { return world_level(&a->world); }

static void config_file(char *out, size_t n, const char *name)
{
    char *p = SDL_GetPrefPath("Resummoning", "Resummoning");
    snprintf(out, n, "%s%s", p ? p : "", name);
    SDL_free(p);
}

static void config_path(char *out, size_t n) { config_file(out, n, "gamefolder.txt"); }

static void load_settings(App *a)
{
    char path[1200], line[80];
    int v;
    config_file(path, sizeof path, "settings.txt");
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "classic=%d", &v) == 1) a->classic = v != 0;
        else if (sscanf(line, "fullscreen=%d", &v) == 1) a->full = v != 0;
        else if (!strncmp(line, "quick=", 6)) {
            int q[QUICK];
            if (sscanf(line + 6, "%d %d %d %d", q, q + 1, q + 2, q + 3) == QUICK)
                for (int i = 0; i < QUICK; i++) a->quick[i] = q[i] > 0 && q[i] < 256 ? q[i] : 0;
        }
    }
    fclose(f);
}

static void save_settings(const App *a)
{
    char path[1200];
    if (!a->keep) return;
    config_file(path, sizeof path, "settings.txt");
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "classic=%d\nfullscreen=%d\nquick=%d %d %d %d\n", a->classic, a->full, a->quick[0], a->quick[1], a->quick[2], a->quick[3]);
    fclose(f);
}

static void toast(App *a, const char *s)
{
    snprintf(a->toast, sizeof a->toast, "%s", s);
    a->toast_left = 2.5 + (double)strlen(s) * 0.05;
}

static int save_game(App *a, const char *name)
{
    char path[1200];
    if (!a->keep || a->world.fight.dead) return -1;
    config_file(path, sizeof path, name);
    int bad = world_save(&a->world, path);
    if (bad) toast(a, "The game could not be saved.");
    return bad;
}

static int load_folder(char *out, size_t n)
{
    char path[1200];
    config_path(path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t k = fread(out, 1, n - 1, f);
    fclose(f);
    while (k && (out[k - 1] == '\n' || out[k - 1] == '\r')) k--;
    out[k] = 0;
    return k > 0;
}

static void save_folder(const char *folder)
{
    char path[1200];
#ifdef _WIN32
    char full[1024];
    if (_fullpath(full, folder, sizeof full)) folder = full;
#else
    char full[PATH_MAX];
    if (realpath(folder, full)) folder = full;
#endif
    config_path(path, sizeof path);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fputs(folder, f);
    fclose(f);
}

/* Lets the player pick the folder. On other systems, drop it on the window. */
static int ask_folder(App *a, char *out, size_t n, const char *why)
{
    char msg[600];
    snprintf(msg, sizeof msg, "%s%sResummoning needs your own copy of The Summoning (version 1.2).\n"
             "Choose the folder that contains RESOURCE, LEVELS and CODE.2.", why ? why : "", why ? "\n\n" : "");
#ifdef _WIN32
    if (MessageBoxA(NULL, msg, "Resummoning", MB_OKCANCEL | MB_ICONINFORMATION) != IDOK) return 0;
    BROWSEINFOA bi;
    memset(&bi, 0, sizeof bi);
    bi.lpszTitle = "Folder with your copy of The Summoning";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    CoInitialize(NULL);
    LPITEMIDLIST id = SHBrowseForFolderA(&bi);
    char path[MAX_PATH] = "";
    int ok = id && SHGetPathFromIDListA(id, path);
    if (id) CoTaskMemFree(id);
    CoUninitialize();
    if (!ok) return 0;
    snprintf(out, n, "%s", path);
    (void)a;
    return 1;
#else
    strncat(msg, "\n\nDrop that folder onto the window, or start with: resummoning <folder>", sizeof msg - strlen(msg) - 1);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Resummoning", msg, a->win);
    SDL_Event e;
    while (SDL_WaitEvent(&e)) {
        if (e.type == SDL_QUIT) return 0;
        if (e.type == SDL_DROPFILE) {
            snprintf(out, n, "%s", e.drop.file);
            SDL_free(e.drop.file);
            return 1;
        }
    }
    return 0;
#endif
}

static void relight(App *a)
{
    level_light(lv_of(a), a->world.row, a->world.col);
    level_shape(lv_of(a), &a->game.walls);
    a->world.dirty = 0;
}

/* Tells the rules exactly where the hero stands. */
static void stand(App *a)
{
    a->world.hx = (int)floor(a->row * 32 + 0.5) + 8;
    a->world.hy = (int)floor(a->col * 32 + 0.5) - 8;
}

/* Puts the hero on screen where the rules say they are. */
static void place(App *a)
{
    World *w = &a->world;
    int new_level = w->moved == 2;
    w->moved = 0;
    a->hero = (Hero){ .row = w->row, .col = w->col, .facing = a->hero.facing, .step = 1, .body = BARE_BODY, .helm = BARE_HEAD };
    a->row = w->row;
    a->col = w->col;
    a->path_len = 0;
    a->want = USE_NONE;
    a->target = a->aim = -1;
    a->throwing = 0;
    stand(a);
    a->cam_x = square_x(w->row, w->col) + 16;
    a->cam_y = square_y(w->row, w->col) + 16;
    relight(a);
    if (!new_level) return;
    char title[80];
    snprintf(title, sizeof title, "Resummoning - level %d", w->no);
    SDL_SetWindowTitle(a->win, title);
}

/* Shows whatever the rules just did. */
static void settle(App *a)
{
    World *w = &a->world;
    if (w->moved) {
        int new_level = w->moved == 2;
        place(a);
        if (new_level) save_game(a, "auto.sav");
    } else if (w->dirty) relight(a);
    if (w->say[0]) { toast(a, w->say); w->say[0] = 0; }
}

static const World *walls_of; /* for open_square() */

static int new_game(App *a)
{
    world_close(&a->world);
    if (world_open(&a->world, &a->game)) return -1;
    a->world.small_pack = a->classic;
    a->drag = -1;
    walls_of = &a->world;
    magic_starting_gear(&a->world);
    world_go(&a->world, a->game.start_level, a->game.start_row, a->game.start_col);
    a->world.moved = 2;
    a->hero.facing = 1;
    place(a);
    return 0;
}

static int load_game(App *a, const char *name)
{
    char path[1200];
    config_file(path, sizeof path, name);
    if (world_load(&a->world, path)) return -1;
    a->page[0] = 0;
    a->drag = -1;
    place(a);
    return 0;
}

/* Can the hero stand here? */
static int open_square(const Level *lv, int r, int c) { return level_walkable(lv, r, c) && !world_blocked(walls_of, r, c); }

/* Diagonal steps may not cut wall corners. */
static int can_step(const Level *lv, int r, int c, int d)
{
    int dr = face_step[d][0], dc = face_step[d][1];
    if (!open_square(lv, r + dr, c + dc)) return 0;
    return !dr || !dc || (open_square(lv, r + dr, c) && open_square(lv, r, c + dc));
}

/* Is the hero's footprint clear at this exact position? */
static int fits(const Level *lv, double row, double col)
{
    for (int i = 0; i < 4; i++)
        if (!open_square(lv, (int)floor(row + (i & 1 ? BODY : -BODY) + 0.5), (int)floor(col + (i & 2 ? BODY : -BODY) + 0.5)))
            return 0;
    return 1;
}

/* Would the hero run into somebody at this exact position? */
static int crowded(App *a, double row, double col)
{
    int x = (int)floor(row * 32 + 0.5) + 8, y = (int)floor(col * 32 + 0.5) - 8;
    World *w = &a->world;
    if (monsters_at(w, x, y) >= 0) return 1;
    if (!a->classic || monsters_body(w, x, y) < 0) return 0; /* Modern steps over bodies */
    monsters_push(w, x, y, x - w->hx, y - w->hy);
    return monsters_body(w, x, y) >= 0;
}

static uint8_t taken[LEVEL_MAX][LEVEL_MAX]; /* a bit for each direction somebody stands in the way of */

static void find_taken(App *a)
{
    const World *w = &a->world;
    const Level *lv = lv_of(a);
    memset(taken, 0, sizeof taken);
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        if (!c->live || c->level != w->no || c->hp <= 0) continue;
        int row, col;
        creature_square(c, &row, &col);
        for (int r = row - 2; r <= row + 2; r++)
            for (int k = col - 2; k <= col + 2; k++)
                for (int d = 0; d < 8 && r >= 0 && k >= 0 && r < lv->h && k < lv->w; d++)
                    for (int t = 8; t <= 32; t += 8)
                        if (creature_touches(c, r * 32 + 8 + face_step[d][0] * t, k * 32 - 8 + face_step[d][1] * t)) taken[r][k] |= (uint8_t)(1 << d);
    }
}

/* Places a route avoids unless the player points at them. */
static int hazard(const Level *lv, int r, int c)
{
    int t = lv->tile[r][c], f = lv->sq[r][c].flags;
    return (f & SQ_LINK) && (t == 0x26 || (t == 0x24 && (f & SQ_ACTIVE)));
}

/* The hero is only drawn walking in eight directions, so only walk in those.
 * Next straight piece of the way to (row, col): the diagonal part first. */
static void leg_to(double row, double col, double to_row, double to_col, double *dr, double *dc)
{
    *dr = to_row - row;
    *dc = to_col - col;
    double x = fabs(*dr), y = fabs(*dc);
    if (x < 1e-6) *dr = x = 0;
    if (y < 1e-6) *dc = y = 0;
    if (x == 0 || y == 0 || fabs(x - y) < 1e-6) return;
    double k = x < y ? x : y;
    *dr = *dr > 0 ? k : -k;
    *dc = *dc > 0 ? k : -k;
}

static double leg_pixels(double dr, double dc) { return fmax(fabs(dc - dr) * 32, fabs(dc + dr) * 16); }

static int leg_facing(double dr, double dc) { return (int)floor(atan2(dc, -dr) / (M_PI / 4) + 0.5) & 7; }

static int turn(int a, int b) { int d = (a - b) & 7; return d > 4 ? 8 - d : d; }

enum { TURN_COST = 6 }; /* pixels of detour worth taking to avoid turning by an eighth */

/* Pixels to walk from the hero's exact position to a square's middle, or -1 if something is in the way. */
static int first_cost(App *a, int row, int col, int *facing)
{
    double r = a->row, c = a->col, dr, dc, cost = 0;
    *facing = a->hero.facing;
    for (int leg = 0; leg < 2; leg++) {
        leg_to(r, c, row, col, &dr, &dc);
        double px = leg_pixels(dr, dc);
        if (px == 0) break;
        int n = (int)(px / 4) + 1, f = leg_facing(dr, dc);
        for (int i = 1; i <= n; i++) if (!fits(lv_of(a), r + dr * i / n, c + dc * i / n)) return -1;
        cost += px + turn(*facing, f) * TURN_COST;
        *facing = f;
        r += dr;
        c += dc;
    }
    return (int)(cost + 0.5);
}

/* Walks to the square, or to the reachable one nearest to it, by the quickest route with few turns. */
static void route_to(App *a, int row, int col)
{
    enum { CELLS = LEVEL_MAX * LEVEL_MAX, STATES = CELLS * 8 };
    static int32_t cost[STATES], from[STATES], queue[STATES];
    static uint8_t queued[STATES];
    const Level *lv = lv_of(a);
    int head = 0, count = 0, goal = -1, best = INT_MAX, best_cost = INT_MAX;
    for (int i = 0; i < STATES; i++) cost[i] = INT_MAX;
    memset(queued, 0, sizeof queued);
    a->path_len = 0;
    find_taken(a);
    for (int d = -1; d < 8; d++) { /* start through this square's middle or straight to a neighbour's */
        int r = a->hero.row, c = a->hero.col, f;
        if (d >= 0) {
            if (!can_step(lv, r, c, d) || (taken[r][c] >> d & 1)) continue;
            r += face_step[d][0];
            c += face_step[d][1];
            if ((r != row || c != col) && hazard(lv, r, c)) continue;
        }
        int k = first_cost(a, r, c, &f);
        if (k < 0) continue;
        int at = (r * LEVEL_MAX + c) * 8 + f;
        if (k >= cost[at]) continue;
        cost[at] = k;
        from[at] = -1;
        if (!queued[at]) { queued[at] = 1; queue[(head + count++) % STATES] = at; }
    }
    while (count) {
        int at = queue[head], cell = at / 8, r = cell / LEVEL_MAX, c = cell % LEVEL_MAX;
        head = (head + 1) % STATES;
        count--;
        queued[at] = 0;
        for (int d = 0; d < 8; d++) {
            if (!can_step(lv, r, c, d) || (taken[r][c] >> d & 1)) continue;
            int nr = r + face_step[d][0], nc = c + face_step[d][1], to = (nr * LEVEL_MAX + nc) * 8 + d;
            if ((nr != row || nc != col) && hazard(lv, nr, nc)) continue;
            int k = cost[at] + (int)leg_pixels(face_step[d][0], face_step[d][1]) + turn(at & 7, d) * TURN_COST;
            if (k >= cost[to]) continue;
            cost[to] = k;
            from[to] = at;
            if (!queued[to]) { queued[to] = 1; queue[(head + count++) % STATES] = to; }
        }
    }
    for (int i = 0; i < STATES; i++) {
        if (cost[i] == INT_MAX) continue;
        int r = i / 8 / LEVEL_MAX, c = i / 8 % LEVEL_MAX, away = (r - row) * (r - row) + (c - col) * (c - col);
        if (!lv->seen[r][c] || away > best || (away == best && cost[i] >= best_cost)) continue;
        best = away;
        best_cost = cost[i];
        goal = i;
    }
    for (int at = goal; at >= 0 && a->path_len < CELLS; at = from[at]) a->path[a->path_len++] = (int16_t)(at / 8);
}

/* Direction held on the keyboard, or -1. Keys are screen directions. In Classic the letters have the original's uses. */
static int held_direction(const App *a)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    int wasd = !a->classic;
    int x = ((wasd && k[SDL_SCANCODE_D]) || k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_KP_6]) -
            ((wasd && k[SDL_SCANCODE_A]) || k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_KP_4]);
    int y = ((wasd && k[SDL_SCANCODE_S]) || k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_KP_2]) -
            ((wasd && k[SDL_SCANCODE_W]) || k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_KP_8]);
    if (k[SDL_SCANCODE_KP_7]) { x = -1; y = -1; }
    if (k[SDL_SCANCODE_KP_9]) { x = 1; y = -1; }
    if (k[SDL_SCANCODE_KP_1]) { x = -1; y = 1; }
    if (k[SDL_SCANCODE_KP_3]) { x = 1; y = 1; }
    /* up-right on screen is one row up: facing 0, then clockwise */
    static const int8_t dir[3][3] = { { 6, 7, 0 }, { 5, -1, 1 }, { 4, 3, 2 } };
    return dir[y + 1][x + 1];
}

/* The hero leans against (row, col): archways and ladders lead somewhere. */
static int lean(App *a, double dr, double dc)
{
    int r = (int)floor(a->row + dr * (BODY + 0.1) + 0.5), c = (int)floor(a->col + dc * (BODY + 0.1) + 0.5);
    if (r == a->hero.row && c == a->hero.col) return 0;
    return world_push(&a->world, r, c, (int)dr, (int)dc);
}

/* Moves up to (dr, dc) squares, sliding along walls. Returns 1 if it moved. */
static int walk(App *a, double dr, double dc, int keys)
{
    const Level *lv = lv_of(a);
    int moved = 0, r = a->hero.row, c = a->hero.col;
    if (!fits(lv, a->row, a->col)) { /* a gate closed beside the hero: step clear of it */
        double k = 0.1;
        a->row += fmax(-k, fmin(k, r - a->row));
        a->col += fmax(-k, fmin(k, c - a->col));
        return 1;
    }
    if (dr != 0) {
        if (fits(lv, a->row + dr, a->col) && !crowded(a, a->row + dr, a->col)) { a->row += dr; stand(a); moved = 1; }
        else if (keys && lean(a, dr > 0 ? 1 : -1, 0)) return 1;
    }
    if (dc != 0) {
        if (fits(lv, a->row, a->col + dc) && !crowded(a, a->row, a->col + dc)) { a->col += dc; stand(a); moved = 1; }
        else if (keys && lean(a, 0, dc > 0 ? 1 : -1)) return 1;
    }
    /* The original climbs a ladder as soon as the hero touches it. */
    if (keys && moved && (lv->sq[r][c].flags & SQ_THING) && level_thing(lv, r, c)->kind == THING_LADDER &&
        hypot(a->row - r, a->col - c) < 0.2) world_push(&a->world, r, c, 0, 0);
    return moved;
}

/* Can the hero reach (r, c) from here? */
static int in_reach(App *a, int r, int c)
{
    int dr = r - a->hero.row, dc = c - a->hero.col;
    if (abs(dr) > 1 || abs(dc) > 1) return 0;
    if (!dr || !dc) return 1;
    return open_square(lv_of(a), a->hero.row + dr, a->hero.col) || open_square(lv_of(a), a->hero.row, a->hero.col + dc);
}

static void use(App *a, int r, int c)
{
    int kind = world_use_kind(&a->world, r, c);
    a->want = USE_NONE;
    if (r != a->hero.row || c != a->hero.col) {
        double dr = r - a->row, dc = c - a->col;
        a->hero.facing = (int)floor(atan2(dc, -dr) / (M_PI / 4) + 0.5) & 7;
    }
    world_use(&a->world, r, c);
    if (kind == USE_SIGN) {
        snprintf(a->page, sizeof a->page, "%s", a->world.say);
        a->world.say[0] = 0;
    }
    settle(a);
}

/* Walks `pixels` along the held direction or the route. */
/* Fingers never leave two keys at the same instant: for a moment after one is let
 * go the hero keeps their slant, or they would always end up facing sideways. */
static int steady_direction(App *a)
{
    int d = held_direction(a);
    Uint32 now = SDL_GetTicks();
    if (a->classic || d < 0) { a->slant = -1; return d; }
    if (d % 2 == 0) { a->slant = d; a->slant_at = now; } /* two keys */
    else if (a->slant >= 0 && now - a->slant_at < 90 && ((d - a->slant) & 7) % 6 == 1) return a->slant;
    return d;
}

/* ---- Fighting ---- */

static int facing_to(const App *a, const Creature *c)
{
    return leg_facing(c->x - a->world.hx, c->y - a->world.hy);
}

/* The closest enemy the hero can reach from here, or -1. */
static int close_enemy(const App *a)
{
    const World *w = &a->world;
    int best = -1, least = 1 << 30;
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        if (!(c->flags & C_HOSTILE) || !attack_near(w, i)) continue;
        int d = abs(c->x - w->hx) + abs(c->y - w->hy) + turn(a->hero.facing, facing_to(a, c)) * 4;
        if (d < least) { least = d; best = i; }
    }
    return best;
}

/* The hand to fight with: a weapon that is ready, else the one that will be; fists only without a weapon. */
static int best_hand(const World *w, int button)
{
    int found = -1;
    for (int pass = 0; pass < 2; pass++)
        for (int h = 0; h < 2; h++) {
            int act = attack_action(w, h, button), it = w->pack[h ? SLOT_LEFT : SLOT_RIGHT];
            if (act == 255 || (it >= 0 && act < 100)) continue;
            int weapon = it >= 0 && act >= 110;
            if (pass == 0 ? !weapon : found >= 0) continue;
            if (found < 0 || (w->fight.cool[found] && !w->fight.cool[h])) found = h;
        }
    return found;
}

static void attack(App *a, int hand, int button, int target)
{
    if (target < 0 && !a->classic && button < 2) target = close_enemy(a);
    if (target >= 0) a->hero.facing = a->world.facing = facing_to(a, &a->world.fight.c[target]);
    if (hero_attack(&a->world, hand, button, target)) a->path_len = 0;
    settle(a);
}

/* A bow needs a clear line in one of the eight directions. Returns that facing, or -1. */
static int clear_shot(App *a, const Creature *c)
{
    int ex = c->x - a->world.hx, ey = c->y - a->world.hy, f = facing_to(a, c), n = (abs(ex) > abs(ey) ? abs(ex) : abs(ey)) / 8;
    if (abs(ex) > 11 && abs(ey) > 11 && abs(abs(ex) - abs(ey)) > 13) return -1;
    if (n > 40 || !monsters_seen(&a->world, c)) return -1;
    for (int i = 1; i < n; i++)
        if (!open_square(lv_of(a), (a->world.hx + 8 + ex * i / n) >> 5, (a->world.hy + 24 + ey * i / n) >> 5)) return -1;
    return f;
}

/* A hand whose weapon or shield does magic with its second attack, or -1. */
static int magic_hand(const World *w)
{
    for (int h = 0; h < 2; h++) {
        int it = w->pack[h ? SLOT_LEFT : SLOT_RIGHT], act = attack_action(w, h, 1);
        if (it >= 0 && act > 10 && act < 100 && !item_usable(w, it)) return h;
    }
    return -1;
}

static int throw_slot(const App *a) { return a->throwing == 2 ? SLOT_LEFT : SLOT_RIGHT; }

/* Modern: Q was let go. Waits for the hand, then throws and takes the next of the same from the pack. */
static void throw_now(App *a)
{
    World *w = &a->world;
    int slot = throw_slot(a), it = w->pack[slot];
    if (a->throwing && it < 0) a->throwing = 0;
    if (!a->throwing || a->throw_dir < 0 || w->fight.cool[a->throwing - 1]) return;
    int type = w->item[it].type;
    a->hero.facing = w->facing = a->throw_dir;
    attack(a, a->throwing - 1, 2, -1);
    a->throwing = 0;
    for (int i = 0; i < PACK_MAX && w->pack[slot] < 0; i++)
        if ((i < SLOT_HEAD || i >= SLOT_MORE) && w->pack[i] >= 0 && w->item[w->pack[i]].type == type) world_place(w, i, slot);
}

static int pick_creature(App *a);

/* Walks up to the chosen creature and keeps hitting it. */
static void fight_on(App *a, double dt)
{
    World *w = &a->world;
    throw_now(a);
    if (a->fire && a->target < 0) { /* the button is still down: on to whoever is under the mouse */
        int t = pick_creature(a);
        if (t >= 0 && (w->fight.c[t].flags & C_HOSTILE)) { a->target = t; a->target_button = a->fire == SDL_BUTTON_RIGHT; a->chase = 0; }
    }
    if (!a->classic && a->target < 0 && !a->path_len && SDL_GetKeyboardState(NULL)[SDL_SCANCODE_SPACE] && w->fight.cool[0] + w->fight.cool[1] < 60) {
        int t = close_enemy(a), hand = best_hand(w, 0);
        if (t >= 0 && hand >= 0 && !w->fight.cool[hand]) attack(a, hand, 0, t);
    }
    if (a->target < 0) return;
    Creature *c = &w->fight.c[a->target];
    if (!c->live || c->hp <= 0 || c->level != w->no || a->classic) { a->target = -1; a->path_len = 0; return; }
    int hand = best_hand(w, a->target_button), bow = 0;
    if (hand < 0) hand = best_hand(w, a->target_button = 0);
    if (hand < 0) { a->target = -1; return; }
    bow = attack_action(w, hand, a->target_button) / 10 == 12;
    int shot = bow ? clear_shot(a, c) : -1;
    if (shot >= 0 || (!bow && attack_near(w, a->target))) {
        a->path_len = 0;
        a->hero.facing = w->facing = facing_to(a, c);
        if (w->fight.cool[hand]) return;
        if (!hero_attack(w, hand, a->target_button, a->target)) a->target = -1;
        settle(a);
        return;
    }
    if (held_direction(a) >= 0 || (a->chase -= dt) > 0) return;
    a->chase = 0.25;
    int row, col;
    creature_square(c, &row, &col);
    route_to(a, row, col);
}

/* The last few steps: straight at the creature. */
static int close_in(App *a, double pixels)
{
    if (a->target < 0 || a->path_len || attack_near(&a->world, a->target)) return 0;
    const Creature *c = &a->world.fight.c[a->target];
    double dr, dc;
    leg_to(a->row, a->col, (c->x - 8) / 32.0, (c->y + 8) / 32.0, &dr, &dc);
    double px = leg_pixels(dr, dc), k = px > pixels ? pixels / px : 1;
    if (px < 1 || px > 96) return 0;
    a->hero.facing = leg_facing(dr, dc);
    if (!walk(a, dr * k, dc * k, 0)) return 0;
    a->walked += px * k;
    return 1;
}

static void step_hero(App *a, double pixels)
{
    Hero *h = &a->hero;
    double dr = 0, dc = 0;
    int busy = a->map_open || a->menu_open || a->page[0] || a->packing, d = busy ? -1 : steady_direction(a), keys = d >= 0;
    if (keys) {
        a->path_len = 0;
        a->want = USE_NONE;
        if (!a->fire) a->target = -1; /* backing away keeps the fight on while the button is down */
        dr = face_step[d][0];
        dc = face_step[d][1];
    }
    int moved = 0;
    if (keys) {
        double k = pixels / leg_pixels(dr, dc), r = a->row, c = a->col;
        h->facing = d;
        moved = walk(a, dr * k, dc * k, 1);
        if (a->world.moved) { settle(a); return; }
        if (a->classic) a->walked += moved ? pixels : 0;
        else if (moved) {
            /* Sliding along a wall: keep the pace, and face the way the hero really goes. */
            double mr = a->row - r, mc = a->col - c, left = pixels - leg_pixels(mr, mc);
            if (dr != 0 && dc != 0 && (mr == 0) != (mc == 0) && left > 0) {
                walk(a, mr != 0 ? dr * left / 32 : 0, mc != 0 ? dc * left / 32 : 0, 0);
                mr = a->row - r;
                mc = a->col - c;
            }
            if (leg_pixels(mr, mc) > 1e-6) h->facing = leg_facing(mr, mc);
            a->walked += leg_pixels(mr, mc);
        }
    }
    for (int leg = 0; leg < 8 && a->path_len && !busy && pixels > 1e-9; leg++) {
        int at = a->path[a->path_len - 1];
        leg_to(a->row, a->col, at / LEVEL_MAX, at % LEVEL_MAX, &dr, &dc);
        double px = leg_pixels(dr, dc), k = px > pixels ? pixels / px : 1;
        if (px == 0) { a->row = at / LEVEL_MAX; a->col = at % LEVEL_MAX; a->path_len--; continue; }
        if (px > 2) h->facing = leg_facing(dr, dc);
        if (!walk(a, dr * k, dc * k, 0)) { a->path_len = 0; break; }
        moved = 1;
        a->walked += px * k;
        pixels -= px * k;
    }
    if (!keys && !busy && close_in(a, pixels)) moved = 1;
    if (moved) { a->idle = 0; h->step = (int)(a->walked / STEP_PIXELS) % 6; }

    int row = (int)floor(a->row + 0.5), col = (int)floor(a->col + 0.5);
    if (row != h->row || col != h->col) {
        h->row = row;
        h->col = col;
        world_enter(&a->world, row, col);
        a->world.dirty = 1;
        int gone = a->world.moved;
        settle(a);
        if (gone) return;
    }
    if (a->want && !a->path_len && !busy) {
        int r = a->want_row, c = a->want_col;
        a->want = USE_NONE;
        if (in_reach(a, r, c)) use(a, r, c);
        else toast(a, "You can't reach that.");
    }
}

/* The hero's turns in a second: agility, load, tiredness, boots and spells decide. */
static double turn_rate(const App *a)
{
    double n = CLOCK_RATE / 10.0 / hero_delay(&a->world);
#ifdef TEST_BUILD
    if (!a->classic && (SDL_GetModState() & KMOD_SHIFT)) n *= RUN_FACTOR;
#endif
    return n;
}

/* Keeps the hero away from the edges of the view, as the original did. */
static void follow(App *a, double wx, double wy)
{
    double mx = floor(a->view_w * 0.22), my = floor((a->view_h - a->hud_lines) * 0.18);
    a->cam_x = fmax(wx + 16 - mx, fmin(wx + 16 + mx, a->cam_x));
    a->cam_y = fmax(wy + 16 - my, fmin(wy + 16 + my, a->cam_y));
}

/* One tick of Classic. CODE.2 0048:beaf: near the edge the view moves exactly as far as
 * the hero did, so they stay still on screen. The hero is kept between 64 and 220 of 320
 * across and 32 and 64 of 128 down. */
static void classic_tick(App *a)
{
    double x = (a->col - a->row) * 32, y = (a->col + a->row) * 16;
    int level = a->world.no;
    step_hero(a, STEP_PIXELS);
    double nx = (a->col - a->row) * 32, ny = (a->col + a->row) * 16;
    if (level != a->world.no || fabs(nx - x) > 16 || fabs(ny - y) > 16) return;
    double left = nx - (a->cam_x - 160), top = ny - (a->cam_y - 64);
    if ((left < 64 && nx < x) || (left > 220 && nx > x)) a->cam_x += nx - x;
    if ((top < 32 && ny < y) || (top > 64 && ny > y)) a->cam_y += ny - y;
}

static void slide_keys(App *a, double dt);

static int in_danger(const App *a)
{
    for (int i = 0; i < a->world.fight.count; i++) {
        const Creature *c = &a->world.fight.c[i];
        if ((c->flags & C_HOSTILE) && c->hp > 0 && monsters_seen(&a->world, c)) return 1;
    }
    return 0;
}

/* Where a creature is drawn. Classic moves it a turn at a time, as the original does; Modern spreads
 * each move over the time to the next turn. Only the picture lags: the rules use the real place. */
static Creature drawn(const App *a, int i)
{
    Creature c = a->world.fight.c[i];
    const Glide *g = &a->glide[i];
    if (a->classic || a->glide_level != a->world.no || g->left <= 0 || g->x != c.x || g->y != c.y) return c;
    float back = g->left / g->len;
    c.x = (int16_t)(c.x + lroundf((float)(g->from_x - c.x) * back));
    c.y = (int16_t)(c.y + lroundf((float)(g->from_y - c.y) * back));
    return c;
}

/* The picture for it. Modern shows a halfway step for the first half of each move, so legs move about as
 * often as the hero's, and puts the feet down when it stops. */
static int pose(App *a, int i, int *frame)
{
    const Creature *c = &a->world.fight.c[i];
    const Glide *g = &a->glide[i];
    int kind = creature_info(&a->world, c->id)[8], art = a->game.art_npc + creature_info(&a->world, c->id)[7];
    *frame = c->frame;
    if (kind == 100) kind = 16; /* stands until provoked */
    if (a->classic || a->glide_level != a->world.no || kind < 8 || kind >= 100 || c->hp <= 0) return art;
    int now = c->frame >> 2, was = g->from_frame >> 2, dir = c->frame & 3, strides = kind == 16 ? 2 : 1;
    if (g->left < -1 && kind > 8 && now <= strides) *frame = dir; /* of 8 pictures the stride is also the attack */
    if (g->left * 2 <= g->len || (g->from_frame & 3) != dir || !now == !was || now + was > strides) return art;
    int half = game_tween(&a->game, art);
    if (!game_image(&a->game, half)) return art;
    *frame = dir + 4 * (now + was - 1);
    return half;
}

/* After the rules have run: ticks have passed, the last turn `since` ticks ago. */
static void glide(App *a, float ticks, float since)
{
    const World *w = &a->world;
    int fresh = a->glide_level != w->no;
    a->glide_level = w->no;
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        Glide *g = &a->glide[i];
        if (c->level != w->no) continue;
        int moved = abs(c->x - g->x) + abs(c->y - g->y);
        if (fresh || moved > 16) *g = (Glide){ c->x, c->y, c->x, c->y, 0, 1, 0, c->frame }; /* a new level, or sent elsewhere */
        else if (moved) {
            int delay = creature_info(w, c->id)[11], wait = c->wait < delay ? c->wait : delay;
            float len = (float)(wait > 2 ? (wait + 1) / 2 : 1); /* the clock takes 2 off each tick */
            *g = (Glide){ c->x, c->y, g->x, g->y, len - since, len, 0, g->frame };
        } else g->left -= ticks;
        g->frame = c->frame;
    }
}

static void update(App *a, double dt)
{
    Hero *h = &a->hero;
    a->toast_left -= dt;
    if (a->about && a->toast_left <= 0) { /* CODE.2 0048:041f: two seconds each */
        rules_text(&a->world, 0x153 + (uint32_t)a->about, NULL);
        settle(a);
        a->toast_left = 360.0 / CLOCK_RATE;
        a->about = a->about % 3 ? a->about + 1 : 0;
    }
    slide_keys(a, dt);
    if (a->menu_open || a->memo_open || a->page[0] || a->map_open || a->world.fight.dead) return;
    a->world.played += dt;
    if (a->world.fight.swing_for && a->classic) a->beat = fmin(a->beat, 0); /* the original stands still to strike */
    stand(a);
    fight_on(a, dt);
    a->world.facing = h->facing;
    a->idle += dt;
    a->beat += dt * turn_rate(a);
    if (a->classic) {
        for (; a->beat >= 1; a->beat -= 1) classic_tick(a);
        if (a->idle * turn_rate(a) > 8) h->step = 1;
    } else {
        a->beat = 0;
        step_hero(a, STEP_PIXELS * turn_rate(a) * dt);
        if (a->idle > 0.12) h->step = 1;
    }
    if (!a->world.magic.casting) a->aim = -1;
    if (a->aim >= 0) h->facing = a->world.facing = a->aim; /* a spell goes where it was aimed, even on the move */
    for (a->gate_beat += dt * TICK_RATE; a->gate_beat >= 1; a->gate_beat -= 1) { world_tick(&a->world); if (a->world.moved || a->world.fight.dead) break; }
    if (!a->classic) glide(a, (float)(dt * TICK_RATE), (float)fmin(a->gate_beat, 1));
    settle(a);
    a->since_save += dt;
    if (!a->classic && a->since_save > 120 && a->world.magic.health * 2 > a->world.magic.health_max && !in_danger(a)) {
        a->since_save = 0;
        save_game(a, "auto.sav");
    }
    double wx = (a->col - a->row) * 32, wy = (a->col + a->row) * 16;
    h->dx = (int)floor(wx + 0.5) - square_x(h->row, h->col);
    h->dy = (int)floor(wy + 0.5) - square_y(h->row, h->col);
    /* Follow the hero as drawn, on whole pixels, or they tremble while the view scrolls. */
    if (!a->classic) follow(a, floor(wx + 0.5), floor(wy + 0.5));
}

/* World position of the view's top left corner. */
static void camera(const App *a, double *x, double *y)
{
    *x = a->cam_x - a->view_w / 2.0;
    *y = a->cam_y - (a->view_h - a->hud_lines) / 2.0;
}

static void resize(App *a)
{
    int w, h;
    SDL_GetRendererOutputSize(a->ren, &w, &h);
    a->ui.scale = h / 720.0f < 0.8f ? 0.8f : h / 720.0f;
    /* By default show about as much of the dungeon as the original did. */
    double fit = w / 320.0 < h / 200.0 ? w / 320.0 : h / 200.0;
    int base = (int)(a->classic ? fit : fit + 0.5);
    if (base < 1) base = 1;
    if (base > MAX_ZOOM) base = MAX_ZOOM;
    if (a->zoom_by < 1 - base) a->zoom_by = 1 - base;
    if (a->zoom_by > MAX_ZOOM - base) a->zoom_by = MAX_ZOOM - base;
    a->zoom = a->classic ? base : base + a->zoom_by;
    a->view_w = a->classic ? 320 : (w + a->zoom - 1) / a->zoom;
    a->view_h = a->classic ? 128 : (h + a->zoom - 1) / a->zoom;
    a->hud_lines = a->classic ? 0 : PANEL_MIN * (int)(h * 0.21 / PANEL_MIN + 0.5) / a->zoom;
    a->view_x = a->classic ? (w - 320 * a->zoom) / 2 : 0;
    a->view_y = a->classic ? (h - 200 * a->zoom) / 2 : 0;
    w = a->view_w + 1; /* a spare pixel lets the view slide smoothly */
    h = a->view_h + 1;
    if (a->tex && w == a->scr.w && h == a->scr.h) return;
    uint8_t *px = malloc((size_t)w * h);
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!px || !t) { free(px); if (t) SDL_DestroyTexture(t); return; }
    free(a->scr.px);
    if (a->tex) SDL_DestroyTexture(a->tex);
    a->scr = (Screen){ w, h, px };
    a->tex = t;
}

/* The square under the mouse. */
static void square_at(const App *a, int *row, int *col)
{
    double cx, cy;
    camera(a, &cx, &cy);
    /* The middle of a square's floor diamond is (16, 24) from its corner. */
    double x = (double)(a->mx - a->view_x) / a->zoom + cx - 16, y = (double)(a->my - a->view_y) / a->zoom + cy - 24;
    *col = (int)floor((x / 32 + y / 16) / 2 + 0.5);
    *row = (int)floor((y / 16 - x / 32) / 2 + 0.5);
}

/* Screen rectangle of what can be used on a square. */
static SDL_FRect use_box(const App *a, int kind, int r, int c)
{
    double cx, cy;
    camera(a, &cx, &cy);
    float x = (float)(square_x(r, c) - cx), y = (float)(square_y(r, c) - cy), z = (float)a->zoom;
    SDL_FRect q = { x + 4, y + 14, 24, 18 };
    if (kind == USE_ARCH) q = (SDL_FRect){ x - 4, y - 32, 40, 60 };
    else if (kind == USE_SIGN || (kind == USE_LADDER && world_level((World *)&a->world)->tile[r][c] != 0x25)) q = (SDL_FRect){ x + 6, y - 20, 20, 48 };
    return (SDL_FRect){ q.x * z + a->view_x, q.y * z + a->view_y, q.w * z, q.h * z };
}

/* The usable thing under the mouse. Returns its kind. */
static int pick(App *a, int *row, int *col)
{
    const Level *lv = lv_of(a);
    int r0, c0, found = USE_NONE;
    float best = 1e30f;
    square_at(a, &r0, &c0);
    for (int r = r0 - 1; r <= r0 + 3; r++)
        for (int c = c0 - 1; c <= c0 + 3; c++) {
            if (r < 0 || c < 0 || r >= lv->h || c >= lv->w || !lv->seen[r][c]) continue;
            int k = world_use_kind(&a->world, r, c);
            if (!k) continue;
            SDL_FRect q = use_box(a, k, r, c);
            if (a->mx < q.x || a->my < q.y || a->mx >= q.x + q.w || a->my >= q.y + q.h) continue;
            float dx = a->mx - q.x - q.w / 2, dy = a->my - q.y - q.h / 2, d = dx * dx + dy * dy;
            if (d < best) { best = d; found = k; *row = r; *col = c; }
        }
    return found;
}

/* The nearest usable thing within reach, for the E key. */
static int nearest(App *a, int *row, int *col)
{
    int found = USE_NONE;
    double best = 1e30;
    for (int r = a->hero.row - 1; r <= a->hero.row + 1; r++)
        for (int c = a->hero.col - 1; c <= a->hero.col + 1; c++) {
            int k = world_use_kind(&a->world, r, c);
            if (!k || !in_reach(a, r, c)) continue;
            double d = hypot(r - a->row, c - a->col);
            if (r == a->hero.row + face_step[a->hero.facing][0] && c == a->hero.col + face_step[a->hero.facing][1]) d -= 0.6;
            if (k == USE_TAKE) d -= 0.5; /* things to pick up come first */
            if (d < best) { best = d; found = k; *row = r; *col = c; }
        }
    return found;
}

/* The living creature or person under the mouse, or -1. */
static int pick_creature(App *a)
{
    double cx, cy;
    int best = -1, low = -(1 << 30);
    camera(a, &cx, &cy);
    double x = (double)(a->mx - a->view_x) / a->zoom + cx, y = (double)(a->my - a->view_y) / a->zoom + cy;
    for (int i = 0; i < a->world.fight.count; i++) {
        if (!monsters_seen(&a->world, &a->world.fight.c[i]) || a->world.fight.c[i].hp <= 0) continue;
        const Creature c = drawn(a, i);
        int sx = c.y - c.x + 16, sy = (c.x + c.y) / 2;
        if (x < sx + 5 || x >= sx + 27 || y < sy || y >= sy + 34 || sy < low) continue;
        low = sy;
        best = i;
    }
    return best;
}

/* The map square under the mouse from the hero, in squares. */
static void mouse_from_hero(const App *a, double *dr, double *dc)
{
    double cx, cy;
    camera(a, &cx, &cy);
    double x = (double)(a->mx - a->view_x) / a->zoom + cx - 16, y = (double)(a->my - a->view_y) / a->zoom + cy - 24;
    *dc = (x / 32 + y / 16) / 2 - a->col;
    *dr = (y / 16 - x / 32) / 2 - a->row;
}

static int panel_mouse(const App *a, int *px, int *py);

/* The way from the hero to the mouse, or to who is under it. */
static int mouse_facing(App *a)
{
    double dr, dc;
    int px, py, i;
    if (panel_mouse(a, &px, &py)) return a->hero.facing;
    if ((i = pick_creature(a)) >= 0) return facing_to(a, &a->world.fight.c[i]);
    mouse_from_hero(a, &dr, &dc);
    return fabs(dr) + fabs(dc) < 0.3 ? a->hero.facing : leg_facing(dr, dc);
}

/* Modern: a click close by that misses an enemy within reach still means them. */
static int near_miss(App *a, int button)
{
    double dr, dc;
    int f = mouse_facing(a), best = -1, least = 2;
    mouse_from_hero(a, &dr, &dc);
    if (a->classic || hypot(dr, dc) > 2.2) return 0;
    for (int i = 0; i < a->world.fight.count; i++) {
        const Creature *c = &a->world.fight.c[i];
        if (!(c->flags & C_HOSTILE) || !attack_near(&a->world, i)) continue;
        int t = turn(f, facing_to(a, c));
        if (t < least) { least = t; best = i; }
    }
    if (best < 0) return 0;
    a->want = USE_NONE;
    a->target = best;
    a->target_button = button;
    a->path_len = 0;
    a->chase = 0;
    return 1;
}

/* Modern: a click on somebody. 1 if there was somebody. */
static int click_creature(App *a, int button)
{
    int i = a->classic ? -1 : pick_creature(a);
    if (i < 0) return 0;
    a->want = USE_NONE;
    if (creature_person(&a->world, &a->world.fight.c[i])) { toast(a, "Talking isn't in this version yet."); return 1; }
    if (button && best_hand(&a->world, 1) < 0 && magic_hand(&a->world) >= 0) { attack(a, magic_hand(&a->world), 1, i); return 1; }
    a->target = i;
    a->target_button = button;
    a->path_len = 0;
    a->chase = 0;
    return 1;
}

/* Left click on the dungeon. */
static void click(App *a, int first)
{
    int r, c;
    if (first && click_creature(a, 0)) { a->hold = 1e9; a->fire = SDL_BUTTON_LEFT; return; }
    int k = first ? pick(a, &r, &c) : USE_NONE;
    if (first && !k && near_miss(a, 0)) { a->hold = 1e9; a->fire = SDL_BUTTON_LEFT; return; }
    a->want = USE_NONE;
    a->target = -1;
    if (k) {
        a->hold = 1e9; /* holding the button does not repeat a use */
        if (in_reach(a, r, c)) { a->path_len = 0; use(a, r, c); return; }
        route_to(a, r, c);
        a->want = k;
        a->want_row = r;
        a->want_col = c;
        return;
    }
    square_at(a, &r, &c);
    route_to(a, r, c);
}

static const SDL_Color ink = { 236, 230, 214, 255 }, gold = { 255, 208, 96, 255 };
static const SDL_Color panel = { 20, 18, 24, 236 }, edge = { 140, 116, 70, 255 }, cell = { 44, 40, 50, 255 }, lit = { 78, 68, 60, 255 };

static int inside(const App *a, SDL_FRect q) { return a->mx >= q.x && a->my >= q.y && a->mx < q.x + q.w && a->my < q.y + q.h; }

/* ---- The stone panel ---- */

/* The stone art stops 8 pixels short of the original's screen edge. */
static int panel_width(const App *a) { return a->classic ? PANEL_W : 312; }

/* Window pixels per panel pixel, and the panel's top left corner. */
static int panel_at(const App *a, int *x, int *y)
{
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int s = a->classic ? a->zoom : (int)(rh * 0.21 / PANEL_MIN + 0.5);
    if (s > rh / PANEL_H) s = rh / PANEL_H;
    if (s < 1) s = 1;
    *x = (rw - panel_width(a) * s) / 2;
    *y = (a->classic ? a->view_y + 200 * s : rh) - (PANEL_MIN + (int)a->lift) * s;
    return s;
}

/* Panel pixel under the mouse. 0 when the mouse is elsewhere. */
static int panel_mouse(const App *a, int *px, int *py)
{
    int x, y, s = panel_at(a, &x, &y);
    if (a->mx < x || a->my < y || a->mx >= x + panel_width(a) * s || a->my >= y + (PANEL_MIN + (int)a->lift) * s) return 0;
    *px = (a->mx - x) / s;
    *py = (a->my - y) / s;
    return 1;
}

static int panel_hit(App *a)
{
    int x, y;
    return panel_mouse(a, &x, &y) ? hud_hit(&a->hud, &a->world, x, y) : HUD_NONE;
}

/* Slot under the mouse, or -1. */
static int slot_at(App *a) { int h = panel_hit(a); return h >= 0 && h < PACK_MAX ? h : -1; }

static int quick_at(const App *a);

static void put_down(App *a)
{
    World *w = &a->world;
    int from = a->drag, x, y, r, c;
    if (from < 0 || w->pack[from] < 0) { a->drag = -1; return; }
    int q = quick_at(a);
    if (q >= 0) { a->quick[q] = w->item[w->pack[from]].type; a->drag = -1; save_settings(a); return; }
    if (panel_mouse(a, &x, &y)) {
        int to = hud_hit(&a->hud, w, x, y);
        if (x < 96 && y >= PANEL_MIN) to = hud_doll_slot(w, w->pack[from], x);
        if (to == from) a->drag = -1;
        else if (to >= 0 && to < PACK_MAX) {
            if (world_place(w, from, to)) a->drag = -1;
            settle(a);
        }
        return; /* anywhere else on the panel: keep carrying it */
    }
    a->drag = -1;
    square_at(a, &r, &c);
    if (a->classic || !in_reach(a, r, c) || !world_drop(w, from, r, c)) world_drop(w, from, a->hero.row, a->hero.col);
    settle(a);
}

/* Letting go of the button: a click carries the item until the next click, a drag puts it down. */
static void end_drag(App *a)
{
    a->sliding = 0;
    if (a->drag < 0) return;
    if (abs(a->mx - a->drag_x) + abs(a->my - a->drag_y) > 6) put_down(a);
}

static void slide(App *a, double to) { a->lift_to = to < 0 ? 0 : to > PANEL_H - PANEL_MIN ? PANEL_H - PANEL_MIN : to; }

/* - and + move the panel 8 lines at a time, as they did in the original. */
static void slide_keys(App *a, double dt)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    int up = k[SDL_SCANCODE_MINUS] || k[SDL_SCANCODE_KP_MINUS], down = k[SDL_SCANCODE_EQUALS] || k[SDL_SCANCODE_KP_PLUS];
    if (!a->menu_open && up != down) {
        if (SDL_GetModState() & KMOD_SHIFT) slide(a, up ? PANEL_H : 0);
        else for (a->slide_beat += dt * TICK_RATE * 2; a->slide_beat >= 1; a->slide_beat -= 1) slide(a, a->lift_to + (up ? 8 : -8));
    } else a->slide_beat = 1;
    double step = 900 * dt;
    if (fabs(a->lift_to - a->lift) <= step) a->lift = a->lift_to;
    else a->lift += a->lift_to > a->lift ? step : -step;
}

/* Short messages go along the top of the panel, as in the original; long ones need a box. */
static int fits_strip(const App *a)
{
    return !a->map_open && hud_text_width(&a->hud, a->toast) < 300;
}

static void draw_panel(App *a)
{
    int x, y, s = panel_at(a, &x, &y), pitch;
    void *px;
    const char *say = a->toast_left > 0 && fits_strip(a) ? a->toast : NULL;
    int hx, hy;
    a->hud.why = !a->classic && panel_hit(a) == HUD_STATS && panel_mouse(a, &hx, &hy) ? hud_stat_at(&a->hud, hx, hy) : -1;
    hud_draw(&a->hud, &a->world, slot_at(a), a->drag, say);
    if (SDL_LockTexture(a->panel, NULL, &px, &pitch) == 0) {
        for (int r = 0; r < PANEL_H; r++)
            for (int c = 0; c < PANEL_W; c++) {
                const uint8_t *p = a->game.palette + a->hud.px[r * PANEL_W + c] * 3;
                ((uint32_t *)((char *)px + r * pitch))[c] = 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        SDL_UnlockTexture(a->panel);
    }
    int lines = PANEL_MIN + (int)a->lift;
    SDL_Rect from = { 0, 0, panel_width(a), lines }, to = { x, y, panel_width(a) * s, lines * s };
    SDL_RenderCopy(a->ren, a->panel, &from, &to);
}

static void draw_carried(App *a)
{
    int x, y, s = panel_at(a, &x, &y);
    if (a->drag < 0 || a->world.pack[a->drag] < 0) return;
    float q = 16.0f * s;
    ui_icon(&a->ui, a->world.item[a->world.pack[a->drag]].type, (SDL_FRect){ a->mx - q / 2, a->my - q / 2, q, q });
}

/* Name of the item under the mouse, for when the blue gem is out of sight. */
static void draw_slot_label(App *a)
{
    int s = slot_at(a), x, y, k = panel_at(a, &x, &y);
    char name[80];
    int h0 = panel_hit(a);
    if (!a->classic && h0 >= HUD_SPELL && h0 < HUD_SPELL + CLASSES) {
        const Magic *m = &a->world.magic;
        int cls = h0 - HUD_SPELL, spell = cls * 10 + m->chosen[cls];
        char sp[40], line[100];
        spell_name(&a->world, spell, sp, sizeof sp);
        if (m->ready[spell]) snprintf(line, sizeof line, "%s x%d, costs %d  [F%d]", sp, m->ready[spell], spell_cost(&a->world, spell), cls + 1);
        else snprintf(line, sizeof line, "Nothing memorised  [F10]");
        float w = ui_width(&a->ui, line, 16) + 14 * a->ui.scale, h = 24 * a->ui.scale;
        SDL_FRect b = { a->mx - w / 2, a->my - h - 8.0f * k, w, h };
        ui_box(&a->ui, b, panel, edge);
        ui_text(&a->ui, b.x + 7 * a->ui.scale, b.y + 3 * a->ui.scale, 16, ink, line);
        return;
    }
    char why[WHY_MAX][WHY_LEN];
    int lines = a->hud.why >= 0 && a->drag < 0 && a->lift <= 100 ? hud_why(&a->world, a->hud.why, why) : 0;
    if (lines) {
        float w = 0, u = a->ui.scale, h = (6 + 20 * lines) * u;
        for (int i = 0; i < lines; i++) { float t = ui_width(&a->ui, why[i], 16) + 14 * u; if (t > w) w = t; }
        SDL_FRect b = { a->mx - w / 2, a->my - h - 8.0f * k, w, h };
        ui_box(&a->ui, b, panel, edge);
        for (int i = 0; i < lines; i++) ui_text(&a->ui, b.x + 7 * u, b.y + (3 + 20 * i) * u, 16, ink, why[i]);
        return;
    }
    if (a->classic || s < 0 || a->drag >= 0 || a->world.pack[s] < 0 || a->lift > 100) return;
    item_name(&a->world, a->world.pack[s], name, sizeof name);
    float w = ui_width(&a->ui, name, 16) + 14 * a->ui.scale, h = 24 * a->ui.scale;
    SDL_FRect b = { a->mx - w / 2, a->my - h - 8.0f * k, w, h };
    ui_box(&a->ui, b, panel, edge);
    ui_text(&a->ui, b.x + 7 * a->ui.scale, b.y + 3 * a->ui.scale, 16, ink, name);
}

/* ---- Memorising spells ---- */

static int memo_at(const App *a, int *x, int *y)
{
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int s = a->classic ? a->zoom : (rw / MEMO_W < rh * 6 / 10 / MEMO_H ? rw / MEMO_W : rh * 6 / 10 / MEMO_H);
    if (s < 1) s = 1;
    *x = (rw - MEMO_W * s) / 2;
    *y = a->classic ? a->view_y : (rh - PANEL_MIN * (int)(rh * 0.21 / PANEL_MIN + 0.5) - MEMO_H * s) / 2;
    return s;
}

static int memo_hit(const App *a)
{
    int x, y, s = memo_at(a, &x, &y);
    if (a->mx < x || a->my < y) return MEMO_NONE;
    return hud_memo_hit(&a->world, !a->classic, (a->mx - x) / s, (a->my - y) / s);
}

static void draw_memo(App *a)
{
    static uint8_t px[MEMO_W * MEMO_H], solid[MEMO_W * MEMO_H];
    int x, y, s = memo_at(a, &x, &y), pitch;
    void *t;
    float k = a->ui.scale;
    hud_memorise(&a->hud, &a->world, a->memo_sign, a->memo_n, !a->classic, px, solid);
    if (SDL_LockTexture(a->memo, NULL, &t, &pitch) == 0) {
        for (int r = 0; r < MEMO_H; r++)
            for (int c = 0; c < MEMO_W; c++) {
                const uint8_t *p = a->game.palette + px[r * MEMO_W + c] * 3;
                ((uint32_t *)((char *)t + r * pitch))[c] = !solid[r * MEMO_W + c] ? 0 : 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        SDL_UnlockTexture(a->memo);
    }
    SDL_SetTextureBlendMode(a->memo, SDL_BLENDMODE_BLEND);
    SDL_Rect to = { x, y, MEMO_W * s, MEMO_H * s };
    SDL_RenderCopy(a->ren, a->memo, NULL, &to);
    if (a->classic) return;
    int hit = memo_hit(a);
    char line[160], name[40];
    if (a->toast_left > 0) snprintf(line, sizeof line, "%.150s", a->toast);
    else if (hit >= MEMO_SPELL) {
        int spell = hit - MEMO_SPELL, cls = spell / 10;
        spell_name(&a->world, spell, name, sizeof name);
        snprintf(line, sizeof line, "%s: costs %d. %d ready. Click to memorise (%d of %d held).", name, spell_cost(&a->world, spell),
                 a->world.magic.ready[spell], magic_held(&a->world, cls), magic_room(&a->world, cls));
    } else {
        int known = 0;
        for (int i = 0; i < 36; i++) known |= a->world.magic.known[i];
        snprintf(line, sizeof line, "%s", known ? "Click a spell below to memorise it, or make its signs and press Enter." : "You know no spells. Read a parchment first.");
    }
    float w = ui_width(&a->ui, line, 17);
    SDL_FRect b = { x + (MEMO_W * s - w) / 2 - 10 * k, y + MEMO_H * s + 4 * k, w + 20 * k, 30 * k };
    ui_box(&a->ui, b, panel, edge);
    ui_text(&a->ui, b.x + 10 * k, b.y + 5 * k, 17, ink, line);
}

static void memo_open(App *a)
{
    a->memo_open = 1;
    a->toast_left = 0;
    a->memo_n = 0;
    a->path_len = 0;
    a->want = USE_NONE;
    a->map_open = 0;
    a->drag = -1;
    slide(a, 0);
}

static void memo_add(App *a, int sign)
{
    /* The original will not take the same sign twice running: no spell has that. */
    if (sign < 0 || sign >= HANDS || a->memo_n >= SPELL_LEN || (a->memo_n && a->memo_sign[a->memo_n - 1] == sign)) return;
    a->memo_sign[a->memo_n++] = (uint8_t)sign;
}

static void memo_done(App *a)
{
    if (!a->memo_n) return;
    int ok = magic_memorise(&a->world, a->memo_sign, a->memo_n);
    a->memo_n = 0;
    if (ok && !a->world.say[0]) toast(a, "Memorised.");
    else if (!ok && !a->classic) toast(a, "Those signs make no spell.");
    settle(a);
}

static void memo_do(App *a, int hit)
{
    if (hit == MEMO_CLOSE) a->memo_open = 0;
    else if (hit == MEMO_BACK) { if (a->memo_n) a->memo_n--; }
    else if (hit == MEMO_DONE) memo_done(a);
    else if (hit >= MEMO_SPELL) {
        int spell = hit - MEMO_SPELL, cls = spell / 10;
        /* Here the original would make the hero forget another spell at random. */
        if (magic_held(&a->world, cls) >= magic_room(&a->world, cls)) { toast(a, "You can't hold more spells of this kind. Cast one first."); return; }
        a->memo_n = spell_signs(&a->world, spell, a->memo_sign);
        memo_done(a);
    } else if (hit >= 0) memo_add(a, hit);
}

static void memo_key(App *a, SDL_Keycode k)
{
    if (k == SDLK_ESCAPE || k == SDLK_F10) memo_do(a, MEMO_CLOSE);
    else if (k == SDLK_BACKSPACE) memo_do(a, MEMO_BACK);
    else if (k == SDLK_RETURN) memo_do(a, MEMO_DONE);
    else if (k >= SDLK_a && k <= SDLK_l) memo_add(a, hud_memo_sign(&a->world, k - SDLK_a));
}

/* Modern: turn a little if that puts a Kano door in the line of fire. */
static void aim_kano(App *a)
{
    static const int turns[3] = { 0, 1, 7 };
    const Level *lv = lv_of(a);
    if (a->classic) return;
    for (int i = 0; i < 3; i++) {
        int f = (a->hero.facing + turns[i]) & 7, r = a->hero.row, c = a->hero.col;
        do { r += face_step[f][0]; c += face_step[f][1]; } while (open_square(lv, r, c));
        if (r < 0 || c < 0 || r >= lv->h || c >= lv->w || !lv->seen[r][c] || !(lv->sq[r][c].flags & SQ_GATE)) continue;
        if (!(lv->gates[lv->sq[r][c].value].state & 0x20)) continue;
        a->hero.facing = a->world.facing = f;
        return;
    }
}

/* A rune, potion or the map, from the pack. */
static void use_item(App *a, int slot)
{
    int it = a->world.pack[slot];
    if (it >= 0 && object_info(&a->game, a->world.item[it].type)[OB_ICON + 2] == 30) aim_kano(a);
    if (magic_use(&a->world, slot) == 2) { a->map_open = 1; a->path_len = 0; }
    settle(a);
}

/* Spells that go off in a direction. */
static int spell_aimed(int spell) { return spell < 6 || spell == SPELL_KANO || spell == 12 || spell == 14 || spell == 26; }

/* Spell gems: click or F1-F4. */
static void cast(App *a, int cls)
{
    int held = magic_held(&a->world, cls);
    if (!held && !a->classic) { memo_open(a); return; }
    int spell = cls * 10 + a->world.magic.chosen[cls], px, py, t = a->target;
    if (!a->classic && spell_aimed(spell)) { /* toward the mouse, or the enemy being fought when a gem was clicked */
        if (!panel_mouse(a, &px, &py)) a->hero.facing = a->world.facing = mouse_facing(a);
        else if (t >= 0) a->hero.facing = a->world.facing = facing_to(a, &a->world.fight.c[t]);
    }
    if (spell == SPELL_KANO) aim_kano(a);
    magic_cast(&a->world, cls);
    a->last_spell = cls;
    a->aim = !a->classic && spell_aimed(spell) && a->world.magic.casting ? a->hero.facing : -1;
    settle(a);
}

/* Modern: R or the middle button. */
static void cast_last(App *a)
{
    int cls = a->last_spell;
    for (int i = 0; i < CLASSES && !magic_held(&a->world, cls); i++) cls = i;
    if (magic_held(&a->world, cls)) cast(a, cls);
    else toast(a, "No spell is ready. F10 memorises one.");
}

/* ---- Quick slots (Modern) ---- */

static SDL_FRect quick_rect(const App *a, int i)
{
    int x, y, rw, rh, s = panel_at(a, &x, &y);
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    float left = (float)(x + (panel_width(a) + 6) * s), top = (float)(rh - 26 * s);
    if (left + (27 * QUICK) * s > rw) { left = (float)(x + (panel_width(a) - 27 * QUICK) * s); top = (float)(y - 27 * s); } /* no room beside it */
    return (SDL_FRect){ left + 27 * i * s, top, 24.0f * s, 24.0f * s };
}

static int quick_at(const App *a)
{
    for (int i = 0; i < QUICK && !a->classic; i++) if (inside(a, quick_rect(a, i))) return i;
    return -1;
}

/* Something of that type being carried, hands last, or -1. */
static int quick_find(const World *w, int type, int *count)
{
    int found = -1, n = 0;
    for (int k = 0; k < PACK_MAX && type; k++) {
        int i = (k + SLOT_MORE) % PACK_MAX; /* the second page, the shelves, then the figure */
        if (w->pack[i] < 0 || w->item[w->pack[i]].type != type) continue;
        if (found < 0) found = i;
        n++;
    }
    if (count) *count = n;
    return found;
}

static void quick_use(App *a, int i)
{
    World *w = &a->world;
    int slot = quick_find(w, a->quick[i], NULL);
    char s[80];
    if (!a->quick[i]) { snprintf(s, sizeof s, "Drag something onto quick slot %d first.", (i + 7) % 10); toast(a, s); return; }
    if (slot < 0) { toast(a, "You have none left."); return; }
    if (item_usable(w, w->pack[slot])) { use_item(a, slot); return; }
    if (slot >= SLOT_HEAD && slot < SLOT_MORE) return; /* already worn or held */
    int kind = object_info(&a->game, w->item[w->pack[slot]].type)[OB_KIND];
    if ((kind & 0x40) && object_info(&a->game, w->item[w->pack[slot]].type)[4] != 100) world_place(w, slot, SLOT_RIGHT);
    else world_wear(w, slot);
    settle(a);
}

/* ---- Menu ---- */

enum { M_RESUME, M_SAVE, M_LOAD, M_MODE, M_FULL, M_NEW, M_QUIT, M_COUNT };

static SDL_FRect menu_rect(App *a, int i) /* -1: the whole menu */
{
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    float k = a->ui.scale, w = 400 * k, h = (80 + 44 * M_COUNT) * k, x = (rw - w) / 2, y = (rh - h) / 2;
    if (i < 0) return (SDL_FRect){ x, y, w, h };
    return (SDL_FRect){ x + 16 * k, y + (62 + 44 * i) * k, w - 32 * k, 40 * k };
}

static void set_full(App *a)
{
    a->full = !a->full;
    SDL_SetWindowFullscreen(a->win, a->full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    save_settings(a);
}

static void set_classic(App *a, int on)
{
    a->classic = on;
    a->world.small_pack = on;
    a->beat = 0;
    a->fire = a->throwing = a->packing = 0;
    a->target = -1;
    if (on) {
        a->map_open = 0;
        a->cam_x = floor((a->col - a->row) * 32 + 0.5) + 16;
        a->cam_y = floor((a->col + a->row) * 16 + 0.5) + 16;
    }
    save_settings(a);
}

static void quick_save(App *a) { if (!save_game(a, "quick.sav")) toast(a, "Game saved."); }
static void quick_load(App *a) { toast(a, load_game(a, "quick.sav") ? "There is no saved game to load." : "Game loaded."); }

static void menu_do(App *a, int i)
{
    switch (i) {
    case M_RESUME: a->menu_open = 0; break;
    case M_SAVE: a->menu_open = 0; quick_save(a); break;
    case M_LOAD: a->menu_open = 0; quick_load(a); break;
    case M_MODE: set_classic(a, !a->classic); break;
    case M_FULL: set_full(a); break;
    case M_NEW:
        a->menu_open = 0;
        if (new_game(a)) a->quit = 1;
        else toast(a, a->classic ? "A new game. Load in the menu brings back your last F5 save." : "A new game. F9 brings back your last F5 save.");
        break;
    case M_QUIT: a->quit = 1; break;
    }
}

static void draw_menu(App *a)
{
    Ui *u = &a->ui;
    float k = u->scale;
    SDL_FRect box = menu_rect(a, -1);
    ui_box(u, box, panel, edge);
    ui_text(u, box.x + (box.w - ui_width(u, "Resummoning", 28)) / 2, box.y + 16 * k, 28, gold, "Resummoning");
    const char *name[M_COUNT] = { "Resume", "Save (F5)", a->classic ? "Load" : "Load (F9)", a->classic ? "Mode: Classic" : "Mode: Modern",
        a->full ? "Fullscreen: on" : "Fullscreen: off", "New game", "Save and quit" };
    for (int i = 0; i < M_COUNT; i++) {
        SDL_FRect q = menu_rect(a, i);
        ui_box(u, q, i == a->menu_at ? lit : cell, i == a->menu_at ? gold : cell);
        ui_text(u, q.x + (q.w - ui_width(u, name[i], 20)) / 2, q.y + 9 * k, 20, ink, name[i]);
    }
}

/* ---- Labels over the dungeon ---- */

static void use_name(App *a, int kind, int r, int c, char *out, size_t n)
{
    static const char *const word[] = { "", "Read sign", "Climb", "Pull lever", "Keyhole", "Go through", "" };
    snprintf(out, n, "%s", word[kind]);
    if (kind == USE_SLOT && lv_of(a)->tile[r][c] == 0x18) snprintf(out, n, "Slot");
    if (kind != USE_TAKE) return;
    int i = lv_of(a)->sq[r][c].items, more = 0;
    while (a->world.item[i].next >= 0) { i = a->world.item[i].next; more++; }
    char name[80];
    item_name(&a->world, i, name, sizeof name);
    if (more) snprintf(out, n, "%s (+%d)", name, more);
    else snprintf(out, n, "%s", name);
}

static void label(App *a, int kind, int r, int c, int key, int bright)
{
    char name[100], s[120];
    float k = a->ui.scale;
    use_name(a, kind, r, c, name, sizeof name);
    snprintf(s, sizeof s, key ? "%s  [E]" : "%s", name);
    SDL_FRect q = use_box(a, kind, r, c);
    float w = ui_width(&a->ui, s, 16) + 14 * k;
    SDL_FRect b = { q.x + (q.w - w) / 2, q.y - 28 * k, w, 24 * k };
    ui_box(&a->ui, b, panel, bright ? gold : edge);
    ui_text(&a->ui, b.x + 7 * k, b.y + 3 * k, 16, ink, s);
}

static void draw_labels(App *a)
{
    const Level *lv = lv_of(a);
    int r, c, r2, c2, near_kind = nearest(a, &r, &c);
    if (SDL_GetModState() & KMOD_ALT)
        for (int y = 0; y < lv->h; y++)
            for (int x = 0; x < lv->w; x++) {
                int k = lv->seen[y][x] ? world_use_kind(&a->world, y, x) : USE_NONE;
                if (k) label(a, k, y, x, 0, 0);
            }
    int px, py, over = panel_mouse(a, &px, &py) || a->drag >= 0 ? USE_NONE : pick(a, &r2, &c2);
    if (near_kind && !(over && r == r2 && c == c2)) label(a, near_kind, r, c, 1, 0);
    if (over) label(a, over, r2, c2, near_kind && r == r2 && c == c2, 1);
}

static int big_width(const App *a, const char *s, int n)
{
    int w = 0;
    for (int i = 0; i < n; i++) w += a->big_w[s[i] & 127];
    return w;
}

/* CODE.2 0048:0831: what a skull says, over the dungeon, in lines of about the same length. */
static void draw_speech(App *a, const char *s)
{
    enum { W = 322, H = 132 }; /* room for an edge around 320 x 128 */
    static uint32_t px[W * H];
    int len = (int)strlen(s), per = len / (big_width(a, s, len) / 320 + 1), bottom = 0, x0, y0, rw, rh, k;
    panel_at(a, &x0, &y0);
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    k = rw / 320 < rh / 200 ? rw / 320 : rh / 200; /* as large as the original's, in both modes */
    if (k < 1) k = 1;
    memset(px, 0, sizeof px);
    for (int y = 1; len > 0 && y + a->big.h < H; y += 13) {
        int n = per < len ? per : len;
        while (n < len && s[n] != ' ') n++;
        if (big_width(a, s, n) > 320) for (n = per < len ? per : len; n > 0 && n < len && s[n] != ' '; n--) ;
        if (n <= 0) n = per < len ? per : len;
        int x = 1 + (320 - big_width(a, s, n)) / 2;
        for (int i = 0; i < n; i++) {
            const uint8_t *g = a->big.pixels + (size_t)(s[i] & 127) * a->big.w * a->big.h;
            for (int r = 0; r < a->big.h; r++)
                for (int c = 0; c < a->big.w; c++) {
                    const uint8_t *p = a->game.palette + g[r * a->big.w + c] * 3;
                    if (g[r * a->big.w + c] != a->big.transparent && x + c >= 0 && x + c < W)
                        px[(y + r) * W + x + c] = 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
                }
            x += a->big_w[s[i] & 127];
        }
        bottom = y + a->big.h + 1;
        n += n < len; /* the space */
        s += n;
        len -= n;
    }
    if (!a->classic) /* a dark edge, so that it reads over anything */
        for (int y = 0; y < bottom; y++)
            for (int x = 0; x < W; x++)
                for (int d = 0; d < 9 && !px[y * W + x]; d++) {
                    int u = x + d % 3 - 1, v = y + d / 3 - 1;
                    if (u >= 0 && v >= 0 && u < W && v < H && (px[v * W + u] & 0xFFFFFF)) px[y * W + x] = 0xFF000000u;
                }
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, W, H);
    if (!t) return;
    SDL_UpdateTexture(t, NULL, px, W * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    int top = a->classic ? a->view_y + 50 * k : y0 * 50 / 128;
    if (top + bottom * k > y0) top = y0 - bottom * k; /* the panel is raised */
    SDL_Rect from = { 0, 0, W, bottom }, to = { rw / 2 - W * k / 2, top < 0 ? 0 : top, W * k, bottom * k };
    SDL_RenderCopy(a->ren, t, &from, &to);
    SDL_DestroyTexture(t);
}

static void draw_note(App *a, const char *s)
{
    int rw, rh;
    float k = a->ui.scale, w = 460 * k, size = 18;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    if (ui_width(&a->ui, s, size) + 4 < w) w = ui_width(&a->ui, s, size) + 4;
    int px, py;
    panel_at(a, &px, &py);
    if (py < rh / 3) py = rh;
    float h = ui_wrap(&a->ui, 0, 0, w, size, ink, s, 0), pad = 12 * k;
    SDL_FRect b = { (rw - w) / 2 - pad, py - h - 2 * pad - 14 * k, w + 2 * pad, h + 2 * pad };
    ui_box(&a->ui, b, panel, edge);
    ui_wrap(&a->ui, b.x + pad, b.y + pad, w, size, ink, s, 1);
}

static void draw_map(App *a)
{
    const Level *lv = lv_of(a);
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int sx = rw * 8 / 10 / lv->w, sy = rh * 8 / 10 / lv->h, s = sx < sy ? sx : sy;
    if (s < 1) s = 1;
    int x0 = (rw - s * lv->w) / 2, y0 = (rh - s * lv->h) / 2;
    ui_box(&a->ui, (SDL_FRect){ x0 - s, y0 - s, s * (lv->w + 2), s * (lv->h + 2) }, (SDL_Color){ 10, 10, 16, 225 }, edge);
    for (int r = 0; r < lv->h; r++)
        for (int c = 0; c < lv->w; c++) {
            if (!lv->known[r][c]) continue;
            int t = lv->tile[r][c], k = world_use_kind(&a->world, r, c);
            SDL_Color q = { 62, 66, 84, 255 };
            if (k == USE_ARCH || k == USE_LADDER) q = (SDL_Color){ 90, 200, 120, 255 };
            else if (t < 0x0F) q = (SDL_Color){ 150, 150, 165, 255 };
            else if (!open_square(lv, r, c)) q = (SDL_Color){ 170, 116, 50, 255 };
            else if (k == USE_LEVER || k == USE_SLOT) q = (SDL_Color){ 90, 150, 230, 255 };
            SDL_SetRenderDrawColor(a->ren, q.r, q.g, q.b, 255);
            SDL_Rect p = { x0 + c * s, y0 + r * s, s, s };
            SDL_RenderFillRect(a->ren, &p);
        }
    SDL_SetRenderDrawColor(a->ren, 255, 210, 70, 255);
    SDL_Rect me = { x0 + a->hero.col * s, y0 + a->hero.row * s, s, s };
    SDL_RenderFillRect(a->ren, &me);
}

static int floor_items(void *who, int row, int col, int *art, int max)
{
    World *w = who;
    int n = 0;
    for (int i = world_level(w)->sq[row][col].items; i >= 0; i = w->item[i].next) {
        if (n == max) { memmove(art, art + 1, (size_t)(max - 1) * sizeof *art); n--; }
        art[n++] = (w->magic.timer[T_SIGHT] ? w->game->art_icon : w->game->art_floor_item) + object_info(w->game, w->item[i].type)[OB_ICON];
    }
    return n;
}

/* Bolts and magic walls. */
static void draw_magic(App *a, int cx, int cy)
{
    const Magic *m = &a->world.magic;
    for (int i = 0; i < BLOCKS_MAX; i++) {
        const Block *b = &m->block[i];
        if (b->live && b->level == a->world.no && lv_of(a)->seen[b->row][b->col])
            draw_image(&a->scr, &a->game, 59, b->frame, square_x(b->row, b->col) - cx, square_y(b->row, b->col) + 4 - cy);
    }
    for (int i = 0; i < BOLTS_MAX; i++) {
        const Bolt *b = &m->bolt[i];
        const Image *im = b->live ? game_image(&a->game, b->art) : NULL;
        if (!im) continue;
        int f = b->burst ? (b->burst - 1 < im->frames ? b->burst - 1 : im->frames - 1) : im->frames == 8 ? b->frame & 7 : 0;
        draw_image(&a->scr, &a->game, b->art, f, b->y - b->x + 16 - im->w / 2 - cx, (b->x + b->y) / 2 + 2 - im->h / 2 - cy);
    }
}

/* What the hero wears and holds. CODE.2 1f74:33c1 */
static int look(const World *w, int slot, int bare)
{
    return w->pack[slot] < 0 ? bare : object_info(w->game, w->item[w->pack[slot]].type)[OB_FLAGS] & 0x7F;
}

static void dress(App *a)
{
    const World *w = &a->world;
    a->hero.body = look(w, SLOT_BODY, BARE_BODY);
    a->hero.helm = look(w, SLOT_HEAD, BARE_HEAD);
    a->hero.held[0] = look(w, SLOT_RIGHT, 0);
    a->hero.held[1] = look(w, SLOT_LEFT, 0);
}

static int gather(App *a, Actor *to, int max)
{
    const World *w = &a->world;
    const Level *lv = lv_of(a);
    int n = 0;
    for (int pass = 0; pass < 2; pass++) /* bodies go under everyone else */
        for (int i = 0; i < w->fight.count && n < max; i++) {
            const Creature *c = &w->fight.c[i];
            int r, k;
            if (!c->live || c->level != w->no || (c->hp <= 0) == pass) continue;
            const Creature at = drawn(a, i);
            creature_square(&at, &r, &k);
            if (r < 0 || k < 0 || r >= lv->h || k >= lv->w || !lv->seen[r][k]) continue;
            int frame, art = pose(a, i, &frame);
            to[n++] = (Actor){ at.y - at.x + 16, (at.x + at.y) / 2, art, frame, r, k };
        }
    return n;
}

/* CODE.2 0048:362b: a star with the damage in it. */
static void hit_star(App *a, int x, int y, int damage, int up)
{
    char s[8] = "miss"; /* Modern only: the original shows nothing over a miss */
    if (!damage && a->classic) return;
    if (damage) {
        snprintf(s, sizeof s, "%d", damage);
        draw_image(&a->scr, &a->game, 2, 11, x + 8, y + 4);
    }
    hud_text_on(&a->hud, &a->scr, x + 8 + (16 - hud_text_width(&a->hud, s)) / 2, damage ? y + 8 : y - up, s);
}

/* Modern: can the hero hit who is under the mouse from here? 1 yes, 2 no line to them, 3 too far, 0 nothing to say. */
static int aim_state(App *a, int *who)
{
    World *w = &a->world;
    int px, py, i = a->classic || a->drag >= 0 || a->map_open || panel_mouse(a, &px, &py) || quick_at(a) >= 0 ? -1 : pick_creature(a);
    *who = i;
    if (i < 0 || creature_person(w, &w->fight.c[i])) return 0;
    if (a->throwing) {
        static int16_t at[128][2];
        int hit;
        hero_throw_path(w, a->throwing - 1, mouse_facing(a), at, 128, &hit);
        return hit == i ? 1 : clear_shot(a, &w->fight.c[i]) < 0 || hit >= 0 ? 2 : 3;
    }
    int hand = best_hand(w, 0), line = clear_shot(a, &w->fight.c[i]) >= 0;
    if (hand >= 0 && attack_action(w, hand, 0) / 10 == 12) return line ? 1 : 2;
    if (attack_near(w, i)) return 1;
    return !line && a->last_spell == WIZARDRY && magic_held(w, WIZARDRY) ? 2 : 0;
}

static uint8_t nearest_colour(const Game *g, SDL_Color c)
{
    int best = 0, least = 1 << 30;
    for (int i = 0; i < 256; i++) {
        int r = g->palette[i * 3] - c.r, n = g->palette[i * 3 + 1] - c.g, b = g->palette[i * 3 + 2] - c.b, d = r * r + n * n + b * b;
        if (i != 254 && d < least) { least = d; best = i; }
    }
    return (uint8_t)best;
}

static void put_dot(App *a, int x, int y, uint8_t c) { if (x >= 0 && y >= 0 && x < a->scr.w && y < a->scr.h) a->scr.px[y * a->scr.w + x] = c; }

/* A line one pixel wide around a creature. */
static void outline(App *a, int i, int cx, int cy, uint8_t c)
{
    const Creature at = drawn(a, i);
    int frame, art = pose(a, i, &frame), x0 = at.y - at.x + 16 - cx, y0 = (at.x + at.y) / 2 - cy;
    const Image *im = game_image(&a->game, art);
    if (!im || frame < 0 || frame >= im->frames) return;
    const uint8_t *px = im->pixels + (size_t)frame * im->w * im->h;
#define SOLID(X, Y) ((X) >= 0 && (Y) >= 0 && (X) < im->w && (Y) < im->h && px[(Y) * im->w + (X)] != im->transparent)
    for (int y = -1; y <= im->h; y++)
        for (int x = -1; x <= im->w; x++)
            if (!SOLID(x, y) && (SOLID(x - 1, y) || SOLID(x + 1, y) || SOLID(x, y - 1) || SOLID(x, y + 1))) put_dot(a, x0 + x, y0 + y, c);
#undef SOLID
}

static void draw_aim(App *a, int cx, int cy)
{
    int who, state = aim_state(a, &who), hit = -1;
    uint8_t light = nearest_colour(&a->game, gold), dark = nearest_colour(&a->game, (SDL_Color){ 24, 14, 6, 255 });
    if (a->throwing && a->throw_dir < 0) {
        static int16_t at[128][2];
        int n = hero_throw_path(&a->world, a->throwing - 1, mouse_facing(a), at, 128, &hit);
        for (int i = 1; i < n; i++) {
            int x = at[i][1] - at[i][0] + 16 - cx, y = (at[i][0] + at[i][1]) / 2 + 2 - cy;
            for (int k = -2; k < 2; k++) { put_dot(a, x + k, y, light); put_dot(a, x + k, y + 1, dark); }
        }
        if (hit < 0 && n) { /* where it comes down */
            int x = at[n - 1][1] - at[n - 1][0] + 16 - cx, y = (at[n - 1][0] + at[n - 1][1]) / 2 + 2 - cy;
            for (int k = 0; k < 48; k++) put_dot(a, x + (int)lround(9 * cos(k * M_PI / 24)), y + (int)lround(4 * sin(k * M_PI / 24)), light);
        }
    }
    if (hit >= 0) outline(a, hit, cx, cy, light);
    else if (state == 1) outline(a, who, cx, cy, light);
}

static void draw_fight(App *a, int cx, int cy)
{
    const World *w = &a->world;
    int px, py, over = a->classic || panel_mouse(a, &px, &py) ? -1 : pick_creature(a);
    int tag = 14 + (int)(30 * a->ui.scale / a->zoom); /* clear of the name */
    for (int i = 0; i < MISSILES_MAX; i++) {
        const Missile *m = &w->fight.m[i];
        const Image *im = m->live ? game_image(&a->game, m->art) : NULL;
        if (im) draw_image(&a->scr, &a->game, m->art, im->frames >= 8 ? m->frame : 0, m->y - m->x + 16 - im->w / 2 - cx, (m->x + m->y) / 2 + 2 - im->h / 2 - cy);
    }
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i], at = c->shown_for ? drawn(a, i) : *c;
        if (c->shown_for && monsters_seen(w, c)) hit_star(a, at.y - at.x + 16 - cx, (at.x + at.y) / 2 - cy, c->shown, i == over || (over < 0 && i == a->target) ? tag : 13);
    }
    if (w->fight.shown_for) hit_star(a, square_x(a->hero.row, a->hero.col) + a->hero.dx - cx, square_y(a->hero.row, a->hero.col) + a->hero.dy - cy, w->fight.shown, 13);
}

/* Modern: names and health over heads. */
static void draw_names(App *a)
{
    double cx, cy;
    int px, py, over = panel_mouse(a, &px, &py) || a->drag >= 0 ? -1 : pick_creature(a);
    camera(a, &cx, &cy);
    float z = (float)a->zoom, k = a->ui.scale;
    for (int i = 0; i < a->world.fight.count; i++) {
        const Creature *c = &a->world.fight.c[i];
        if (!monsters_seen(&a->world, c) || c->hp <= 0) continue;
        int person = creature_person(&a->world, c), chosen = i == a->target || i == over;
        if (!chosen && (person || c->hp >= c->hp_max)) continue;
        const Creature at = drawn(a, i);
        float x = (float)(at.y - at.x + 32 - cx) * z + a->view_x, y = (float)((at.x + at.y) / 2 - cy - 3) * z + a->view_y;
        if (!person) {
            SDL_FRect b = { x - 11 * z, y, 22 * z, 2 * z };
            SDL_SetRenderDrawColor(a->ren, 12, 8, 10, 255);
            SDL_RenderFillRectF(a->ren, &(SDL_FRect){ b.x - 1, b.y - 1, b.w + 2, b.h + 2 });
            SDL_SetRenderDrawColor(a->ren, 200, 44, 40, 255);
            b.w = b.w * c->hp / c->hp_max;
            SDL_RenderFillRectF(a->ren, &b);
        }
        if (!chosen || (over >= 0 && i != over)) continue; /* one name at a time */
        char name[80];
        creature_name(&a->world, c, name, sizeof name);
        float w = ui_width(&a->ui, name, 16) + 14 * k;
        SDL_FRect t = { x - w / 2, y - 30 * k, w, 24 * k };
        ui_box(&a->ui, t, panel, i == a->target ? gold : edge);
        ui_text(&a->ui, t.x + 7 * k, t.y + 3 * k, 16, ink, name);
        int who, state = i == over ? aim_state(a, &who) : 0;
        if (state < 2) continue;
        const char *why = state == 2 ? "not in line" : "too far";
        SDL_FRect q = { t.x + t.w + 4 * k, t.y, ui_width(&a->ui, why, 16) + 14 * k, t.h };
        ui_box(&a->ui, q, panel, edge);
        ui_text(&a->ui, q.x + 7 * k, q.y + 3 * k, 16, (SDL_Color){ 255, 120, 90, 255 }, why);
    }
    if (a->throwing && a->throw_dir < 0 && a->world.pack[throw_slot(a)] >= 0) {
        char name[80], s[160];
        item_name(&a->world, a->world.pack[throw_slot(a)], name, sizeof name);
        snprintf(s, sizeof s, "%s: let go of Q to throw", name);
        float x = (float)(square_x(a->hero.row, a->hero.col) + a->hero.dx + 16 - cx) * z + a->view_x, w = ui_width(&a->ui, s, 16) + 14 * k;
        SDL_FRect t = { x - w / 2, (float)(square_y(a->hero.row, a->hero.col) + a->hero.dy + 38 - cy) * z + a->view_y, w, 24 * k };
        ui_box(&a->ui, t, panel, edge);
        ui_text(&a->ui, t.x + 7 * k, t.y + 3 * k, 16, ink, s);
    }
}

/* ---- Keys on the gems, and the quick slots (Modern) ---- */

static void fill(App *a, float x, float y, float w, float h, SDL_Color c)
{
    SDL_SetRenderDrawColor(a->ren, c.r, c.g, c.b, 255);
    SDL_RenderFillRectF(a->ren, &(SDL_FRect){ x, y, w, h });
}

/* A key: a letter, or a mouse with a button lit ("<" left, "|" middle, ">" right), or Shift ("^"). u is half a panel pixel. */
static float key_cap(App *a, float x, float y, float u, const char *s)
{
    static const SDL_Color body = { 90, 86, 84, 255 }, red = { 255, 96, 64, 255 };
    float w = 16 * u;
    if (*s == '^') w = 13 * u;
    else if (!strchr("<|>", *s)) w = ui_width(&a->ui, s, 11 * u / a->ui.scale) + 6 * u;
    fill(a, x, y, w, 15 * u, edge);
    fill(a, x + u, y + u, w - 2 * u, 13 * u, panel);
    if (*s == '^') {
        for (int i = 0; i < 4; i++) fill(a, x + (6 - i) * u, y + (3 + i) * u, (1 + 2 * i) * u, u, ink);
        fill(a, x + 5 * u, y + 7 * u, 3 * u, 5 * u, ink);
    } else if (strchr("<|>", *s)) {
        fill(a, x + 3 * u, y + 2 * u, 10 * u, 11 * u, ink);
        fill(a, x + 2 * u, y + 3 * u, 12 * u, 9 * u, ink);
        fill(a, x + 3 * u, y + 3 * u, 10 * u, 9 * u, body);
        fill(a, x + 3 * u, y + 7 * u, 10 * u, u, ink);
        fill(a, x + (*s == '<' ? 3 : *s == '|' ? 6.5f : 9) * u, y + 3 * u, (*s == '|' ? 3 : 4) * u, 4 * u, red);
    } else ui_text(&a->ui, x + 3 * u, y + u, 11 * u / a->ui.scale, ink, s);
    return w - u;
}

static void draw_keys(App *a)
{
    const World *w = &a->world;
    int x0, y0, s = panel_at(a, &x0, &y0);
    float u = s / 2.0f;
    int hand[2] = { best_hand(w, 0), best_hand(w, 1) }, magic = hand[1] < 0 ? magic_hand(w) : -1;
    for (int h = 0; h < 2; h++) {
        float y = y0 + (18 + 26 * h) * s + 31 * u, x = (float)(x0 + 187 * s) + u;
        int it = w->pack[h ? SLOT_LEFT : SLOT_RIGHT];
        for (int b = 0; b < 2; b++) {
            int act = attack_action(w, h, b), other = attack_action(w, !h, b);
            /* two weapons take turns, so both show the button; a fist or a shield only when it is what will be used */
            int shown = hand[b] == h || (it >= 0 && act >= 110 && act != 255 && hand[b] >= 0 && other >= 110 && other != 255) || (b && magic == h);
            if (shown) key_cap(a, x + 25 * b * s, y, u, b ? ">" : "<");
        }
        if (it >= 0) { float q = x + 50 * s; if (h) q += key_cap(a, q, y, u, "^"); key_cap(a, q, y, u, "Q"); }
    }
    for (int i = 0; i < CLASSES && !w->magic.casting; i++) {
        char f[4] = { 'F', (char)('1' + i), 0, 0 };
        float x = x0 + (262 + 25 * (i % 2)) * s + u, y = y0 + (18 + 26 * (i / 2)) * s + 31 * u, q = key_cap(a, x, y, u, f);
        if (i == a->last_spell && magic_held(w, i)) key_cap(a, x + q, y, u, "|");
    }
    for (int i = 0; i < QUICK; i++) {
        SDL_FRect q = quick_rect(a, i);
        int n, slot = quick_find(w, a->quick[i], &n), held = slot >= SLOT_HEAD && slot < SLOT_MORE;
        char t[16] = { (char)(i == 3 ? '0' : '7' + i), 0 };
        ui_box(&a->ui, q, inside(a, q) ? lit : panel, held ? gold : edge);
        if (a->quick[i]) ui_icon(&a->ui, a->quick[i], (SDL_FRect){ q.x + 4 * u, q.y + 6 * u, q.w - 4 * u, q.h - 8 * u });
        if (a->quick[i] && !n) { SDL_SetRenderDrawColor(a->ren, 20, 18, 24, 190); SDL_RenderFillRectF(a->ren, &(SDL_FRect){ q.x + u, q.y + u, q.w - 2 * u, q.h - 2 * u }); }
        ui_text(&a->ui, q.x + 4 * u, q.y + 2 * u, 12 * u / a->ui.scale, gold, t);
        if (n > 1) { snprintf(t, sizeof t, "%d", n); ui_text(&a->ui, q.x + q.w - 4 * u - ui_width(&a->ui, t, 11 * u / a->ui.scale), q.y + q.h - 15 * u, 11 * u / a->ui.scale, ink, t); }
    }
}

/* part 0: the box, 1: its button */
static SDL_FRect death_box(App *a, int part)
{
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    float k = a->ui.scale, w = 420 * k, h = 170 * k;
    SDL_FRect b = { (rw - w) / 2, (rh - h) / 2 - 30 * k, w, h };
    return part ? (SDL_FRect){ b.x + 80 * k, b.y + 104 * k, w - 160 * k, 44 * k } : b;
}

static void draw_death(App *a)
{
    static const char *const line[3] = { "You have been slain", "You can go back to your last save.", "Load last save" };
    float k = a->ui.scale;
    SDL_FRect b = death_box(a, 0), q = death_box(a, 1);
    ui_box(&a->ui, b, panel, edge);
    ui_text(&a->ui, b.x + (b.w - ui_width(&a->ui, line[0], 28)) / 2, b.y + 18 * k, 28, gold, line[0]);
    ui_text(&a->ui, b.x + (b.w - ui_width(&a->ui, line[1], 18)) / 2, b.y + 62 * k, 18, ink, line[1]);
    ui_box(&a->ui, q, lit, gold);
    ui_text(&a->ui, q.x + (q.w - ui_width(&a->ui, line[2], 20)) / 2, q.y + 10 * k, 20, ink, line[2]);
}

static void draw(App *a)
{
    int pitch;
    double cx, cy;
    void *px;
    resize(a);
    if (!a->tex) return;
    camera(a, &cx, &cy);
    if (a->trace) printf("%.3f %.3f %d %d %.3f %.3f\n", (a->col - a->row) * 32, (a->col + a->row) * 16, a->hero.facing, a->hero.step, cx, cy);
    Actor actors[128];
    int walking = a->hero.step, count = gather(a, actors, 128);
    dress(a);
    if (a->world.fight.swing_for) a->hero.step = 6 + a->world.fight.swing;
    draw_level(&a->scr, &a->game, lv_of(a), a->world.fight.dead ? NULL : &a->hero, actors, count, (int)floor(cx), (int)floor(cy), floor_items, &a->world);
    a->hero.step = walking;
    if (!a->classic && !a->world.fight.dead) draw_aim(a, (int)floor(cx), (int)floor(cy));
    draw_magic(a, (int)floor(cx), (int)floor(cy));
    draw_fight(a, (int)floor(cx), (int)floor(cy));
    if (SDL_LockTexture(a->tex, NULL, &px, &pitch) == 0) {
        for (int y = 0; y < a->scr.h; y++) {
            uint32_t *d = (uint32_t *)((char *)px + y * pitch);
            for (int x = 0; x < a->scr.w; x++) {
                const uint8_t *p = a->game.palette + a->scr.px[y * a->scr.w + x] * 3;
                d[x] = 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        }
        SDL_UnlockTexture(a->tex);
    }
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
    SDL_RenderClear(a->ren);
    SDL_Rect view = { a->view_x, a->view_y, a->view_w * a->zoom, a->view_h * a->zoom };
    SDL_Rect to = { a->view_x - (int)((cx - floor(cx)) * a->zoom + 0.5), a->view_y - (int)((cy - floor(cy)) * a->zoom + 0.5), a->scr.w * a->zoom, a->scr.h * a->zoom };
    SDL_RenderSetClipRect(a->ren, &view);
    SDL_RenderCopy(a->ren, a->tex, NULL, &to);
    SDL_RenderSetClipRect(a->ren, NULL);
    if (!a->classic && !a->map_open && !a->menu_open && !a->memo_open && !a->page[0]) { draw_labels(a); draw_names(a); }
    if (a->map_open) draw_map(a);
    else { draw_panel(a); if (!a->classic) draw_keys(a); }
    if (!a->map_open && !a->menu_open) { draw_slot_label(a); draw_carried(a); }
    if (a->memo_open) draw_memo(a);
    if (a->page[0]) draw_speech(a, a->page);
    else if (a->toast_left > 0 && !(a->memo_open && !a->classic) && !fits_strip(a)) draw_note(a, a->toast);
    if (a->world.fight.dead) draw_death(a);
    if (a->menu_open) draw_menu(a);
}

/* ---- Input ---- */

/* The gold buttons: three for each hand. */
static void press_attack(App *a, int hand, int button)
{
    int slot = hand ? SLOT_LEFT : SLOT_RIGHT, it = a->world.pack[slot];
    if (button == 0 && it >= 0 && item_usable(&a->world, it)) use_item(a, slot);
    else attack(a, hand, button > 2 ? 2 : button, -1);
}

/* After death: the newest save, or a new game. */
static void come_back(App *a)
{
    char p[2][1200];
    time_t when[2] = { 0, 0 };
    static const char *const name[2] = { "auto.sav", "quick.sav" };
    for (int i = 0; i < 2; i++) {
        struct stat st;
        config_file(p[i], sizeof p[i], name[i]);
        if (!stat(p[i], &st)) when[i] = st.st_mtime;
    }
    int first = when[1] > when[0];
    if ((!when[first] || load_game(a, name[first])) && (!when[!first] || load_game(a, name[!first])) && new_game(a)) a->quit = 1;
}

/* ---- Classic: the pack from the keyboard. CODE.2 0048:f130 ---- */

static void pack_place(int slot, int *x, int *y)
{
    static const uint8_t body[8][2] = { { 45, 83 }, { 45, 110 }, { 45, 179 }, { 45, 129 }, { 28, 100 }, { 45, 97 }, { 32, 129 }, { 53, 129 } };
    if (slot < SHELF_MAX) { *x = 113 + 20 * (slot % 4); *y = 29 + 20 * (slot / 4); }
    else { *x = body[slot - SLOT_HEAD][0]; *y = body[slot - SLOT_HEAD][1]; }
}

/* Puts the pointer on the slot, and raises the panel until it shows. */
static void pack_point(App *a)
{
    int x, y, px, py, ww, wh, rw, rh;
    pack_place(a->pack_at, &px, &py);
    if (py + 16 > PANEL_MIN + a->lift) { slide(a, py + 16 - PANEL_MIN); a->lift = a->lift_to; }
    int s = panel_at(a, &x, &y);
    a->mx = x + px * s;
    a->my = y + py * s;
    SDL_GetWindowSize(a->win, &ww, &wh);
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    if (rw && rh) SDL_WarpMouseInWindow(a->win, a->mx * ww / rw, a->my * wh / rh);
}

/* 1 if the key was for the pack. */
static int pack_key(App *a, SDL_Keycode k)
{
    World *w = &a->world;
    int dx = 0, dy = 0, x, y, best = -1, least = 1 << 30;
    if (k == SDLK_SPACE) {
        a->packing = !a->packing;
        rules_text(w, a->packing ? 0x8D : 0x8C, NULL);
        settle(a);
        if (a->packing) { a->path_len = 0; pack_point(a); }
        return 1;
    }
    if (!a->packing) return 0;
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
        if (a->drag < 0) { if (w->pack[a->pack_at] >= 0) { a->drag = a->pack_at; a->drag_x = a->mx; a->drag_y = a->my; } }
        else if (a->drag == a->pack_at || world_place(w, a->drag, a->pack_at)) a->drag = -1;
        settle(a);
        return 1;
    }
    if (k == SDLK_d) {
        int slot = a->drag >= 0 ? a->drag : a->pack_at;
        if (w->pack[slot] >= 0) world_drop(w, slot, a->hero.row, a->hero.col);
        a->drag = -1;
        settle(a);
        return 1;
    }
    if (k == SDLK_LEFT || k == SDLK_KP_4) dx = -1;
    else if (k == SDLK_RIGHT || k == SDLK_KP_6) dx = 1;
    else if (k == SDLK_UP || k == SDLK_KP_8) dy = -1;
    else if (k == SDLK_DOWN || k == SDLK_KP_2) dy = 1;
    else return 0;
    pack_place(a->pack_at, &x, &y);
    for (int i = 0; i < SLOT_MORE; i++) { /* the nearest one that way */
        int px, py;
        pack_place(i, &px, &py);
        int along = (px - x) * dx + (py - y) * dy, off = abs((px - x) * dy) + abs((py - y) * dx);
        if (along <= 0 || off > along * 3 || along + 2 * off >= least) continue;
        least = along + 2 * off;
        best = i;
    }
    if (best >= 0) { a->pack_at = best; pack_point(a); }
    return 1;
}

/* [ and ] move the panel all the way, and back again the second time. CODE.2 0048:0617 */
static void slide_all(App *a, double to)
{
    double was = a->lift_to;
    slide(a, to);
    if (a->lift_to == was) slide(a, a->lift_was);
    a->lift_was = was;
}

/* The original's other keys, the same in both modes. CODE.2 0048:0362. 1 if it was one of them. */
static int og_key(App *a, SDL_Keysym k)
{
    World *w = &a->world;
    const Magic *m = &w->magic;
    int alt = k.mod & KMOD_ALT, load = pack_weight(w);
    char s[120];
    time_t now = time(NULL);
    const struct tm *t = localtime(&now);
    switch (k.sym) {
    case SDLK_LEFTBRACKET: slide_all(a, PANEL_H); return 1;
    case SDLK_RIGHTBRACKET: slide_all(a, 0); return 1;
    case SDLK_KP_5: slide(a, 0); return 1;
    case SDLK_c:
        if (alt && a->classic) { a->cam_x = floor((a->col - a->row) * 32 + 0.5) + 16; a->cam_y = floor((a->col + a->row) * 16 + 0.5) + 16; }
        else if (!alt) toast(a, "Talking isn't in this version yet.");
        return 1;
    case SDLK_q: if (!alt) return 0; a->menu_open = 1; a->menu_at = M_QUIT; a->path_len = 0; return 1;
    case SDLK_v: a->about = 1; a->toast_left = 0; return 1;
    case SDLK_a: if (!alt) break; a->menu_open = 1; a->menu_at = M_NEW; a->path_len = 0; return 1;
    case SDLK_t:
        if (alt && t) snprintf(s, sizeof s, "%d:%02d", t->tm_hour > 12 ? t->tm_hour - 12 : t->tm_hour, t->tm_min);
        else if (k.mod & KMOD_CTRL) snprintf(s, sizeof s, "Active for %d:%d:%d", (int)(a->world.played / 3600), (int)(a->world.played / 60) % 60, (int)a->world.played % 60);
        else return 0;
        toast(a, s);
        return 1;
    case SDLK_SLASH:
        if (alt) snprintf(s, sizeof s, "(%d,%d,%d)", w->no, w->row, w->col);
        else snprintf(s, sizeof s, "%d/%d hps, %d/%d sps, %d.%d/%d.0 kg, AC %d", (int)m->health, (int)m->health_max, (int)m->points, (int)m->points_max,
                      load / 2, load % 2 * 5, m->attribute[STRENGTH] * 5, hero_armour(w));
        toast(a, s);
        return 1;
    }
    if (!a->classic) return 0;
    switch (k.sym) {
    case SDLK_a: a->hud.page = 0; return 1;
    case SDLK_s: a->hud.page = 1; return 1;
    case SDLK_w: a->hud.page = 2; return 1;
    case SDLK_F9: toast(a, "There is no sound yet."); return 1;
    }
    return 0;
}

static void on_key(App *a, SDL_Keysym k)
{
    int r, c;
    if (k.sym == SDLK_F11 || (k.sym == SDLK_RETURN && (k.mod & KMOD_ALT))) { set_full(a); return; }
    if (a->menu_open) {
        if (k.sym == SDLK_ESCAPE) a->menu_open = 0;
        else if (k.sym == SDLK_UP || k.sym == SDLK_w) a->menu_at = (a->menu_at + M_COUNT - 1) % M_COUNT;
        else if (k.sym == SDLK_DOWN || k.sym == SDLK_s) a->menu_at = (a->menu_at + 1) % M_COUNT;
        else if (k.sym == SDLK_RETURN || k.sym == SDLK_SPACE || k.sym == SDLK_e) menu_do(a, a->menu_at);
        return;
    }
    if (a->world.fight.dead) { if (k.sym == SDLK_ESCAPE) { a->menu_open = 1; a->menu_at = 0; } else if (k.sym == SDLK_RETURN || k.sym == SDLK_SPACE || k.sym == SDLK_F9) come_back(a); return; }
    if (a->page[0]) { a->page[0] = 0; return; }
    if (a->memo_open) { memo_key(a, k.sym); return; }
    if (k.sym >= SDLK_F1 && k.sym <= SDLK_F4) {
        if (k.mod & (KMOD_ALT | KMOD_SHIFT)) { magic_cycle(&a->world, k.sym - SDLK_F1); settle(a); }
        else cast(a, k.sym - SDLK_F1);
        return;
    }
    if (a->classic && pack_key(a, k.sym)) return;
    if (og_key(a, k)) return;
    if (!a->classic) switch (k.sym) {
    case SDLK_q:
        a->throwing = k.mod & KMOD_SHIFT ? 2 : 1;
        a->throw_dir = -1;
        if (a->world.pack[throw_slot(a)] < 0) { toast(a, a->throwing == 2 ? "There is nothing in your left hand to throw." : "There is nothing in your right hand to throw."); a->throwing = 0; }
        return;
    case SDLK_r: cast_last(a); return;
    case SDLK_7: case SDLK_8: case SDLK_9: quick_use(a, k.sym - SDLK_7); return;
    case SDLK_0: quick_use(a, 3); return;
    }
    switch (k.sym) {
    case SDLK_F10: memo_open(a); break;
    case SDLK_ESCAPE:
        if (a->throwing) { a->throwing = 0; break; }
        if (a->drag >= 0) a->drag = -1;
        else if (a->map_open || a->lift_to > 0) { a->map_open = 0; slide(a, 0); }
        else { a->menu_open = 1; a->menu_at = 0; a->path_len = 0; }
        break;
    case SDLK_TAB: case SDLK_m:
        if (!a->classic && !(k.mod & KMOD_ALT)) a->map_open = !a->map_open;
        break;
    case SDLK_i: slide(a, a->lift_to > 64 ? 0 : PANEL_H); break;
    case SDLK_o: case SDLK_p: a->menu_open = 1; a->menu_at = 0; a->path_len = 0; break; /* the original's options and pause */
    case SDLK_t: world_take(&a->world, a->hero.row, a->hero.col, -1); settle(a); break;
    case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5: case SDLK_6:
        press_attack(a, k.sym >= SDLK_4, (k.sym - SDLK_1) % 3);
        break;
    case SDLK_e: case SDLK_SPACE: case SDLK_RETURN:
        if (k.sym == SDLK_SPACE && !a->classic && close_enemy(a) >= 0) break; /* fight_on() strikes while it is held */
        if (!a->map_open && nearest(a, &r, &c)) { a->path_len = 0; use(a, r, c); }
        break;
    case SDLK_F5: quick_save(a); break;
    case SDLK_F9: quick_load(a); break;
    }
}

/* Modern: letting go of Q throws toward the mouse. */
static void on_key_up(App *a, SDL_Keysym k)
{
    if (k.sym != SDLK_q || !a->throwing || a->throw_dir >= 0) return;
    if (a->classic || a->menu_open || a->memo_open || a->map_open || a->page[0] || a->world.fight.dead) a->throwing = 0;
    else a->throw_dir = mouse_facing(a);
}

/* The right button on the dungeon: Modern's second attack, or the original's way to pick up. */
static void right_click(App *a)
{
    if (!a->classic && (click_creature(a, 1) || near_miss(a, 1))) { a->fire = SDL_BUTTON_RIGHT; return; }
    if (!a->classic && close_enemy(a) >= 0) return;
    world_take(&a->world, a->hero.row, a->hero.col, -1);
    settle(a);
}

static void on_button(App *a, int button)
{
    if (a->menu_open) {
        for (int i = 0; i < M_COUNT; i++) if (button == SDL_BUTTON_LEFT && inside(a, menu_rect(a, i))) { menu_do(a, i); break; }
        a->hold = 1e9;
        return;
    }
    if (a->world.fight.dead) { a->hold = 1e9; if (inside(a, death_box(a, 1))) come_back(a); return; }
    if (a->page[0]) { a->page[0] = 0; a->hold = 1e9; return; }
    if (a->memo_open) {
        a->hold = 1e9;
        if (button == SDL_BUTTON_LEFT) memo_do(a, memo_hit(a));
        else if (button == SDL_BUTTON_RIGHT) memo_do(a, MEMO_CLOSE);
        return;
    }
    if (a->throwing && button == SDL_BUTTON_RIGHT) { a->throwing = 0; return; } /* wherever the mouse is */
    if (a->map_open) return;
    int px, py, hit = panel_hit(a);
    if (a->drag >= 0) { /* carrying something */
        a->hold = 1e9;
        int from = a->drag;
        if (button == SDL_BUTTON_LEFT) put_down(a);
        else if (button == SDL_BUTTON_RIGHT) {
            a->drag = -1;
            if (a->classic && from >= SLOT_HEAD && from < SLOT_MORE) { world_wear(&a->world, from); settle(a); } /* stowed on a shelf */
        }
        return;
    }
    int q = quick_at(a);
    if (q >= 0) {
        a->hold = 1e9;
        if (button == SDL_BUTTON_LEFT) quick_use(a, q);
        else if (button == SDL_BUTTON_RIGHT) { a->quick[q] = 0; save_settings(a); }
        return;
    }
    if (button == SDL_BUTTON_MIDDLE) {
        if (a->classic) press_attack(a, 0, 0);
        else cast_last(a);
        return;
    }
    if (panel_mouse(a, &px, &py)) {
        World *w = &a->world;
        a->hold = 1e9;
        if (hit >= 0 && hit < PACK_MAX) {
            if (w->pack[hit] < 0) return;
            int it = w->pack[hit];
            if (item_page(w, it)) { magic_read(w, it); settle(a); if (button != SDL_BUTTON_LEFT) return; }
            if (button == SDL_BUTTON_LEFT) { a->drag = hit; a->drag_x = a->mx; a->drag_y = a->my; }
            else if (button == SDL_BUTTON_RIGHT) {
                if (!a->classic && item_usable(w, it)) { use_item(a, hit); return; }
                if (!(w->item[w->pack[hit]].inside >= 0 && world_unpack(w, hit))) world_wear(w, hit);
                settle(a);
            }
        } else if (hit == HUD_DISK) { a->menu_open = 1; a->menu_at = 0; a->path_len = 0; }
        else if (hit == HUD_FACE) slide(a, a->lift_to > 64 ? 0 : PANEL_H);
        else if (hit == HUD_BAR && button == SDL_BUTTON_LEFT) { a->sliding = 1; a->slide_from = a->my; a->slide_was = a->lift; }
        else if (hit == HUD_ATTACK) {
            press_attack(a, py >= 44, (px - 187) / 25);
        } else if (hit == HUD_STATS) a->hud.page = (a->hud.page + 1) % 3;
        else if (hit >= HUD_SPELL && hit < HUD_SPELL + CLASSES) {
            if (button == SDL_BUTTON_RIGHT) { magic_cycle(w, hit - HUD_SPELL); settle(a); }
            else if (button == SDL_BUTTON_LEFT) cast(a, hit - HUD_SPELL);
        }
        return;
    }
    if (button == SDL_BUTTON_RIGHT) { right_click(a); return; }
    if (button != SDL_BUTTON_LEFT) return;
    a->hold = 0.25;
    click(a, 1);
}

static void mouse_at(App *a, int x, int y)
{
    int ww, wh, rw, rh;
    SDL_GetWindowSize(a->win, &ww, &wh);
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    if (!ww || !wh) return;
    a->mx = x * rw / ww;
    a->my = y * rh / wh;
}

/* Shift+Q would bring up Windows' Sticky Keys question. Off while the game has the keyboard, and never saved. */
static void sticky_question(int allow)
{
#ifdef _WIN32
    static STICKYKEYS was;
    static int off;
    if (!allow && !off) {
        was.cbSize = sizeof was;
        if (!SystemParametersInfoA(SPI_GETSTICKYKEYS, sizeof was, &was, 0) || (was.dwFlags & SKF_STICKYKEYSON)) return; /* in use: leave it */
        STICKYKEYS now = was;
        now.dwFlags &= ~(DWORD)(SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY);
        off = SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof now, &now, 0) != 0;
    } else if (allow && off) {
        SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof was, &was, 0);
        off = 0;
    }
#else
    (void)allow;
#endif
}

int main(int argc, char **argv)
{
    static App a;
    char folder[1024] = "";
    const char *shot = NULL;
    int force_classic = 0; /* testing */
    int frames = 0, at[3] = { -1, 0, 0 };
    a.drag = a.slant = a.target = a.aim = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) { shot = argv[++i]; frames = 30; }
        else if (!strcmp(argv[i], "--trace")) a.trace = 1;
        else if (!strcmp(argv[i], "--classic")) force_classic = 1;
        else if (!strcmp(argv[i], "--at") && i + 3 < argc) { for (int k = 0; k < 3; k++) at[k] = atoi(argv[++i]); } /* testing: level row column */
        else snprintf(folder, sizeof folder, "%s", argv[i]);
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_WINDOWS_NO_CLOSE_ON_ALT_F4, "1"); /* Alt+F4 picks a healing spell, as in the original */
    if (SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    a.zoom = 1;
    SDL_Rect desk = { 0, 0, 1280, 720 };
    SDL_GetDisplayUsableBounds(0, &desk);
    a.win = SDL_CreateWindow("Resummoning", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, desk.w * 85 / 100, desk.h * 85 / 100,
                             SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (a.win) a.ren = SDL_CreateRenderer(a.win, -1, SDL_RENDERER_PRESENTVSYNC);
    if (a.win && !a.ren) a.ren = SDL_CreateRenderer(a.win, -1, SDL_RENDERER_SOFTWARE);
    if (!a.ren) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Resummoning", SDL_GetError(), NULL);
        SDL_Quit();
        return 1;
    }
    if (!folder[0]) { /* a SUMMON folder beside the program wins, then the last one used */
        char *base = SDL_GetBasePath();
        snprintf(folder, sizeof folder, "%sSUMMON", base ? base : "");
        SDL_free(base);
        if (!game_open(&a.game, folder)) {
            game_close(&a.game);
        } else {
            folder[0] = 0;
            load_folder(folder, sizeof folder);
        }
    }
    const char *err = folder[0] ? game_open(&a.game, folder) : NULL;
    while (!folder[0] || err) {
        if (shot) { fprintf(stderr, "%s\n", err ? err : "No game folder."); SDL_Quit(); return 1; }
        if (!ask_folder(&a, folder, sizeof folder, err)) { SDL_Quit(); return 0; }
        err = game_open(&a.game, folder);
    }
    if (!shot) save_folder(folder);
    a.keep = !shot && at[0] < 0;
    if (!shot) load_settings(&a);
    if (force_classic) a.classic = 1;
    if (a.full) SDL_SetWindowFullscreen(a.win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    resize(&a);
    a.panel = SDL_CreateTexture(a.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, PANEL_W, PANEL_H);
    a.memo = SDL_CreateTexture(a.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, MEMO_W, MEMO_H);
    if (!a.panel || !a.memo || hud_open(&a.hud, &a.game) || font_load(&a.game.res, 0, &a.big, a.big_w) || ui_open(&a.ui, a.ren, &a.game) || new_game(&a)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Resummoning", "The game files could not be read, or there is not enough memory.", a.win);
        SDL_Quit();
        return 1;
    }
    if (at[0] >= 0) { world_go(&a.world, at[0], at[1], at[2]); settle(&a); }
    else if (a.keep && !load_game(&a, "auto.sav")) toast(&a, "Welcome back. Esc opens the menu.");
    else toast(&a, a.classic ? "Arrow keys or click to move. Esc opens the menu." : "WASD or click to move. E to use, I for your pack and gear, F10 for spells, M for the map, Esc for the menu.");

    Uint64 last = SDL_GetPerformanceCounter();
    SDL_RendererInfo info;
    int vsync = !SDL_GetRendererInfo(a.ren, &info) && (info.flags & SDL_RENDERER_PRESENTVSYNC);
    while (!a.quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) a.quit = 1;
            else if (e.type == SDL_KEYDOWN && (!e.key.repeat || a.packing)) on_key(&a, e.key.keysym);
            else if (e.type == SDL_KEYUP) on_key_up(&a, e.key.keysym);
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) { a.throwing = a.fire = 0; sticky_question(1); }
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) sticky_question(0);
            else if (e.type == SDL_MOUSEMOTION) {
                mouse_at(&a, e.motion.x, e.motion.y);
                if (a.sliding) {
                    int px, py, k = panel_at(&a, &px, &py);
                    slide(&a, a.slide_was + (double)(a.slide_from - a.my) / k);
                    a.lift = a.lift_to;
                }
                if (a.menu_open) for (int i = 0; i < M_COUNT; i++) if (inside(&a, menu_rect(&a, i))) a.menu_at = i;
            } else if (e.type == SDL_MOUSEBUTTONDOWN) { mouse_at(&a, e.button.x, e.button.y); on_button(&a, e.button.button); }
            else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_MIDDLE) a.wheel_at = SDL_GetTicks() + 250; /* pressing a wheel often turns it */
            else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_RIGHT) { if (a.fire == SDL_BUTTON_RIGHT) a.fire = 0; }
            else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) { mouse_at(&a, e.button.x, e.button.y); end_drag(&a); if (a.fire == SDL_BUTTON_LEFT) a.fire = 0; }
            else if (e.type == SDL_MOUSEWHEEL && e.wheel.y && slot_at(&a) >= 0) { /* more shelves */
                a.world.shelf_page = e.wheel.y < 0 && shelf_more(&a.world);
            } else if (e.type == SDL_MOUSEWHEEL && e.wheel.y && !a.classic) {
                /* One zoom step per flick, however many events the wheel sends. */
                if (SDL_TICKS_PASSED(SDL_GetTicks(), a.wheel_at) && !(SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_MMASK)) {
                    a.zoom_by += e.wheel.y > 0 ? 1 : -1;
                    a.wheel_at = SDL_GetTicks() + 120;
                }
            } else if (e.type == SDL_DROPFILE) SDL_free(e.drop.file);
        }
        Uint64 now = SDL_GetPerformanceCounter();
        double dt = (double)(now - last) / (double)SDL_GetPerformanceFrequency();
        last = now;
        if (dt > 0.05) dt = 0.05;
        a.hold -= dt;
        if ((SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) && a.hold <= 0 && a.drag < 0 && !a.sliding && !a.map_open && !a.memo_open && !a.menu_open && !a.page[0]) {
            click(&a, 0); /* keep following a held button */
            a.hold = 0.1;
        }
        update(&a, dt);
        draw(&a);
        if (shot && --frames <= 0) {
            int w, h;
            SDL_GetRendererOutputSize(a.ren, &w, &h);
            uint8_t *rgb = malloc((size_t)w * h * 3);
            FILE *f = rgb ? fopen(shot, "wb") : NULL;
            if (f && !SDL_RenderReadPixels(a.ren, NULL, SDL_PIXELFORMAT_RGB24, rgb, w * 3)) {
                fprintf(f, "P6 %d %d 255\n", w, h);
                fwrite(rgb, 3, (size_t)w * h, f);
            }
            if (f) fclose(f);
            free(rgb);
            a.quit = 1;
        }
        SDL_RenderPresent(a.ren);
        if (!vsync) SDL_Delay(4);
    }
    sticky_question(1);
    save_game(&a, "auto.sav");
    ui_close(&a.ui);
    hud_close(&a.hud);
    image_free(&a.big);
    world_close(&a.world);
    game_close(&a.game);
    free(a.scr.px);
    SDL_Quit();
    return 0;
}
