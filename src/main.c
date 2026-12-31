/* Resummoning: window, controls and the walk-around loop. */
#define _XOPEN_SOURCE 700
#include "world.h"
#include "ui.h"
#include <SDL.h>
#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

enum { MAX_ZOOM = 16 };

/* The original moves the hero 8 pixels per tick, along whichever screen axis is
 * longer, on a clock of 18.2 / 2 ticks a second. */
#define TICK_RATE 9.1
#define STEP_PIXELS 8.0
#define RUN_FACTOR 1.75   /* our addition, with Shift */
#define BODY 0.19         /* half the hero's footprint, in squares */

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
    int view_w, view_h, view_x, view_y;   /* world pixels shown, and where on the window */
    int classic, can_run;                 /* settings */
    double beat, gate_beat;               /* time left over from the last tick */
    int want, want_row, want_col;         /* what to use on arrival, a USE_ value */
    int pack_open, menu_open, menu_at;
    int drag;                             /* pack slot being dragged, or -1 */
    int mx, my;                           /* mouse, in window pixels */
    char toast[512], page[512];           /* passing message; sign being read */
    double toast_left;
    int keep;                             /* write saves and settings */
    int quit;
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
    a->can_run = 1;
    config_file(path, sizeof path, "settings.txt");
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "classic=%d", &v) == 1) a->classic = v != 0;
        else if (sscanf(line, "run=%d", &v) == 1) a->can_run = v != 0;
        else if (sscanf(line, "fullscreen=%d", &v) == 1) a->full = v != 0;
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
    fprintf(f, "classic=%d\nrun=%d\nfullscreen=%d\n", a->classic, a->can_run, a->full);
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
    if (!a->keep) return -1;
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

/* Puts the hero on screen where the rules say they are. */
static void place(App *a)
{
    World *w = &a->world;
    int new_level = w->moved == 2;
    w->moved = 0;
    a->hero = (Hero){ w->row, w->col, 0, 0, a->hero.facing, 1 };
    a->row = w->row;
    a->col = w->col;
    a->path_len = 0;
    a->want = USE_NONE;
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

static int new_game(App *a)
{
    world_close(&a->world);
    if (world_open(&a->world, &a->game)) return -1;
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

/* Diagonal steps may not cut wall corners. */
static int can_step(const Level *lv, int r, int c, int d)
{
    int dr = face_step[d][0], dc = face_step[d][1];
    if (!level_walkable(lv, r + dr, c + dc)) return 0;
    return !dr || !dc || (level_walkable(lv, r + dr, c) && level_walkable(lv, r, c + dc));
}

/* Is the hero's footprint clear at this exact position? */
static int fits(const Level *lv, double row, double col)
{
    for (int i = 0; i < 4; i++)
        if (!level_walkable(lv, (int)floor(row + (i & 1 ? BODY : -BODY) + 0.5), (int)floor(col + (i & 2 ? BODY : -BODY) + 0.5)))
            return 0;
    return 1;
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
    for (int d = -1; d < 8; d++) { /* start through this square's middle or straight to a neighbour's */
        int r = a->hero.row, c = a->hero.col, f;
        if (d >= 0) {
            if (!can_step(lv, r, c, d)) continue;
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
            if (!can_step(lv, r, c, d)) continue;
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

/* Direction held on the keyboard, or -1. Keys are screen directions. */
static int held_direction(void)
{
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    int x = (k[SDL_SCANCODE_D] || k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_KP_6]) -
            (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_KP_4]);
    int y = (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_KP_2]) -
            (k[SDL_SCANCODE_W] || k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_KP_8]);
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
        if (fits(lv, a->row + dr, a->col)) { a->row += dr; moved = 1; }
        else if (keys && lean(a, dr > 0 ? 1 : -1, 0)) return 1;
    }
    if (dc != 0) {
        if (fits(lv, a->row, a->col + dc)) { a->col += dc; moved = 1; }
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
    return level_walkable(lv_of(a), a->hero.row + dr, a->hero.col) || level_walkable(lv_of(a), a->hero.row, a->hero.col + dc);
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
static void step_hero(App *a, double pixels)
{
    Hero *h = &a->hero;
    double dr = 0, dc = 0;
    int busy = a->map_open || a->menu_open || a->page[0], d = busy ? -1 : held_direction(), keys = d >= 0;
    if (keys) {
        a->path_len = 0;
        a->want = USE_NONE;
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

/* Keeps the hero away from the edges of the view, as the original did. */
static void follow(App *a, double wx, double wy)
{
    double mx = floor(a->view_w * 0.22), my = floor(a->view_h * 0.18);
    a->cam_x = fmax(wx + 16 - mx, fmin(wx + 16 + mx, a->cam_x));
    a->cam_y = fmax(wy + 16 - my, fmin(wy + 16 + my, a->cam_y));
}

/* One tick of Classic. CODE.2 0048:beaf: near the edge the view moves exactly as far as
 * the hero did, so they stay still on screen. The hero is kept between 64 and 220 of 320
 * across and 32 and 64 of 128 down (36 more here, as this view is 200 high). */
static void classic_tick(App *a)
{
    double x = (a->col - a->row) * 32, y = (a->col + a->row) * 16;
    int level = a->world.no;
    step_hero(a, STEP_PIXELS);
    double nx = (a->col - a->row) * 32, ny = (a->col + a->row) * 16;
    if (level != a->world.no || fabs(nx - x) > 16 || fabs(ny - y) > 16) return;
    double left = nx - (a->cam_x - 160), top = ny - (a->cam_y - 100);
    if ((left < 64 && nx < x) || (left > 220 && nx > x)) a->cam_x += nx - x;
    if ((top < 68 && ny < y) || (top > 100 && ny > y)) a->cam_y += ny - y;
}

static void update(App *a, double dt)
{
    Hero *h = &a->hero;
    a->toast_left -= dt;
    if (a->menu_open) return;
    a->idle += dt;
    a->beat += dt * TICK_RATE;
    if (a->classic) {
        for (; a->beat >= 1; a->beat -= 1) classic_tick(a);
        if (a->idle * TICK_RATE > 8) h->step = 1;
    } else {
        a->beat = 0;
        step_hero(a, STEP_PIXELS * TICK_RATE * dt * (a->can_run && (SDL_GetModState() & KMOD_SHIFT) ? RUN_FACTOR : 1));
        if (a->idle > 0.12) h->step = 1;
    }
    for (a->gate_beat += dt * TICK_RATE; a->gate_beat >= 1; a->gate_beat -= 1) world_tick(&a->world);
    settle(a);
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
    *y = a->cam_y - a->view_h / 2.0;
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
    a->view_h = a->classic ? 200 : (h + a->zoom - 1) / a->zoom;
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

/* Left click on the dungeon. */
static void click(App *a, int first)
{
    int r, c, k = first ? pick(a, &r, &c) : USE_NONE;
    a->want = USE_NONE;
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

static const SDL_Color ink = { 236, 230, 214, 255 }, dim = { 168, 160, 142, 255 }, gold = { 255, 208, 96, 255 };
static const SDL_Color panel = { 20, 18, 24, 236 }, edge = { 140, 116, 70, 255 }, cell = { 44, 40, 50, 255 }, lit = { 78, 68, 60, 255 };

static int inside(const App *a, SDL_FRect q) { return a->mx >= q.x && a->my >= q.y && a->mx < q.x + q.w && a->my < q.y + q.h; }

/* ---- Pack ---- */

enum { PACK_COLS = 8, PACK_ROWS = PACK_MAX / PACK_COLS };

static SDL_FRect pack_rect(App *a, int slot) /* slot -1: the whole window */
{
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    float s = 52 * a->ui.scale, w = s * PACK_COLS + 24 * a->ui.scale, h = s * PACK_ROWS + 100 * a->ui.scale;
    float x = rw - w - 16 * a->ui.scale, y = (rh - h) / 2;
    if (slot < 0) return (SDL_FRect){ x, y, w, h };
    return (SDL_FRect){ x + 12 * a->ui.scale + s * (slot % PACK_COLS), y + 44 * a->ui.scale + s * (slot / PACK_COLS), s - 4, s - 4 };
}

static int pack_slot_at(App *a)
{
    for (int i = 0; i < PACK_MAX; i++) if (inside(a, pack_rect(a, i))) return i;
    return -1;
}

static void end_drag(App *a)
{
    World *w = &a->world;
    int from = a->drag, to = pack_slot_at(a);
    a->drag = -1;
    if (from < 0 || w->pack[from] < 0) return;
    if (to >= 0) {
        if (to == from || world_pack_into(w, from, to)) return;
        int16_t t = w->pack[to];
        w->pack[to] = w->pack[from];
        w->pack[from] = t;
    } else if (!inside(a, pack_rect(a, -1))) {
        int r, c;
        square_at(a, &r, &c);
        if (!in_reach(a, r, c) || !world_drop(w, from, r, c)) world_drop(w, from, a->hero.row, a->hero.col);
        settle(a);
    }
}

static void draw_pack(App *a)
{
    Ui *u = &a->ui;
    World *w = &a->world;
    float k = u->scale;
    SDL_FRect box = pack_rect(a, -1);
    char s[160], name[80];
    ui_box(u, box, panel, edge);
    ui_text(u, box.x + 12 * k, box.y + 10 * k, 22, gold, "Pack");
    snprintf(s, sizeof s, "Weight %d", pack_weight(w));
    ui_text(u, box.x + box.w - 12 * k - ui_width(u, s, 17), box.y + 13 * k, 17, dim, s);
    int over = pack_slot_at(a);
    for (int i = 0; i < PACK_MAX; i++) {
        SDL_FRect q = pack_rect(a, i);
        ui_box(u, q, i == over ? lit : cell, (SDL_Color){ 70, 62, 54, 255 });
        if (w->pack[i] >= 0 && i != a->drag) ui_icon(u, w->item[w->pack[i]].type, q);
    }
    float y = box.y + box.h - 48 * k;
    if (over >= 0 && w->pack[over] >= 0) {
        int it = w->pack[over], n = 0;
        item_name(w, it, name, sizeof name);
        for (int j = w->item[it].inside; j >= 0; j = w->item[j].next) n++;
        snprintf(s, sizeof s, "%s   weight %d", name, item_weight(w, it));
        ui_text(u, box.x + 12 * k, y, 17, ink, s);
        if (object_info(w->game, w->item[it].type)[OB_HOLDS]) {
            snprintf(s, sizeof s, n ? "Holds %d - right-click to empty it" : "Empty - drag things onto it", n);
            ui_text(u, box.x + 12 * k, y + 20 * k, 14, dim, s);
        }
    } else ui_text(u, box.x + 12 * k, y + 10 * k, 14, dim, "Drag to rearrange. Drag outside to drop.");
    if (a->drag >= 0 && w->pack[a->drag] >= 0)
        ui_icon(u, w->item[w->pack[a->drag]].type, (SDL_FRect){ a->mx - 24 * k, a->my - 24 * k, 48 * k, 48 * k });
}

/* ---- Menu ---- */

enum { M_RESUME, M_SAVE, M_LOAD, M_MODE, M_RUN, M_FULL, M_NEW, M_QUIT, M_COUNT };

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
    a->beat = 0;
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
    case M_RUN: a->can_run = !a->can_run; save_settings(a); break;
    case M_FULL: set_full(a); break;
    case M_NEW:
        a->menu_open = 0;
        if (new_game(a)) a->quit = 1;
        else toast(a, "A new game. F9 brings back your last F5 save.");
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
    const char *name[M_COUNT] = { "Resume", "Save (F5)", "Load (F9)", a->classic ? "Mode: Classic" : "Mode: Modern",
        a->classic ? "Shift to run: not in Classic" : a->can_run ? "Shift to run: on" : "Shift to run: off",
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
    int over = a->pack_open && inside(a, pack_rect(a, -1)) ? USE_NONE : pick(a, &r2, &c2);
    if (near_kind && !(over && r == r2 && c == c2)) label(a, near_kind, r, c, 1, 0);
    if (over) label(a, over, r2, c2, near_kind && r == r2 && c == c2, 1);
}

static void draw_note(App *a, const char *s, int page)
{
    int rw, rh;
    float k = a->ui.scale, w = (page ? 520 : 460) * k, size = page ? 21 : 18;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    if (ui_width(&a->ui, s, size) + 4 < w) w = ui_width(&a->ui, s, size) + 4;
    float h = ui_wrap(&a->ui, 0, 0, w, size, ink, s, 0), pad = (page ? 24 : 12) * k;
    SDL_FRect b = { (rw - w) / 2 - pad, page ? (rh - h) / 2 - pad : rh - h - 2 * pad - 24 * k, w + 2 * pad, h + 2 * pad };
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
            else if (!level_walkable(lv, r, c)) q = (SDL_Color){ 170, 116, 50, 255 };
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
        art[n++] = w->game->art_floor_item + object_info(w->game, w->item[i].type)[OB_ICON];
    }
    return n;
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
    draw_level(&a->scr, &a->game, lv_of(a), &a->hero, (int)floor(cx), (int)floor(cy), floor_items, &a->world);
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
    if (!a->classic && !a->map_open && !a->menu_open && !a->page[0]) draw_labels(a);
    if (a->pack_open) draw_pack(a);
    if (a->map_open) draw_map(a);
    if (a->page[0]) draw_note(a, a->page, 1);
    else if (a->toast_left > 0) draw_note(a, a->toast, 0);
    if (a->menu_open) draw_menu(a);
}

/* ---- Input ---- */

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
    if (a->page[0]) { a->page[0] = 0; return; }
    switch (k.sym) {
    case SDLK_ESCAPE:
        if (a->map_open || a->pack_open) { a->map_open = a->pack_open = 0; a->drag = -1; }
        else { a->menu_open = 1; a->menu_at = 0; a->path_len = 0; }
        break;
    case SDLK_TAB: case SDLK_m:
        if (!a->classic && !(k.mod & KMOD_ALT)) a->map_open = !a->map_open;
        break;
    case SDLK_i: a->pack_open = !a->pack_open; a->drag = -1; break;
    case SDLK_e: case SDLK_SPACE:
        if (!a->map_open && nearest(a, &r, &c)) { a->path_len = 0; use(a, r, c); }
        break;
    case SDLK_F5: quick_save(a); break;
    case SDLK_F9: quick_load(a); break;
    }
}

static void on_button(App *a, int button)
{
    if (a->menu_open) {
        for (int i = 0; i < M_COUNT; i++) if (button == SDL_BUTTON_LEFT && inside(a, menu_rect(a, i))) { menu_do(a, i); break; }
        a->hold = 1e9;
        return;
    }
    if (a->page[0]) { a->page[0] = 0; a->hold = 1e9; return; }
    if (a->map_open) return;
    if (a->pack_open && inside(a, pack_rect(a, -1))) {
        int s = pack_slot_at(a);
        a->hold = 1e9;
        if (s < 0 || a->world.pack[s] < 0) return;
        if (button == SDL_BUTTON_LEFT) a->drag = s;
        else if (button == SDL_BUTTON_RIGHT && world_unpack(&a->world, s)) settle(a);
        return;
    }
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

int main(int argc, char **argv)
{
    static App a;
    char folder[1024] = "";
    const char *shot = NULL;
    int force_classic = 0; /* testing */
    int frames = 0, at[3] = { -1, 0, 0 };
    a.drag = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) { shot = argv[++i]; frames = 30; }
        else if (!strcmp(argv[i], "--trace")) a.trace = 1;
        else if (!strcmp(argv[i], "--classic")) force_classic = 1;
        else if (!strcmp(argv[i], "--at") && i + 3 < argc) { for (int k = 0; k < 3; k++) at[k] = atoi(argv[++i]); } /* testing: level row column */
        else snprintf(folder, sizeof folder, "%s", argv[i]);
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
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
    a.can_run = 1;
    if (!shot) load_settings(&a);
    if (force_classic) a.classic = 1;
    if (a.full) SDL_SetWindowFullscreen(a.win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    resize(&a);
    if (ui_open(&a.ui, a.ren, &a.game) || new_game(&a)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Resummoning", "LEVELS could not be read, or there is not enough memory.", a.win);
        SDL_Quit();
        return 1;
    }
    if (at[0] >= 0) { world_go(&a.world, at[0], at[1], at[2]); settle(&a); }
    else if (a.keep && !load_game(&a, "auto.sav")) toast(&a, "Welcome back. Esc opens the menu.");
    else toast(&a, a.classic ? "Esc opens the menu." : "WASD or click to move. E to use, I for your pack, M for the map, Esc for the menu.");

    Uint64 last = SDL_GetPerformanceCounter();
    SDL_RendererInfo info;
    int vsync = !SDL_GetRendererInfo(a.ren, &info) && (info.flags & SDL_RENDERER_PRESENTVSYNC);
    while (!a.quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) a.quit = 1;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) on_key(&a, e.key.keysym);
            else if (e.type == SDL_MOUSEMOTION) {
                mouse_at(&a, e.motion.x, e.motion.y);
                if (a.menu_open) for (int i = 0; i < M_COUNT; i++) if (inside(&a, menu_rect(&a, i))) a.menu_at = i;
            } else if (e.type == SDL_MOUSEBUTTONDOWN) { mouse_at(&a, e.button.x, e.button.y); on_button(&a, e.button.button); }
            else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) { mouse_at(&a, e.button.x, e.button.y); end_drag(&a); }
            else if (e.type == SDL_MOUSEWHEEL && e.wheel.y && !a.classic) {
                /* One zoom step per flick, however many events the wheel sends. */
                if (SDL_TICKS_PASSED(SDL_GetTicks(), a.wheel_at)) {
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
        if ((SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) && a.hold <= 0 && !a.map_open && !a.menu_open && !a.page[0]) {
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
    save_game(&a, "auto.sav");
    ui_close(&a.ui);
    world_close(&a.world);
    game_close(&a.game);
    free(a.scr.px);
    SDL_Quit();
    return 0;
}
