/* Resummoning: window, controls and the walk-around loop. */
#define _XOPEN_SOURCE 700
#include "create.h"
#include "saves.h"
#include "rules.h"
#include "letters.h"
#include "ui.h"
#include <ctype.h>
#include "frame.h"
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

/* Something to draw smoothly on a plate, in the plate's pixels. */
enum { FINE_WORDS, FINE_BOX, FINE_FACE, FINE_MOUSE, FINE_SHIFT, FINE_MAX = 8 };
enum { FACES = 90, FACE_SIDE = 48, STORIES = 7 };
typedef struct { int what, x, y, w, h, tint; char words[128]; } Fine;

/* The player's painted pictures, pictures/NUMBER-FRAME.bmp beside the program, by RESOURCE number; or the original's, when there is none. */
typedef struct { int id, frame, w, h, painted; float scale; SDL_Texture *t; } Paint;
enum { HANDS_OF_LETTERS = 4, VINES = 20000 /* not in RESOURCE: pictures/20000-WIDTHxHEIGHT as frame WIDTH * 1000 + HEIGHT, a vine frame */ };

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
    Create create;                        /* a new hero is being made: the game waits */
    Ending film;                          /* an ending is on: the game waits */
    int filming, film_painted;            /* film_painted: 0 not looked yet, 2 it has painted pictures, -1 it has not */
    int creating, no_game;                /* no_game: there is nothing to go back to or save yet */
    int asking;                           /* Classic: "Start a new game (Y/N) ?" is up, in place of the menu */
    char folder[1024];                    /* the player's copy of the game */
    Save save[SAVES_MAX];                 /* while their list is open */
    int list_open, list_count, list_at, list_top; /* list_open: what for, a LIST_ value */
    int list_ask, list_naming, list_fresh; /* list_naming: an old save gets a new name; list_fresh: the letter that began it is not for the name */
    char list_name[SAVE_NAME], list_say[100];
    double list_blink;
    int disks;                            /* Classic: the menu shows its second paragraph */
    SDL_Texture *framed[2];               /* Modern's painted frames, plain and for the saves */
    int frames_tried;
    int drag, drag_x, drag_y;             /* pack slot being carried, or -1, and where it was picked up */
    int mx, my;                           /* mouse, in window pixels */
    char toast[512], page[512];           /* passing message; sign being read */
    double toast_left;
    int toast_held;                       /* what the rules say next may not take its place */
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
    int talk_open, talk_pick, talk_at;    /* a conversation is on screen; keyword chosen in a speech; line of the list */
    int talk_eat, talk_seed;              /* this key press is used up; looks of the window */
    int talk_sudden;                      /* it began by itself: do not let a blow close it */
    int talk_x, talk_y, talk_zoom, ask_top;
    double talk_since;                    /* seconds this window has been up */
    char talk_typed[WORD_LEN], said[TALK_LEN]; /* the last thing they said stays up in Modern */
    int said_face, links, link_word[10];
    SDL_Rect link[10];                    /* words in it that can be asked about, on the window */
    char link_letter[10];
    int packing, pack_at;                 /* Classic: the keys move the pointer over the pack, and the slot it is on */
    double since_save;
    int effect, effect_x, effect_y;       /* the picture effect going on over the last view, or 0; where, in scr */
    double effect_t;                      /* clock ticks since it began */
    int hero_x, hero_y;                   /* where the hero was drawn last, in scr */
    double seen_x, seen_y;                /* and the camera */
    Glide glide[CREATURES_MAX];
    Glide rolling[ROCKS_MAX];
    int glide_level;                      /* the level they were last worked out for */
    int slant;                            /* last direction made with two keys, or -1 */
    Uint32 slant_at;
    int trace;                            /* testing: print position, facing and view each frame */
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    Screen scr, plate;
    int plate_size;
    Fine *fine;                           /* what goes on the plate smoothly */
    int fines, fine_room;
    float fine_scale;                     /* size the smooth pictures and letters below were made for */
    struct { float k; int w, h; unsigned used; Ink *ink[128]; } letters[HANDS_OF_LETTERS]; /* as drawn for a few sizes */
    unsigned letter_turn;
    Paint *paint;
    int paints, paint_room, panel_look;   /* panel_look: 1 there are painted pictures for the panel, -1 there are not */
    SDL_Texture *panel_words;             /* the panel's lettering, and what it was made from */
    Fine *panel_fine;
    int panel_fines, panel_words_w, panel_words_h;
    SDL_Surface *painted[FACES];          /* the player's painted portraits, as they are needed */
    uint8_t paint_tried[FACES];
    SDL_Texture *story[STORIES];          /* the player's painted pictures of the council story */
    SDL_Texture *sheet;                   /* and of Modern's sheet: its frame, its glass and the arrows */
    SDL_Texture *arrow[2];               /* its arrows, for beside the orb */
    Look look;
    int story_tried;
    uint8_t *under;                       /* the last view, for effects to go over */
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
    a->toast_held = 0;
}

static int save_game(App *a, const char *name)
{
    char path[1200];
    if (!a->keep || a->no_game || a->world.fight.dead) return -1;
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

static void slide(App *a, double to);

/* CODE.2 0048:9d35: a picture by the hero or somebody else as drawn last, or a flash over a square. */
static void begin_effect(App *a)
{
    World *w = &a->world;
    int width, height, x = a->hero_x - 16, y = a->hero_y - 16;
    a->effect = w->effect;
    a->effect_t = 0;
    w->effect = EFFECT_NONE;
    if (effect_framed(a->effect, &width, &height)) {
        if (w->effect_who > 0) {
            const Creature *c = &w->fight.c[w->effect_who - 1];
            x = c->y - c->x - (int)floor(a->seen_x);
            y = (c->x + c->y) / 2 - 16 - (int)floor(a->seen_y);
        } else if (w->effect_who < 0 && a->classic) { x = 100; y = 10; } /* the original's place for them */
        else if (w->effect_who < 0) { x = (a->view_w - width) / 2; y = (a->view_h - a->hud_lines - height) / 2; }
        int right = a->view_w - 8 - width, low = (a->classic ? 128 : a->view_h - a->hud_lines) - 8 - height;
        x = x > right ? right : x;
        y = y > low ? low : y;
        x = x < 8 ? 8 : x;
        y = y < 8 ? 8 : y;
    } else {
        x = square_x(w->effect_row, w->effect_col) - 4 - (int)floor(a->seen_x);
        y = square_y(w->effect_row, w->effect_col) - 12 - (int)floor(a->seen_y);
    }
    a->effect_x = x;
    a->effect_y = y;
    w->effect_who = 0;
    if (a->classic) slide(a, 0);
}

/* Shows whatever the rules just did. */
static void settle(App *a)
{
    World *w = &a->world;
    if (w->effect) begin_effect(a);
    if (w->moved) {
        int new_level = w->moved == 2;
        place(a);
        if (new_level) save_game(a, "auto.sav");
    } else if (w->dirty) relight(a);
    /* The original writes over its one line at once, so a broken weapon goes unseen in a fight. Modern holds that message. */
    if (w->broke[0] && !a->classic) { toast(a, w->broke); a->toast_held = 1; }
    else if (w->say[0] && !(a->toast_held && a->toast_left > 0)) toast(a, w->say);
    w->broke[0] = w->say[0] = 0;
}

static const World *walls_of; /* for open_square() */

/* who: the player's own hero, or NULL for the ordinary one. */
static int new_game(App *a, const Person *who)
{
    world_close(&a->world);
    if (world_open(&a->world, &a->game)) return -1;
    a->world.small_pack = a->classic;
    a->drag = -1;
    walls_of = &a->world;
    if (who) {
        a->world.seed = (uint32_t)time(NULL) ^ SDL_GetTicks();
        hero_make(&a->world, who);
    } else magic_starting_gear(&a->world);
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
static int open_square(const Level *lv, int r, int c) { (void)lv; return world_walkable(walls_of, r, c); }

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
static int crowded(App *a, double row, double col, int keys)
{
    int x = (int)floor(row * 32 + 0.5) + 8, y = (int)floor(col * 32 + 0.5) - 8;
    World *w = &a->world;
    int rock = rocks_at(w, x, y);
    if (rock >= 0 && (!keys || !rocks_push(w, rock, x, y, a->hero.facing))) return 1;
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
    for (int i = 0; i < w->rock_count; i++) {
        const Rock *q = &w->rock[i];
        int row, col;
        if (!q->live || q->level != w->no) continue;
        rock_square(q, &row, &col);
        for (int r = row - 2; r <= row + 2; r++)
            for (int k = col - 2; k <= col + 2; k++)
                for (int d = 0; d < 8 && r >= 0 && k >= 0 && r < lv->h && k < lv->w; d++)
                    for (int t = 8; t <= 32; t += 8)
                        if (rock_touches(q, r * 32 + 8 + face_step[d][0] * t, k * 32 - 8 + face_step[d][1] * t)) taken[r][k] |= (uint8_t)(1 << d);
    }
}

static int into_harm; /* the player points at a harmful floor */

/* Places a route avoids unless the player points at them. */
static int hazard(const Level *lv, int r, int c)
{
    int t = lv->tile[r][c], f = lv->sq[r][c].flags;
    const uint8_t *gate = walls_of->story.gate;
    if (gate[1] == r && gate[2] == c && gate[1] && gate[0] == walls_of->no) return 1;
    if (walls_of->story.aloft) return 0;
    if (!into_harm && level_harms(lv, r, c)) return 1;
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
    into_harm = level_harms(lv, row, col);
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
    a->world.facing = a->hero.facing;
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
        if (fits(lv, a->row + dr, a->col) && !crowded(a, a->row + dr, a->col, keys)) { a->row += dr; stand(a); moved = 1; }
        else if (keys && lean(a, dr > 0 ? 1 : -1, 0)) return 1;
    }
    if (dc != 0) {
        if (fits(lv, a->row, a->col + dc) && !crowded(a, a->row, a->col + dc, keys)) { a->col += dc; stand(a); moved = 1; }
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
        if (!open_square(lv_of(a), (a->world.hx + 8 + ex * i / n) >> 5, (a->world.hy + 24 + ey * i / n) >> 5) ||
            rocks_hit_by(&a->world, a->world.hx + 8 + ex * i / n, a->world.hy + 24 + ey * i / n) >= 0) return -1;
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
static void talk_to(App *a, int i);
static void draw_talk(App *a);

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

/* Modern: a wall's corner catches the hero beside an opening. Steps sideways towards the
 * opening when half a square or less is enough to get in. Returns 1 if it moved. */
static int round_corner(App *a, double dr, double dc, double pixels)
{
    const Level *lv = lv_of(a);
    double in = 0.4; /* this far in must be clear, so that it is an opening */
    if ((dr != 0) == (dc != 0) || fits(lv, a->row + dr * 0.1, a->col + dc * 0.1)) return 0;
    int open[2] = { 1, 1 };
    for (int i = 1; i <= 25; i++)
        for (int k = 0; k < 2; k++) {
            double by = (k ? -0.02 : 0.02) * i, sr = dc != 0 ? by : 0, sc = dr != 0 ? by : 0;
            if (!open[k]) continue;
            if (!fits(lv, a->row + sr, a->col + sc)) { open[k] = 0; continue; }
            if (!fits(lv, a->row + sr + dr * in, a->col + sc + dc * in)) continue;
            double most = pixels / leg_pixels(sr, sc);
            if (most > 1) most = 1;
            return walk(a, sr * most, sc * most, 0);
        }
    return 0;
}

static void step_hero(App *a, double pixels)
{
    Hero *h = &a->hero;
    double dr = 0, dc = 0;
    int busy = a->map_open || a->menu_open || a->page[0] || a->packing || a->talk_open, d = busy ? -1 : steady_direction(a), keys = d >= 0;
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
        if (!moved && !a->classic) moved = round_corner(a, dr, dc, pixels);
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
    if (moved) { a->idle = 0; h->step = (int)(a->walked / STEP_PIXELS) % 6; world_walked(&a->world); }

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
    double n = CLOCK_RATE / 10.0 / (hero_delay(&a->world) + (a->world.heavy ? 3 : 0)); /* a pillar is slow going */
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

/* Boulders the same way. Theirs come every other tick. */
static Rock drawn_rock(const App *a, int i)
{
    Rock r = a->world.rock[i];
    const Glide *g = &a->rolling[i];
    if (a->classic || a->glide_level != a->world.no || g->left <= 0 || g->x != r.x || g->y != r.y) return r;
    r.x = (int16_t)(r.x + lroundf((float)(g->from_x - r.x) * g->left / g->len));
    r.y = (int16_t)(r.y + lroundf((float)(g->from_y - r.y) * g->left / g->len));
    return r;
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
    for (int i = 0; i < w->rock_count; i++) {
        const Rock *q = &w->rock[i];
        Glide *g = &a->rolling[i];
        int moved = abs(q->x - g->x) + abs(q->y - g->y);
        if (q->level != w->no) continue;
        if (moved && (fresh || moved != 8 || q->kind == PILLAR)) *g = (Glide){ q->x, q->y, q->x, q->y, 0, 1, 0, 0 };
        else if (moved) *g = (Glide){ q->x, q->y, g->x, g->y, 2 - since, 2, 0, 0 };
        else g->left -= ticks;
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
    if (a->effect) { /* the game waits */
        a->effect_t += dt * CLOCK_RATE / 10;
        if (a->effect_t >= effect_ticks(a->effect)) a->effect = EFFECT_NONE;
        return;
    }
    a->talk_since += dt;
    if (a->menu_open || a->memo_open || a->page[0] || a->map_open || a->world.fight.dead || a->world.talk.show) return;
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
    uint8_t *px = calloc((size_t)w, (size_t)h);
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    uint8_t *under = calloc((size_t)w, (size_t)h);
    if (!px || !t || !under) { free(px); free(under); if (t) SDL_DestroyTexture(t); return; }
    free(a->scr.px);
    free(a->under);
    a->under = under;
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
    else if (kind == USE_PUSH) q = (SDL_FRect){ x - 5, y - 4, 42, 41 };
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
    int i = pick_creature(a);
    if (i < 0) return 0;
    Creature *c = &a->world.fight.c[i];
    if (creature_talks(&a->world, c) && (a->classic || !(c->flags & C_HOSTILE))) { talk_to(a, i); return 1; }
    if (a->classic) return 0;
    a->want = USE_NONE;
    if (creature_person(&a->world, c)) return 1;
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
    if (world_use_kind(&a->world, r, c) == USE_LADDER && lv_of(a)->tile[r][c] != 0x25) { /* whoever walks into a ladder climbs it */
        a->want = USE_LADDER;
        a->want_row = r;
        a->want_col = c;
    }
}

static const SDL_Color gold = { 255, 208, 96, 255 };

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

/* ---- Boxes in the original's own art ---- */

/* A clean picture to draw a box on; one at a time. */
static Screen *plate(App *a, int w, int h)
{
    if (w * h > a->plate_size) {
        uint8_t *px = realloc(a->plate.px, (size_t)w * h);
        if (!px) { a->quit = 1; return &a->plate; }
        a->plate.px = px;
        a->plate_size = w * h;
    }
    a->plate.w = w;
    a->plate.h = h;
    memset(a->plate.px, CLEAR, (size_t)w * h);
    return &a->plate;
}

static void plate_show(App *a, int x, int y, int k)
{
    const Screen *s = &a->plate;
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s->w, s->h);
    void *px;
    int pitch;
    if (!t) return;
    if (SDL_LockTexture(t, NULL, &px, &pitch) == 0) {
        for (int r = 0; r < s->h; r++)
            for (int c = 0; c < s->w; c++) {
                int v = s->px[r * s->w + c];
                const uint8_t *p = a->game.palette + v * 3;
                ((uint32_t *)((char *)px + r * pitch))[c] = v == CLEAR ? 0 : 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        SDL_UnlockTexture(t);
    }
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_RenderCopy(a->ren, t, NULL, &(SDL_Rect){ x, y, s->w * k, s->h * k });
    SDL_DestroyTexture(t);
}

/* ---- Smooth pictures and lettering on a plate: Modern's conversations ---- */

static void fine_forget(App *a)
{
    for (int k = 0; k < HANDS_OF_LETTERS; k++) {
        for (int i = 0; i < 128; i++) free(a->letters[k].ink[i]);
        memset(&a->letters[k], 0, sizeof a->letters[k]);
    }
}

static void fine_add(App *a, Fine f)
{
    if (a->fines == a->fine_room) {
        int room = a->fine_room ? a->fine_room * 2 : 256;
        Fine *more = realloc(a->fine, sizeof *more * room);
        if (!more) return;
        a->fine = more;
        a->fine_room = room;
    }
    a->fine[a->fines++] = f;
}

typedef struct { uint32_t *px; int w, h; } Canvas;

static void fine_dot(const Canvas *c, int x, int y, uint32_t colour, int much)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || much <= 0) return;
    uint32_t *p = c->px + (size_t)y * c->w + x, old = *p;
    int all = much + (int)(old >> 24) * (255 - much) / 255; /* what is under it may be see-through */
    uint32_t out = (uint32_t)all << 24;
    for (int i = 0; i < 24; i += 8) {
        int from = old >> i & 255, to = colour >> i & 255;
        out |= (uint32_t)(from + (to - from) * much / all) << i;
    }
    *p = out;
}

/* A line of lettering, k of the canvas's pixels to a unit. edge: the dark round the letters, drawn for all of them before any ink */
static void fine_line(App *a, const Canvas *c, const char *t, float k, float x0, float y0, int tint, int edge)
{
    int at = 0;
    for (int i = 0; i < HANDS_OF_LETTERS; i++) {
        if (a->letters[i].k == k) { at = i; break; }
        if (a->letters[i].used < a->letters[at].used) at = i;
    }
    if (a->letters[at].k != k) { /* the size not used for longest makes room */
        for (int i = 0; i < 128; i++) { free(a->letters[at].ink[i]); a->letters[at].ink[i] = NULL; }
        a->letters[at].k = k;
    }
    a->letters[at].used = ++a->letter_turn;
    Ink **letter = a->letters[at].ink;
    for (; *t; x0 += letter_wide((unsigned char)*t) * k, t++) {
        int n = (unsigned char)*t < 128 ? *t : '?';
        if (n == ' ') continue;
        if (!letter[n]) letter[n] = letter_draw(n, k, &a->letters[at].w, &a->letters[at].h);
        if (!letter[n]) continue;
        int left = (int)floorf(x0 - LETTER_LEFT * k + 0.5f), top = (int)floorf(y0 - k + 0.5f);
        for (int y = 0; y < a->letters[at].h; y++) {
            int down = y * 255 / a->letters[at].h, v = 190 - down / 5;
            uint32_t ink = tint == TINT_GREY ? (uint32_t)(v << 16 | v << 8 | v) : tint == TINT_BLUE ? (uint32_t)((150 - down / 4) << 16 | (215 - down / 5) << 8 | 255) : tint == TINT_RED ? (uint32_t)((250 - down / 8) << 16 | (90 - down / 5) << 8 | (80 - down / 5)) : (uint32_t)((255 - down / 10) << 16 | (232 - down / 4) << 8 | (120 - down / 2 < 0 ? 0 : 120 - down / 2));
            for (int x = 0; x < a->letters[at].w; x++) {
                Ink i = letter[n][y * a->letters[at].w + x];
                fine_dot(c, left + x, top + y, edge ? 0x1C1004 : ink, edge ? i.edge * 4 / 5 : i.ink);
            }
        }
    }
}

static void fine_words(App *a, const Canvas *c, const Fine *f, int edge)
{
    float w = 0;
    if (f->h) for (const char *t = f->words; *t; t++) w += letter_wide((unsigned char)*t) * LETTER_SIZE; /* x is where it ends */
    fine_line(a, c, f->words, a->fine_scale * LETTER_SIZE, (f->x - w) * a->fine_scale, (float)f->y * a->fine_scale, f->tint, edge);
}

static void fine_box(App *a, const Canvas *c, const Fine *f)
{
    const uint8_t *p = a->game.palette + OUTLINE_BLUE * 3;
    uint32_t blue = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
    float k = a->fine_scale, r = 3 * k, mx = (f->x + f->w / 2.0f) * k, my = (f->y + f->h / 2.0f) * k, hw = (f->w - 1) * k / 2 - r, hh = (f->h - 1) * k / 2 - r;
    for (int y = (int)(f->y * k); y < (f->y + f->h) * k; y++)
        for (int x = (int)(f->x * k); x < (f->x + f->w) * k; x++) {
            float dx = fabsf(x + 0.5f - mx) - hw, dy = fabsf(y + 0.5f - my) - hh;
            float d = (dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) : dx > dy ? dx : dy) - r, v = k * 0.4f + 0.5f - fabsf(d);
            fine_dot(c, x, y, blue, v <= 0 ? 0 : v >= 1 ? 255 : (int)(v * 255));
        }
}

/* A painted portrait, portraits/NN.bmp beside the program, or NULL. Square, 32 bits with alpha. */
static SDL_Surface *painted(App *a, int face)
{
    if (face < 0 || face >= FACES) return NULL;
    if (!a->paint_tried[face]) {
        char name[1100], *base = SDL_GetBasePath();
        a->paint_tried[face] = 1;
        snprintf(name, sizeof name, "%sportraits/%02d.bmp", base ? base : "", face);
        SDL_free(base);
        SDL_Surface *in = SDL_LoadBMP(name);
        if (in && in->w == in->h && in->w >= FACE_SIDE && in->w <= 2048) a->painted[face] = SDL_ConvertSurfaceFormat(in, SDL_PIXELFORMAT_ARGB8888, 0);
        SDL_FreeSurface(in);
    }
    return a->painted[face];
}

/* f->w is the portrait, f->h 1 when it looks the other way, f->tint how solid it is (255: wholly) */
static void fine_face(App *a, const Canvas *c, const Fine *f)
{
    const SDL_Surface *im = painted(a, f->w);
    int n = (int)(FACE_SIDE * a->fine_scale + 0.5f), left = (int)(f->x * a->fine_scale + 0.5f), top = (int)(f->y * a->fine_scale + 0.5f);
    if (!im) return;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            uint64_t sum[3] = { 0 }, all = 0, m = 0;
            int v0 = y * im->h / n, v1 = (y + 1) * im->h / n, u0 = x * im->w / n, u1 = (x + 1) * im->w / n;
            for (int v = v0; v < v1 || v == v0; v++)
                for (int u = u0; u < u1 || u == u0; u++, m++) {
                    uint32_t p = ((const uint32_t *)((const char *)im->pixels + v * im->pitch))[u], much = p >> 24;
                    for (int i = 0; i < 3; i++) sum[i] += (p >> (i * 8) & 255) * much;
                    all += much;
                }
            if (all) fine_dot(c, left + (f->h ? n - 1 - x : x), top + y,
                              (uint32_t)(sum[2] / all << 16 | sum[1] / all << 8 | sum[0] / all), (int)(all * f->tint / (m * 255)));
        }
}

/* How much of a unit square shape is at (x, y): a rounded box with its middle at (mx, my). Below 0 is inside. */
static float round_box(float x, float y, float mx, float my, float hw, float hh, float r)
{
    float dx = fabsf(x - mx) - hw + r, dy = fabsf(y - my) - hh + r;
    return (dx > 0 && dy > 0 ? hypotf(dx, dy) : dx > dy ? dx : dy) - r;
}

/* A mouse of 7 x 8 with button f->tint lit (0 left, 1 middle, 2 right), or an arrow for Shift. */
static void fine_mark(App *a, const Canvas *c, const Fine *f)
{
    float k = a->fine_scale;
    for (int py = (int)((f->y - 1) * k); py < (f->y + 10) * k; py++)
        for (int px = (int)((f->x - 1) * k); px < (f->x + 9) * k; px++) {
            float x = (px + 0.5f) / k - f->x, y = (py + 0.5f) / k - f->y, d;
            uint32_t ink = 0xF0D070;
            if (f->what == FINE_SHIFT) {
                float head = fmaxf((fabsf(x - 3.5f) - y) * 0.707f, y - 4), stem = round_box(x, y, 3.5f, 5.5f, 1.3f, 2, 0.2f);
                d = head < stem ? head : stem;
            } else {
                d = round_box(x, y, 3.5f, 4, 3.3f, 4, 2);
                if (d < -0.8f) {
                    int part = x < 2.6f ? 0 : x > 4.4f ? 2 : 1;
                    ink = y < 3.7f && part == f->tint ? 0xE03020 : y > 3.7f && y < 4.3f ? 0x1C1004 : 0x6A6A70;
                }
            }
            float all = 0.5f - (d - 0.9f) * k, in = 0.5f - d * k;
            fine_dot(c, px, py, 0x1C1004, all <= 0 ? 0 : all >= 1 ? 255 : (int)(all * 255));
            fine_dot(c, px, py, ink, in <= 0 ? 0 : in >= 1 ? 255 : (int)(in * 255));
        }
}

static void fine_all(App *a, const Canvas *c)
{
    for (int pass = 0; pass < 3; pass++)
        for (int i = 0; i < a->fines; i++) {
            const Fine *f = a->fine + i;
            if (f->what == FINE_WORDS) { if (pass) fine_words(a, c, f, pass == 1); }
            else if (!pass) { if (f->what == FINE_FACE) fine_face(a, c, f); else if (f->what == FINE_BOX) fine_box(a, c, f); else fine_mark(a, c, f); }
        }
}

/* ---- Painted pictures, for Modern ---- */

static SDL_Surface *paint_load(const char *folder, int id, int frame)
{
    char name[1100], *base = SDL_GetBasePath();
    snprintf(name, sizeof name, frame < 0 ? "%s%s/%02d.bmp" : "%s%s/%d-%d.bmp", base ? base : "", folder, id, frame);
    SDL_free(base);
    SDL_Surface *in = SDL_LoadBMP(name), *out = in ? SDL_ConvertSurfaceFormat(in, SDL_PIXELFORMAT_ARGB8888, 0) : NULL;
    SDL_FreeSurface(in);
    return out;
}

/* Smaller, each new pixel the mean of those it covers. */
static SDL_Surface *paint_shrink(SDL_Surface *in, int w, int h)
{
    SDL_Surface *out = w < in->w && h < in->h ? SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888) : NULL;
    if (!out) return in;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            double sum[3] = { 0 }, all = 0, m = 0, top = (double)y * in->h / h, low = (double)(y + 1) * in->h / h, left = (double)x * in->w / w, right = (double)(x + 1) * in->w / w;
            for (int v = (int)top; v < low && v < in->h; v++)
                for (int u = (int)left; u < right && u < in->w; u++) {
                    double part = (fmin(v + 1, low) - fmax(v, top)) * (fmin(u + 1, right) - fmax(u, left));
                    uint32_t p = ((const uint32_t *)((const char *)in->pixels + v * in->pitch))[u];
                    for (int i = 0; i < 3; i++) sum[i] += (p >> (i * 8) & 255) * part * (p >> 24);
                    all += part * (p >> 24);
                    m += part;
                }
            ((uint32_t *)((char *)out->pixels + y * out->pitch))[x] = all <= 0 ? 0 : (uint32_t)(all / m + 0.5) << 24 | (uint32_t)(sum[2] / all + 0.5) << 16 | (uint32_t)(sum[1] / all + 0.5) << 8 | (uint32_t)(sum[0] / all + 0.5);
        }
    SDL_FreeSurface(in);
    return out;
}

static void paint_forget(App *a)
{
    for (int i = 0; i < a->paints; i++) if (a->paint[i].t) SDL_DestroyTexture(a->paint[i].t);
    a->paints = 0;
}

/* A picture to be shown with each of the original's pixels `scale` wide and `high` times as high. NULL if there is none at all.
 * own_w, own_h: its size, when that is not RESOURCE's. */
static const Paint *paint_find(App *a, int id, int frame, float scale, int own_w, int own_h, float high)
{
    for (int i = 0; i < a->paints; i++)
        if (a->paint[i].id == id && a->paint[i].frame == frame) {
            if (a->paint[i].scale == scale || !a->paint[i].painted) return a->paint[i].t ? &a->paint[i] : NULL;
            SDL_DestroyTexture(a->paint[i].t);
            a->paint[i] = a->paint[--a->paints];
            break;
        }
    if (a->paints == a->paint_room) {
        Paint *more = realloc(a->paint, sizeof *more * (size_t)(a->paint_room + 64));
        if (!more) return NULL;
        a->paint = more;
        a->paint_room += 64;
    }
    const Image vines = { .frames = 1, .w = frame / 1000, .h = frame % 1000 }, *im = id == VINES ? &vines : game_image(&a->game, id);
    Paint *p = &a->paint[a->paints];
    if (!im) return NULL;
    *p = (Paint){ .id = id, .frame = frame, .w = own_w ? own_w : im->w, .h = own_h ? own_h : im->h == 1 ? im->frames : im->h, .scale = scale };
    int face = id - a->game.art_portrait;
    SDL_Surface *s = face >= 0 && face < FACES ? paint_load("portraits", face, -1) : paint_load("pictures", id, frame);
    p->painted = s != NULL;
    if (s) s = paint_shrink(s, (int)(p->w * scale + 0.5f), (int)(p->h * scale * high + 0.5f));
    else if (id != VINES && !own_w && (im->h == 1 || frame < im->frames)) {
        s = SDL_CreateRGBSurfaceWithFormat(0, p->w, p->h, 32, SDL_PIXELFORMAT_ARGB8888);
        for (int i = 0; s && i < p->w * p->h; i++) {
            int v = im->pixels[(im->h == 1 ? 0 : frame * p->w * p->h) + i];
            const uint8_t *c = a->game.palette + v * 3;
            ((uint32_t *)((char *)s->pixels + i / p->w * s->pitch))[i % p->w] = v == im->transparent ? 0 : 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
        }
    }
    p->t = s ? SDL_CreateTextureFromSurface(a->ren, s) : NULL;
    SDL_FreeSurface(s);
    a->paints++;
    if (!p->t) return NULL;
    SDL_SetTextureBlendMode(p->t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(p->t, p->painted ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
    return p;
}

static const Paint *paint_get(App *a, int id, int frame, float scale) { return paint_find(a, id, frame, scale, 0, 0, 1); }

/* Rows from to to of a picture whose top left corner is at (x, y) on the window. flip: mirrored. solid: 255 wholly. black: only its shadow. */
static void paint_put(App *a, int id, int frame, float x, float y, float k, int from, int to, int flip, int solid, int black)
{
    const Paint *p = paint_get(a, id, frame, k);
    int w, h;
    if (!p || from < 0 || from >= p->h) return;
    if (to > p->h) to = p->h;
    if (to <= from) return;
    SDL_QueryTexture(p->t, NULL, NULL, &w, &h);
    SDL_Rect part = { 0, from * h / p->h, w, to * h / p->h - from * h / p->h };
    SDL_FRect on = { x, y + from * k, p->w * k, (to - from) * k };
    SDL_SetTextureAlphaMod(p->t, (Uint8)solid);
    SDL_SetTextureColorMod(p->t, black ? 0 : 255, black ? 0 : 255, black ? 0 : 255);
    SDL_RenderCopyExF(a->ren, p->t, &part, &on, 0, NULL, flip ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
}

/* A picture of an effect whose lines are pushed aside, each on its own: smoke, a ghost, a wall that parts. */
static void paint_bend(App *a, const EffectPut *q, float x, float y, float k)
{
    const Paint *p = paint_get(a, q->id, q->frame, k);
    int w, h, smooth;
    if (!p) return;
    SDL_QueryTexture(p->t, NULL, NULL, &w, &h);
    SDL_SetTextureAlphaMod(p->t, 255);
    SDL_SetTextureColorMod(p->t, 255, 255, 255);
    for (int v = 0; v < h; v++) {
        double at = (v + 0.5) * p->h / h, by;
        if (at < q->top) continue;
        by = effect_bend(q, (int)at, &smooth);
        if (smooth) { /* between the middles of two lines */
            int up = (int)floor(at - 0.5), low = up + 1 < p->h ? up + 1 : up;
            double one = effect_bend(q, up < 0 ? 0 : up, &smooth), two = effect_bend(q, low, &smooth);
            by = one + (two - one) * (at - 0.5 - up);
        }
        SDL_RenderCopyF(a->ren, p->t, &(SDL_Rect){ 0, v, w, 1 }, &(SDL_FRect){ x + (float)floor(by * k + 0.5), y + (float)v, (float)w, 1 });
    }
}

/* The effect going on, from painted pictures; or nothing when one of them is missing. */
static void draw_effect(App *a, SDL_Rect to)
{
    EffectPut put[EFFECT_PUTS];
    int w, h, n = a->classic ? 0 : effect_list(&a->game, a->effect, a->effect_t, put);
    float k = (float)a->zoom, x = to.x + a->effect_x * k, y = to.y + a->effect_y * k;
    if (!n) return;
    effect_framed(a->effect, &w, &h);
    const Paint *p = paint_get(a, VINES, (w + 16) * 1000 + h + 16, k);
    for (int i = 0; i < n && p; i++) { p = paint_get(a, put[i].id, put[i].frame, k); if (p && !p->painted) p = NULL; }
    if (!p) return;
    SDL_Rect in = { (int)x, (int)y, (int)(w * k), (int)(h * k) };
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
    SDL_RenderFillRect(a->ren, &(SDL_Rect){ in.x - a->zoom * 6, in.y - a->zoom * 6, in.w + a->zoom * 12, in.h + a->zoom * 12 });
    for (int i = 0; i < n; i++) {
        int left = put[i].left < 0 ? 0 : put[i].left, right = put[i].right > w ? w : put[i].right;
        SDL_RenderSetClipRect(a->ren, &(SDL_Rect){ in.x + (int)(left * k), in.y, (int)((right - left) * k), in.h });
        if (effect_bent(&put[i])) paint_bend(a, &put[i], x + put[i].x * k, y + put[i].y * k, k);
        else paint_put(a, put[i].id, put[i].frame, x + put[i].x * k, y + put[i].y * k, k, 0, 1000, put[i].mirror, 255, put[i].dark);
    }
    SDL_RenderSetClipRect(a->ren, NULL);
    paint_put(a, VINES, (w + 16) * 1000 + h + 16, x - 8 * k, y - 8 * k, k, 0, 1000, 0, 255, 0);
}

/* Modern's panel is painted when its wall is there; the files are looked for once. */
static int panel_painted(App *a)
{
    enum { WALL = 3 };
    if (!a->panel_look) {
        const Paint *p = paint_get(a, WALL, 0, 1);
        a->panel_look = p && p->painted ? 1 : -1;
    }
    return !a->classic && a->panel_look > 0;
}

/* Only the smooth things, over what is on the window already. to: where the whole plate goes, at any size. */
static void fine_over(App *a, SDL_Rect to)
{
    Canvas c = { NULL, to.w, to.h };
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, c.w, c.h);
    c.px = calloc((size_t)c.w * c.h, sizeof *c.px);
    a->fine_scale = (float)to.w / a->plate.w;
    if (t && c.px) {
        fine_all(a, &c);
        SDL_UpdateTexture(t, NULL, c.px, c.w * (int)sizeof *c.px);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_RenderCopy(a->ren, t, NULL, &to);
    }
    free(c.px);
    if (t) SDL_DestroyTexture(t);
}

/* The plate with the smooth things on it, each of its pixels k x k on the window. */
static void fine_show(App *a, int x, int y, int k)
{
    const Screen *s = &a->plate;
    int z = k < FINE_MAX ? k : FINE_MAX, pitch;
    a->fine_scale = (float)z;
    Canvas c = { NULL, s->w * z, s->h * z };
    void *to;
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, c.w, c.h);
    c.px = malloc(sizeof *c.px * c.w * c.h);
    if (t && c.px) {
        for (int r = 0; r < c.h; r++)
            for (int i = 0; i < c.w; i++) {
                int v = s->px[r / z * s->w + i / z];
                const uint8_t *p = a->game.palette + v * 3;
                c.px[r * c.w + i] = v == CLEAR ? 0 : 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        fine_all(a, &c);
        if (SDL_LockTexture(t, NULL, &to, &pitch) == 0) {
            for (int r = 0; r < c.h; r++) memcpy((char *)to + r * pitch, c.px + r * c.w, sizeof *c.px * c.w);
            SDL_UnlockTexture(t);
        }
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        if (z != k) SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        SDL_RenderCopy(a->ren, t, NULL, &(SDL_Rect){ x, y, s->w * k, s->h * k });
    }
    free(c.px);
    if (t) SDL_DestroyTexture(t);
}

static int look_wide(void *who, const char *t);
static void look_words(void *who, int x, int y, const char *t, int tint, int ends);

/* Text in a small box at zoom k. x is its middle, y its bottom. Returns where it went. */
static SDL_Rect tag_at(App *a, int k, int x, int y, int n, const char *const line[], int bright, int tint)
{
    int w = 0, h = 10 * n + 5, rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int sharp = panel_painted(a);
    for (int i = 0; i < n; i++) { int t = (sharp ? look_wide(NULL, line[i]) : hud_text_width(&a->hud, line[i])) + 9; if (t > w) w = t; }
    Screen *s = plate(a, w, h);
    frame_tag(s, &a->game, 0, 0, w, h, bright);
    a->fines = 0;
    for (int i = 0; i < n; i++) {
        if (sharp) look_words(a, 5, 3 + 10 * i, line[i], tint, 0);
        else hud_text_tint(&a->hud, s, 5, 3 + 10 * i, line[i], tint);
    }
    SDL_Rect r = { x - w * k / 2, y - h * k, w * k, h * k };
    if (r.x + r.w > rw) r.x = rw - r.w;
    if (r.x < 0) r.x = 0;
    if (r.y < 0) r.y = 0;
    if (sharp) fine_show(a, r.x, r.y, k);
    else plate_show(a, r.x, r.y, k);
    return r;
}

static SDL_Rect tag(App *a, int x, int y, int n, const char *const line[], int bright, int tint) /* at the panel's zoom */
{
    int px, py;
    return tag_at(a, panel_at(a, &px, &py), x, y, n, line, bright, tint);
}

/* Names and prompts over the dungeon are half as large as the panel's lettering. */
static int half_zoom(const App *a)
{
    int x, y, k = panel_at(a, &x, &y) / 2;
    return k < 1 ? 1 : k;
}

/* Breaks text into lines no wider than that; returns how many. */
enum { WRAP_LINES = 12, WRAP_LEN = 96 };
static int wrap(const App *a, const char *t, int width, char out[WRAP_LINES][WRAP_LEN])
{
    int n = 0;
    while (*t && n < WRAP_LINES) {
        size_t fit = 0;
        for (size_t i = 1; i < WRAP_LEN; i++) {
            if (t[i] && t[i] != ' ') continue;
            snprintf(out[n], WRAP_LEN, "%.*s", (int)i, t);
            if (fit && hud_text_width(&a->hud, out[n]) > width) break;
            fit = i;
            if (!t[i]) break;
        }
        if (!fit) fit = strlen(t) < WRAP_LEN - 1 ? strlen(t) : WRAP_LEN - 1;
        snprintf(out[n++], WRAP_LEN, "%.*s", (int)fit, t);
        t += fit;
        while (*t == ' ') t++;
    }
    return n;
}

/* Where a menu of that size goes, in window pixels: over the dungeon if there is room. Returns the zoom. */
static int menu_spot(const App *a, int w, int h, int *x, int *y)
{
    int rw, rh, px, py;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int k = rw / 320 < rh / 200 ? rw / 320 : rh / 200;
    if (k < 1) k = 1;
    panel_at(a, &px, &py);
    int top = a->classic ? a->view_y : 0;
    *x = (rw - w * k) / 2;
    *y = py - top >= h * k ? top + (py - top - h * k) / 2 : (rh - h * k) / 2;
    return k;
}

static SDL_FRect on_window(int x, int y, int k, SDL_Rect r)
{
    return (SDL_FRect){ (float)(x + r.x * k), (float)(y + r.y * k), (float)(r.w * k), (float)(r.h * k) };
}

static void middle(App *a, Screen *s, int y, const char *t, int tint)
{
    hud_text_tint(&a->hud, s, (s->w - hud_text_width(&a->hud, t)) / 2, y, t, tint);
}

/* The large lettering, in the middle. */
static void large(App *a, Screen *s, int y, const char *t)
{
    int w = 0;
    for (const char *c = t; *c; c++) w += a->big_w[*c & 127];
    int x = (s->w - w) / 2;
    for (; *t; x += a->big_w[*t++ & 127])
        for (int r = 0; r < a->big.h; r++)
            for (int c = 0; c < a->big.w; c++) {
                int v = a->big.pixels[((*t & 127) * a->big.h + r) * a->big.w + c], X = x + c, Y = y + r;
                if (v != a->big.transparent && X >= 0 && Y >= 0 && X < s->w && Y < s->h) s->px[Y * s->w + X] = (uint8_t)v;
            }
}

/* Short messages go along the top of the panel, as in the original; long ones need a box. */
static int fits_strip(const App *a)
{
    return !a->map_open && hud_text_width(&a->hud, a->toast) < 300;
}

/* The panel from painted pictures. Its words wait in a->fine for panel_words(), after the keys' names. */
static void draw_painted(App *a, int x, int y, int s)
{
    SDL_Rect all = { x, y, panel_width(a) * s, (PANEL_MIN + (int)a->lift) * s };
    SDL_RenderSetClipRect(a->ren, &all);
    a->fines = 0;
    for (int i = 0; i < a->hud.puts; i++) {
        const HudPut *p = &a->hud.put[i];
        if (!p->id) look_words(a, p->x, p->y, p->words, p->tint, 0);
        else paint_put(a, p->id, p->frame, (float)(x + p->x * s), (float)(y + p->y * s), (float)s, p->from, p->to, p->flip, p->dark ? 150 : 255, p->dark);
    }
    SDL_RenderSetClipRect(a->ren, NULL);
}

/* They are only drawn again when they have changed. */
static void panel_words(App *a)
{
    int x, y, s = panel_at(a, &x, &y), w = panel_width(a) * s, h = PANEL_H * s;
    if (!a->panel_words || w != a->panel_words_w || h != a->panel_words_h || a->fines != a->panel_fines || memcmp(a->fine, a->panel_fine, sizeof *a->fine * (size_t)a->fines)) {
        Canvas c = { calloc((size_t)w * h, sizeof *c.px), w, h };
        Fine *kept = realloc(a->panel_fine, sizeof *kept * (size_t)(a->fines + 1));
        if (a->panel_words) SDL_DestroyTexture(a->panel_words);
        a->panel_words = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (kept) a->panel_fine = kept;
        if (!c.px || !a->panel_words || !kept) { free(c.px); return; }
        a->panel_words_w = w;
        a->panel_words_h = h;
        a->panel_fines = a->fines;
        if (a->fines) memcpy(kept, a->fine, sizeof *kept * (size_t)a->fines);
        a->fine_scale = (float)s;
        fine_all(a, &c);
        SDL_UpdateTexture(a->panel_words, NULL, c.px, w * (int)sizeof *c.px);
        SDL_SetTextureBlendMode(a->panel_words, SDL_BLENDMODE_BLEND);
        free(c.px);
    }
    SDL_Rect from = { 0, 0, w, (PANEL_MIN + (int)a->lift) * s }, to = { x, y, from.w, from.h };
    SDL_RenderCopy(a->ren, a->panel_words, &from, &to);
}

static void draw_panel(App *a)
{
    int x, y, s = panel_at(a, &x, &y), pitch;
    void *px;
    const char *say = a->toast_left > 0 && !a->asking && fits_strip(a) ? a->toast : NULL;
    int hx, hy;
    a->hud.why = !a->classic && panel_hit(a) == HUD_STATS && panel_mouse(a, &hx, &hy) ? hud_stat_at(&a->hud, hx, hy) : -1;
    a->hud.painting = panel_painted(a);
    hud_draw(&a->hud, &a->world, slot_at(a), a->drag, say);
    if (a->hud.painting) { draw_painted(a, x, y, s); return; }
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
    if (panel_painted(a)) {
        int id = a->game.art_icon + item_icon(&a->world, a->world.pack[a->drag]);
        paint_put(a, id, 0, a->mx - q / 2, a->my - q / 2, (float)s, 0, PANEL_H, 0, 255, 0);
        return;
    }
    ui_icon(&a->ui, item_icon(&a->world, a->world.pack[a->drag]), (SDL_FRect){ a->mx - q / 2, a->my - q / 2, q, q });
}

/* Name of the item under the mouse, for when the blue gem is out of sight. */
static void draw_slot_label(App *a)
{
    int s = slot_at(a), x, y, k = panel_at(a, &x, &y), h0 = panel_hit(a), bottom = a->my - 8 * k;
    if (a->classic) return;
    char text[100], why[WHY_MAX][WHY_LEN];
    const char *line[WHY_MAX] = { text };
    if (h0 >= HUD_SPELL && h0 < HUD_SPELL + CLASSES) {
        const Magic *m = &a->world.magic;
        int cls = h0 - HUD_SPELL, spell = cls * 10 + m->chosen[cls];
        char sp[40];
        spell_name(&a->world, spell, sp, sizeof sp);
        if (m->ready[spell]) snprintf(text, sizeof text, "%s x%d, costs %d (F%d)", sp, m->ready[spell], spell_cost(&a->world, spell), cls + 1);
        else snprintf(text, sizeof text, "Nothing memorised (F10)");
        tag(a, a->mx, bottom, 1, line, 0, TINT_NONE);
        return;
    }
    int lines = a->hud.why >= 0 && a->drag < 0 && a->lift <= 100 ? hud_why(&a->world, a->hud.why, why) : 0;
    if (lines) {
        for (int i = 0; i < lines; i++) line[i] = why[i];
        tag(a, a->mx, bottom, lines, line, 0, TINT_NONE);
        return;
    }
    if (s < 0 || a->drag >= 0 || a->world.pack[s] < 0 || a->lift > 100) return;
    item_name(&a->world, a->world.pack[s], text, sizeof text);
    tag_at(a, half_zoom(a), a->mx, bottom, 1, line, 0, TINT_NONE);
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
    char part[WRAP_LINES][WRAP_LEN];
    int left, top, z = panel_at(a, &left, &top), n = wrap(a, line, MEMO_W * s / z - 10, part);
    const char *l[WRAP_LINES];
    for (int i = 0; i < n; i++) l[i] = part[i];
    tag(a, x + MEMO_W * s / 2, y + MEMO_H * s + (10 * n + 7) * z, n, l, 0, TINT_NONE);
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

/* Modern: turn a little if that puts a Kano door in the line of fire, or a boulder. 1 if there is one. */
static int aim_kano(App *a)
{
    static const int turns[3] = { 0, 1, 7 };
    const Level *lv = lv_of(a);
    if (a->classic) return 0;
    for (int i = 0; i < 3; i++) {
        int f = (a->hero.facing + turns[i]) & 7, r = a->hero.row, c = a->hero.col;
        do {
            r += face_step[f][0];
            c += face_step[f][1];
            if (f % 2 == 0 && rocks_resting(&a->world, r, c) >= 0) { a->hero.facing = a->world.facing = f; return 1; }
        } while (open_square(lv, r, c));
        if (r < 0 || c < 0 || r >= lv->h || c >= lv->w || !lv->seen[r][c] || !(lv->sq[r][c].flags & SQ_GATE)) continue;
        if (!(lv->gates[lv->sq[r][c].value].state & 0x20)) continue;
        a->hero.facing = a->world.facing = f;
        return 1;
    }
    return 0;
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
    int spell = cls * 10 + a->world.magic.chosen[cls], px, py, t = a->target, was = a->hero.facing;
    if (!a->classic && spell_aimed(spell)) { /* toward the mouse, or the enemy being fought when a gem was clicked */
        if (!panel_mouse(a, &px, &py)) a->hero.facing = a->world.facing = mouse_facing(a);
        else if (t >= 0) a->hero.facing = a->world.facing = facing_to(a, &a->world.fight.c[t]);
    }
    if (spell == SPELL_KANO && !aim_kano(a) && !a->classic) { /* nothing to open that way: is there where the hero looked already? */
        int mouse = a->hero.facing;
        a->hero.facing = was;
        if (!aim_kano(a)) a->hero.facing = mouse;
        a->world.facing = a->hero.facing;
    }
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

static SDL_Rect create_spot(const App *a);
static void tall_show(App *a, const Screen *s, const uint8_t palette[768]);
static void look_outline(void *who, int x, int y, int w, int h);
static int look_face(void *who, int face, int x, int y);

enum { M_RESUME, M_SAVE, M_LOAD, M_MODE, M_FULL, M_NEW, M_QUIT, M_COUNT, /* Modern's lines; the rest only Classic has */ M_DELETE = M_COUNT, M_RENAME, M_DISK, M_GAME, M_ALL };
enum { MENU_COLS = 38, LIST_COLS = 24 };

static void menu_name(const App *a, int i, char *out, size_t n)
{
    static const char *const name[M_COUNT] = { "Resume", "Save", "Load", "", "", "New game", "Save and quit" };
    snprintf(out, n, "%s", name[i]);
    if (i == M_MODE) snprintf(out, n, "Mode: %s", a->classic ? "Classic" : "Modern");
    if (i == M_FULL) snprintf(out, n, "Fullscreen: %s", a->full ? "on" : "off");
}

/* The original's options were two paragraphs with the choices underlined; * marks them, and @ is the hero.
 * The one for disks is the player's own text 0x17D. */
static const char menu_words[] = "\"@, this is the game options menu. The *Mode is %s. *Fullscreen is %s. "
    "You may also *Quit, which saves first, *Start a new game, or go to the *Disk options menu. "
    "Press the ESCape key or the right mouse button to return to the game.\"";
static const int8_t menu_order[2][5] = { { M_MODE, M_FULL, M_QUIT, M_NEW, M_DISK }, { M_SAVE, M_LOAD, M_DELETE, M_RENAME, M_GAME } };
static const char menu_letter[2][6] = { "mfqsd", "srdcg" };

/* Lays out the paragraph, drawing it when s is given. Finds where each choice is. */
static void menu_text(App *a, Screen *s, SDL_Rect at[M_ALL])
{
    char text[500], own[400], word[40];
    int x = 66, y = 11, n = 0;
    const char *hero = a->world.story.name[0] ? a->world.story.name : "Hero";
    char *disk = a->disks ? text_load(&a->game.text, 0x17D) : NULL;
    snprintf(own, sizeof own, menu_words, a->classic ? "Classic" : "Modern", a->full ? "on" : "off");
    const char *from = disk ? disk : own, *who = strchr(from, '@');
    if (who) snprintf(text, sizeof text, "%.*s%s%s", (int)(who - from), from, hero, who + 1);
    else snprintf(text, sizeof text, "%s", from);
    free(disk);
    memset(at, 0, M_ALL * sizeof *at);
    for (const char *t = text; *t; ) {
        int len = 0, choice = *t == '*';
        t += choice;
        while (*t && *t != ' ' && len < 39) word[len++] = *t++;
        word[len] = 0;
        while (*t == ' ') t++;
        int w = hud_text_width(&a->hud, word);
        if (x + w > MENU_COLS * 8 - 12) { y += 12; x = y < 58 ? 66 : 20; }
        if (s) hud_text_tint(&a->hud, s, x, y, word, TINT_NONE);
        if (choice) {
            while (len && !isalpha((unsigned char)word[len - 1])) word[--len] = 0;
            int u = hud_text_width(&a->hud, word);
            if (n < 5) at[menu_order[a->disks][n++]] = (SDL_Rect){ x - 1, y - 1, u + 2, 12 };
            if (s) frame_underline(s, &a->game, x - 1, y + 10, u);
        }
        x += w + hud_text_width(&a->hud, " ");
    }
}

/* Classic has the paragraph, Modern a list. */
static void menu_size(const App *a, int *cols, int *rows)
{
    *cols = a->classic ? MENU_COLS : LIST_COLS;
    *rows = a->classic ? 13 : 16;
}

static SDL_Rect menu_line(App *a, int i)
{
    SDL_Rect at[M_ALL];
    if (!a->classic && i >= M_COUNT) return (SDL_Rect){ 0, 0, 0, 0 };
    if (!a->classic) return (SDL_Rect){ 14, 25 + 12 * i, LIST_COLS * 8 - 28, 13 };
    menu_text(a, NULL, at);
    return at[i];
}

static SDL_FRect menu_rect(App *a, int i)
{
    int x, y, cols, rows;
    menu_size(a, &cols, &rows);
    int k = menu_spot(a, cols * 8, rows * 8, &x, &y);
    return on_window(x, y, k, menu_line(a, i));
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

/* ---- The lists of saves: save, restore, delete, change a name ---- */

enum { ART_ARROWS = 2, ART_DISKS = 93 };
enum { LIST_NONE, LIST_SAVE, LIST_LOAD, LIST_DELETE, LIST_RENAME };
enum { ASK_NONE, ASK_NAME, ASK_REPLACE, ASK_DELETE }; /* the last two in Modern only: the original does it at once */
enum { LIST_W = 38 * 8, LIST_H = 15 * 8 };            /* CODE.2 0048:8439 */
enum { NAME_W = 30 * 8, NAME_H = 6 * 8, NAME_ROOM = 0xB3 }; /* 0048:871d */
enum { B_BACK, B_RENAME, B_DELETE, B_DO, BUTTONS };   /* under Modern's list */
enum { IS_ROW, IS_ALL, IS_UP, IS_DOWN, IS_BUTTON };

static int list_rows(const App *a) { return a->classic ? 7 : 11; }

static SDL_FRect list_rect(App *a, int what, int i)
{
    int x, y, k = menu_spot(a, a->classic ? LIST_W : TALL_W, a->classic ? LIST_H : SHEET_H, &x, &y);
    SDL_Rect r = { 0, 0, LIST_W, LIST_H };
    if (!a->classic) {
        SDL_Rect to = create_spot(a);
        float z = to.w / (float)TALL_W;
        r = what == IS_ALL ? (SDL_Rect){ 0, 0, TALL_W, SHEET_H } : what == IS_ROW ? (SDL_Rect){ 88, 27 + 12 * i, 216, 12 } :
            what == IS_BUTTON ? (SDL_Rect){ 12 + 74 * i, 179, 72, 12 } : (SDL_Rect){ 0, 0, 0, 0 };
        return (SDL_FRect){ to.x + r.x * z, to.y + r.y * z, r.w * z, r.h * z };
    }
    if (what == IS_ROW) r = (SDL_Rect){ 32, 26 + 12 * i, 200, 12 };
    else if (what != IS_ALL) r = what == IS_BUTTON ? (SDL_Rect){ 0, 0, 0, 0 } : (SDL_Rect){ what == IS_UP ? 260 : 278, 9, 16, 16 };
    return on_window(x, y, k, r);
}

static void saves_dir(char *out, size_t n) { config_file(out, n, ""); }

static void list_read(App *a)
{
    char dir[1200];
    int mode = a->list_open, first = mode == LIST_SAVE;
    saves_dir(dir, sizeof dir);
    if (first) a->save[0] = (Save){ .kind = SAVE_NEW, .info = { .face = -1 } };
    a->list_count = first + saves_list(dir, a->folder, mode != LIST_LOAD, a->save + first);
}

static void list_move(App *a, int to)
{
    int rows = list_rows(a);
    a->list_at = to >= a->list_count ? a->list_count - 1 : to;
    if (a->list_at < 0) a->list_at = 0;
    if (a->list_at < a->list_top) a->list_top = a->list_at;
    if (a->list_at >= a->list_top + rows) a->list_top = a->list_at - rows + 1;
}

static void list_show(App *a, int mode)
{
    if (mode == LIST_SAVE && (a->no_game || !a->keep || a->world.fight.dead)) { a->menu_open = 0; toast(a, "You can not save now."); return; }
    a->list_open = mode;
    a->list_ask = a->list_at = a->list_top = 0;
    a->list_say[0] = 0;
    a->list_fresh = 1;
    list_read(a);
    if (a->list_count) return;
    a->list_open = a->menu_open = 0;
    toast(a, mode == LIST_LOAD ? "There is no saved game to load." : "There are no saved games yet.");
}

static void list_close(App *a) { a->list_open = a->list_ask = 0; }

/* One of the original's messages, without its quotation marks. Modern keeps the list up, with the message in it. */
static void list_tell(App *a, uint32_t text, const char *ours, int stay)
{
    char *t = text ? text_load(&a->game.text, text) : NULL;
    size_t n = t ? strlen(t) : 0;
    char s[sizeof a->list_say];
    if (n > 2 && t[0] == '"') snprintf(s, sizeof s, "%.*s", (int)n - 2, t + 1);
    else snprintf(s, sizeof s, "%s", ours);
    free(t);
    if (stay && !a->classic) { snprintf(a->list_say, sizeof a->list_say, "%s", s); return; }
    list_close(a);
    a->menu_open = 0;
    toast(a, s);
}

/* What a save is called on the list. */
static const char *save_label(const Save *s)
{
    return s->kind == SAVE_NEW ? "Add a new save game" : s->kind == SAVE_AUTO ? "Autosave" : s->kind == SAVE_QUICK ? "Quick save" : s->info.name[0] ? s->info.name : "(no name)";
}

static void list_save(App *a, int slot, const char *name)
{
    char dir[1200], path[1300];
    saves_dir(dir, sizeof dir);
    saves_path(dir, &(Save){ .kind = SAVE_NAMED, .slot = slot }, path, sizeof path);
    int bad = world_save_as(&a->world, path, name);
    list_tell(a, bad ? 0x182 : 0x17E, bad ? "The game could not be saved." : "Game saved.", 0);
}

static void list_load(App *a, const Save *s)
{
    World *w = &a->world;
    char dir[1200], path[1300];
    saves_dir(dir, sizeof dir);
    saves_path(dir, s, path, sizeof path);
    if (s->kind == SAVE_OLD ? og_load(w, a->folder, s->slot) : world_load(w, path)) { list_tell(a, 0, "That save could not be read.", 1); return; }
    double row = (w->hx - 8) / 32.0, col = (w->hy + 8) / 32.0;
    list_close(a);
    a->menu_open = 0;
    if (a->creating) { /* from the title */
        a->creating = a->no_game = 0;
        create_close(&a->create);
        SDL_ShowCursor(1);
    }
    a->page[0] = 0;
    a->drag = -1;
    a->hold = 0.3;
    if (s->kind == SAVE_OLD) a->hero.facing = w->facing;
    place(a);
    if (s->kind == SAVE_OLD && fits(lv_of(a), row, col)) { /* exactly where they stood, not the middle of the square */
        a->row = row;
        a->col = col;
        a->cam_x = floor((col - row) * 32 + 0.5) + 16;
        a->cam_y = floor((col + row) * 16 + 0.5) + 16;
        stand(a);
    }
    toast(a, s->kind == SAVE_OLD ? "Game loaded. The original's save stays as it is." : "Game loaded.");
}

static void list_delete(App *a, const Save *s)
{
    char dir[1200], path[1300];
    saves_dir(dir, sizeof dir);
    saves_path(dir, s, path, sizeof path);
    int bad = s->kind != SAVE_NAMED || remove(path) != 0, at = a->list_at;
    a->list_ask = 0;
    list_tell(a, bad ? 0 : 0x180, bad ? "That save could not be deleted." : "Save game deleted.", 1);
    if (!a->list_open) return;
    list_read(a);
    list_move(a, at);
    if (!a->list_count) list_close(a);
}

static void list_ask_name(App *a)
{
    a->list_ask = ASK_NAME;
    a->list_naming = a->save[a->list_at].kind != SAVE_NEW;
    a->list_name[0] = a->list_say[0] = 0;
    a->list_fresh = 1;
    a->list_blink = 0;
}

/* What Modern calls a save when nothing is typed. */
static void list_own_name(const App *a, char *out, size_t n)
{
    char name[SAVE_NAME];
    const char *hero = a->world.story.name[0] ? a->world.story.name : "Hero";
    snprintf(name, sizeof name, "%.25s, level %d", hero, a->world.no);
    snprintf(out, n, "%s", name);
    for (int i = 2; saves_named(a->save, a->list_count, out) >= 0; i++) snprintf(out, n, "%.40s (%d)", name, i);
}

static void list_named(App *a)
{
    char dir[1200], path[1300], name[SAVE_NAME];
    const Save *s = &a->save[a->list_at];
    snprintf(name, sizeof name, "%s", a->list_name);
    size_t n = strlen(name);
    while (n && name[n - 1] == ' ') name[--n] = 0;
    if (!n && (a->classic || a->list_naming)) { if (a->classic) list_close(a); else a->list_ask = 0; return; }
    if (!n) list_own_name(a, name, sizeof name);
    int other = saves_named(a->save, a->list_count, name);
    if (other >= 0 && !(a->list_naming && other == a->list_at)) { list_tell(a, 0x18D, "You have already used that name for another save game.", 1); return; }
    a->list_ask = 0;
    saves_dir(dir, sizeof dir);
    if (!a->list_naming) {
        int slot = saves_free(dir);
        if (slot < 0) list_tell(a, 0, "Too many saves. Please delete one, then try to save again.", 1);
        else list_save(a, slot, name);
        return;
    }
    saves_path(dir, s, path, sizeof path);
    int bad = world_rename(path, name), at = a->list_at;
    list_tell(a, bad ? 0x178 : 0x177, bad ? "Save game name change failed." : "Save game name changed.", 1);
    if (a->list_open) { list_read(a); list_move(a, at); }
}

/* The chosen line, for what the list is open for. */
static void list_do(App *a, int mode)
{
    if (!a->list_count) return;
    const Save *s = &a->save[a->list_at];
    a->list_say[0] = 0;
    if ((mode == LIST_DELETE || mode == LIST_RENAME) && s->kind != SAVE_NAMED) return;
    if (mode == LIST_LOAD) list_load(a, s);
    else if (mode == LIST_RENAME || s->kind == SAVE_NEW) list_ask_name(a);
    else if (!a->classic) a->list_ask = mode == LIST_SAVE ? ASK_REPLACE : ASK_DELETE;
    else if (mode == LIST_SAVE) list_save(a, s->slot, s->info.name);
    else list_delete(a, s);
}

static void list_yes(App *a)
{
    const Save *s = &a->save[a->list_at];
    if (a->list_ask == ASK_NAME) list_named(a);
    else if (a->list_ask == ASK_REPLACE) list_save(a, s->slot, s->info.name);
    else if (a->list_ask == ASK_DELETE) list_delete(a, s);
}

/* The line under the pointer, or -1. */
static int list_hit(App *a)
{
    for (int i = 0; i < list_rows(a) && a->list_top + i < a->list_count; i++) if (inside(a, list_rect(a, IS_ROW, i))) return a->list_top + i;
    return -1;
}

static int button_hit(App *a)
{
    for (int i = 0; i < BUTTONS; i++) if (inside(a, list_rect(a, IS_BUTTON, i))) return i;
    return -1;
}

/* What is on a button now, or NULL for nothing. */
static const char *button_name(const App *a, int i)
{
    int own = a->list_count && a->save[a->list_at].kind == SAVE_NAMED;
    if (a->list_ask == ASK_NAME) return i == B_BACK ? "Back" : i == B_DO ? (a->list_naming ? "Change" : "Save") : NULL;
    if (a->list_ask) return i == B_BACK ? "No" : i == B_DO ? "Yes" : NULL;
    return i == B_BACK ? "Back" : i == B_DO ? (a->list_open == LIST_SAVE ? "Save" : "Load") : !own ? NULL : i == B_RENAME ? "Rename" : "Delete";
}

static void list_button(App *a, int button)
{
    int i = list_hit(a), b = button_hit(a);
    a->hold = 1e9;
    if (button == SDL_BUTTON_RIGHT) { if (a->list_ask && !a->classic) a->list_ask = 0; else list_close(a); return; }
    if (button != SDL_BUTTON_LEFT) return;
    if (a->list_ask) {
        if (!a->classic && b == B_BACK) a->list_ask = 0;
        else if (!a->classic && b == B_DO) list_yes(a);
        return;
    }
    if (!inside(a, list_rect(a, IS_ALL, 0)) || b == B_BACK) list_close(a);
    else if (b >= 0 && button_name(a, b)) list_do(a, b == B_RENAME ? LIST_RENAME : b == B_DELETE ? LIST_DELETE : a->list_open);
    else if (inside(a, list_rect(a, IS_UP, 0))) list_move(a, a->list_at - list_rows(a));
    else if (inside(a, list_rect(a, IS_DOWN, 0))) list_move(a, a->list_at + list_rows(a));
    else if (i >= 0) { /* Modern: the first click chooses, the second does it */
        int again = a->classic || i == a->list_at;
        a->list_at = i;
        a->list_say[0] = 0;
        if (again) list_do(a, a->list_open);
    }
}

static void list_key(App *a, SDL_Keycode k)
{
    a->list_fresh = 0; /* from here on letters are typed on purpose */
    if (a->list_ask == ASK_NAME) {
        size_t n = strlen(a->list_name);
        a->list_blink = 0;
        if (k == SDLK_ESCAPE) { if (a->classic) list_close(a); else { a->list_ask = 0; a->list_say[0] = 0; } }
        else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) list_named(a);
        else if (k == SDLK_BACKSPACE && n) a->list_name[n - 1] = 0;
        return;
    }
    if (a->list_ask) {
        if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_y) list_yes(a);
        else if (k == SDLK_ESCAPE || k == SDLK_n) a->list_ask = 0;
        return;
    }
    int was = a->list_at;
    if (k == SDLK_ESCAPE) list_close(a);
    else if (k == SDLK_UP || k == SDLK_w) list_move(a, a->list_at - 1);
    else if (k == SDLK_DOWN || k == SDLK_s) list_move(a, a->list_at + 1);
    else if (k == SDLK_PAGEUP) list_move(a, a->list_at - list_rows(a));
    else if (k == SDLK_PAGEDOWN) list_move(a, a->list_at + list_rows(a));
    else if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE || k == SDLK_e) list_do(a, a->list_open);
    else if (!a->classic && (k == SDLK_r || k == SDLK_F2)) list_do(a, LIST_RENAME);
    else if (!a->classic && k == SDLK_DELETE) list_do(a, LIST_DELETE);
    if (a->list_at != was) a->list_say[0] = 0;
}

static void list_type(App *a, const char *t)
{
    if (a->list_ask != ASK_NAME || a->list_fresh) return;
    for (; *t; t++) {
        size_t n = strlen(a->list_name);
        if (*t < ' ' || *t > '~' || (*t == ' ' && !n) || n + 1 >= sizeof a->list_name) continue;
        a->list_name[n] = *t;
        a->list_name[n + 1] = 0;
        if (hud_text_width(&a->hud, a->list_name) > (a->classic ? NAME_ROOM : 200)) a->list_name[n] = 0;
    }
}

static void draw_list_classic(App *a)
{
    static const uint32_t title[] = { 0, 0x52, 0x51, 0x50, 0x98 };
    int x, y, k = menu_spot(a, LIST_W, LIST_H, &x, &y);
    Screen *s = plate(a, LIST_W, LIST_H);
    char *t = text_load(&a->game.text, title[a->list_open]);
    frame_draw(s, &a->game, 0, 0, LIST_W / 8, LIST_H / 8, 7);
    middle(a, s, 10, t ? t : "", TINT_NONE);
    free(t);
    if (a->list_top > 0) draw_image(s, &a->game, ART_ARROWS, 1, 260, 9);
    if (a->list_top + list_rows(a) < a->list_count) draw_image(s, &a->game, ART_ARROWS, 5, 278, 9);
    for (int i = 0; i < list_rows(a) && a->list_top + i < a->list_count; i++) {
        const Save *o = &a->save[a->list_top + i];
        int row = 26 + 12 * i;
        char name[SAVE_NAME + 4];
        draw_image(s, &a->game, ART_DISKS, o->kind == SAVE_NEW ? 5 : 4, 16, row);
        snprintf(name, sizeof name, "%s", save_label(o));
        while (name[0] && hud_text_width(&a->hud, name) > 196) name[strlen(name) - 1] = 0;
        hud_text_tint(&a->hud, s, 34, row + 3, name, TINT_NONE);
        if (a->list_top + i == a->list_at) frame_outline(s, 32, row, 200, 13, OUTLINE_BLUE);
    }
    plate_show(a, x, y, k);
    if (a->list_ask != ASK_NAME) return;
    s = plate(a, NAME_W, NAME_H);
    frame_draw(s, &a->game, 0, 0, NAME_W / 8, NAME_H / 8, 7);
    t = text_load(&a->game.text, 0x53);
    middle(a, s, 10, t ? t : "", TINT_NONE);
    free(t);
    hud_text_tint(&a->hud, s, 12, 26, a->list_name, TINT_NONE);
    if (a->list_blink < 0.5) for (int r = 25; r < 35; r++) s->px[r * s->w + 13 + hud_text_width(&a->hud, a->list_name)] = OUTLINE_BLUE;
    plate_show(a, x + (LIST_W - NAME_W) / 2 * k, y + (LIST_H - NAME_H) / 2 * k, k);
}

/* ---- Modern's painted frame, which the menu and the saves are in ---- */

/* story/frame.bmp and saves.bmp beside the program. Without them the original's frame is drawn. */
static int frames_ready(App *a)
{
    static const char *const name[2] = { "frame", "saves" };
    for (int i = 0; i < 2 && !a->frames_tried; i++) {
        char path[1100], *base = SDL_GetBasePath();
        snprintf(path, sizeof path, "%sstory/%s.bmp", base ? base : "", name[i]);
        SDL_free(base);
        SDL_Surface *in = SDL_LoadBMP(path);
        if (in) a->framed[i] = SDL_CreateTextureFromSurface(a->ren, in);
        if (a->framed[i]) SDL_SetTextureScaleMode(a->framed[i], SDL_ScaleModeLinear);
        SDL_FreeSurface(in);
    }
    a->frames_tried = 1;
    return !a->classic && a->framed[0] && a->framed[1];
}

/* A painted frame of w x h (at most 320 x 200) from the large one: its glass, and its edges from the corners inward. */
static void painted_frame(App *a, SDL_Rect to, int w, int h)
{
    enum { E = 8 };
    int W, H, l = w / 2, t = h / 2, r = w - l, b = h - t;
    SDL_QueryTexture(a->framed[0], NULL, NULL, &W, &H);
    const float k = (float)to.w / w, z = W / 320.0f;
    const struct { int x, y, w, h, u, v; } part[] = {
        { E, E, w - 2 * E, h - 2 * E, 60, 40 }, { 0, 0, l, E, 0, 0 }, { l, 0, r, E, 320 - r, 0 }, { 0, h - E, l, E, 0, 200 - E }, { l, h - E, r, E, 320 - r, 200 - E },
        { 0, 0, E, t, 0, 0 }, { 0, t, E, b, 0, 200 - b }, { w - E, 0, E, t, 320 - E, 0 }, { w - E, t, E, b, 320 - E, 200 - b } };
    for (size_t i = 0; i < sizeof part / sizeof *part; i++)
        SDL_RenderCopyF(a->ren, a->framed[0], &(SDL_Rect){ (int)(part[i].u * z), (int)(part[i].v * z), (int)(part[i].w * z), (int)(part[i].h * z) },
                        &(SDL_FRect){ to.x + part[i].x * k, to.y + part[i].y * k, part[i].w * k, part[i].h * k });
}

/* An empty plate for sharp things over a painted picture. */
static Screen *bare_plate(App *a, int w, int h)
{
    Screen *s = plate(a, w, h);
    memset(s->px, CLEAR, (size_t)w * h);
    a->fines = 0;
    return s;
}

static void look_middle(App *a, int x, int y, const char *t, int tint) { look_words(a, x - look_wide(NULL, t) / 2, y, t, tint, 0); }

static void draw_list(App *a)
{
    static const char *const title[] = { "", "Where do you want to save this game?", "Choose save game to restore:" };
    if (a->classic) { draw_list_classic(a); return; }
    const Save *o = &a->save[a->list_at];
    SDL_Rect to = create_spot(a);
    int painted_one = frames_ready(a), rows = list_rows(a), face = o->kind == SAVE_NEW ? hero_portrait(&a->world) : o->info.face;
    char t[120];
    Screen *s = bare_plate(a, TALL_W, SHEET_H);
    if (painted_one) SDL_RenderCopy(a->ren, a->framed[1], NULL, &to);
    else {
        SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
        SDL_RenderFillRect(a->ren, &to);
        frame_draw(s, &a->game, 0, 0, 40, 25, 61);
        frame_draw(s, &a->game, 12, 12, 8, 8, 7);
    }
    if (face >= 0 && !look_face(a, face, 20, 20)) frame_picture(s, &a->game, a->game.art_portrait + face, 20, 20);
    /* whose save it is */
    SaveInfo me = o->info;
    if (o->kind == SAVE_NEW) {
        snprintf(me.hero, sizeof me.hero, "%s", a->world.story.name);
        me.level = a->world.no;
        me.played = a->world.played;
    }
    int y = 84, minutes = (int)(me.played / 60);
    if (me.hero[0]) {
        snprintf(t, sizeof t, "%s", me.hero);
        while (t[0] && look_wide(NULL, t) > 72) t[strlen(t) - 1] = 0;
        look_middle(a, 47, y, t, TINT_NONE);
        y += 12;
    }
    snprintf(t, sizeof t, "Level %d", me.level);
    look_middle(a, 47, y, t, TINT_GREY);
    snprintf(t, sizeof t, "Played %d:%02d", minutes / 60, minutes % 60);
    look_middle(a, 47, y + 11, t, TINT_GREY);
    if (me.when) {
        time_t when = (time_t)me.when;
        struct tm *tm = localtime(&when);
        if (tm && strftime(t, sizeof t, "%d %b %Y", tm)) look_middle(a, 47, y + 26, t[0] == '0' ? t + 1 : t, TINT_GREY);
        if (tm && strftime(t, sizeof t, "%H:%M", tm)) look_middle(a, 47, y + 37, t, TINT_GREY);
    } else if (o->kind == SAVE_OLD) {
        look_middle(a, 47, y + 26, "From the", TINT_GREY);
        look_middle(a, 47, y + 37, "original", TINT_GREY);
    }
    look_words(a, 92, 13, a->list_ask == ASK_NAME ? "Enter a name for this save game:" : title[a->list_open == LIST_SAVE ? 1 : 2], TINT_NONE, 0);
    for (int i = 0; i < rows && a->list_top + i < a->list_count; i++) {
        const Save *e = &a->save[a->list_top + i];
        int row = 27 + 12 * i, here = a->list_top + i == a->list_at, room = 208;
        if (here) look_outline(a, 88, row, 216, 13);
        if (here && a->list_ask == ASK_NAME) {
            if (!a->list_name[0] && a->list_naming) snprintf(t, sizeof t, "%s", save_label(e));
            else if (!a->list_name[0]) list_own_name(a, t, sizeof t);
            else snprintf(t, sizeof t, "%s", a->list_name);
            look_words(a, 92, row + 3, t, a->list_name[0] ? TINT_NONE : TINT_GREY, 0);
            continue;
        }
        if (e->kind != SAVE_NEW) {
            snprintf(t, sizeof t, "%s%sevel %d", e->info.hero, e->info.hero[0] ? ", l" : "L", e->info.level);
            look_words(a, 300, row + 3, t, TINT_GREY, 1);
            room -= look_wide(NULL, t) + 8;
        }
        snprintf(t, sizeof t, "%s", save_label(e));
        while (t[0] && look_wide(NULL, t) > room) t[strlen(t) - 1] = 0;
        look_words(a, 92, row + 3, t, e->kind == SAVE_AUTO || e->kind == SAVE_QUICK || e->kind == SAVE_OLD ? TINT_GREY : TINT_NONE, 0);
    }
    if (a->list_ask == ASK_REPLACE) look_middle(a, 160, 165, "Replace this save with the game as it is now?", TINT_RED);
    else if (a->list_ask == ASK_DELETE) look_middle(a, 160, 165, "Delete this save?", TINT_RED);
    else if (a->list_say[0]) look_middle(a, 160, 165, a->list_say, a->list_ask ? TINT_RED : TINT_GREY);
    int over = button_hit(a);
    for (int i = 0; i < BUTTONS; i++) {
        const char *n = button_name(a, i);
        if (!n) continue;
        look_middle(a, 48 + 74 * i, 181, n, TINT_NONE);
        if (i == over) look_outline(a, 12 + 74 * i, 179, 72, 13);
    }
    if (!painted_one) tall_show(a, s, a->game.palette);
    fine_over(a, to);
    float k = to.w / (float)TALL_W;
    if (a->list_ask == ASK_NAME && a->list_blink < 0.5) {
        SDL_SetRenderDrawColor(a->ren, 70, 110, 255, 255);
        SDL_RenderFillRectF(a->ren, &(SDL_FRect){ to.x + (93 + look_wide(NULL, a->list_name)) * k, to.y + (29 + 12 * (a->list_at - a->list_top)) * k, k, 9 * k });
    }
    if (a->list_count > rows) { /* how far down the list */
        SDL_SetRenderDrawColor(a->ren, 96, 120, 48, 255);
        SDL_RenderFillRectF(a->ren, &(SDL_FRect){ to.x + 306 * k, to.y + (27 + 132.0f * a->list_top / a->list_count) * k, 2 * k, 132.0f * rows / a->list_count * k });
    }
}

/* The old game stays as it is until the new hero is ready. */
static void look_ready(App *a);

static void create_start(App *a)
{
    if (create_open(&a->create, &a->game, &a->hud, a->classic, (uint32_t)time(NULL) ^ SDL_GetTicks())) { a->quit = 1; return; }
    if (!a->classic) look_ready(a);
    a->creating = 1;
    a->path_len = 0;
    a->fire = a->throwing = 0;
}

static void menu_do(App *a, int i)
{
    switch (i) {
    case M_RESUME: a->menu_open = 0; break;
    case M_SAVE: list_show(a, LIST_SAVE); break;
    case M_LOAD: list_show(a, LIST_LOAD); break;
    case M_DELETE: list_show(a, LIST_DELETE); break;
    case M_RENAME: list_show(a, LIST_RENAME); break;
    case M_DISK: case M_GAME: a->disks = i == M_DISK; break;
    case M_MODE: set_classic(a, !a->classic); break;
    case M_FULL: set_full(a); break;
    case M_NEW:
        if (a->classic && !a->asking) { a->asking = 1; break; }
        a->asking = a->menu_open = 0;
        create_start(a);
        break;
    case M_QUIT: a->quit = 1; break;
    }
}

static void draw_menu(App *a)
{
    int x, y, cols, rows;
    if (a->asking) { /* The original's red bar, on the panel's top lines */
        int z = panel_at(a, &x, &y);
        Screen *b = plate(a, PANEL_W, 12);
        for (int i = 0; i < 12 * PANEL_W; i++) if (i % PANEL_W < 312) b->px[i] = (uint8_t)(0x3C - i / PANEL_W);
        large(a, b, 0, "Start a new game (Y/N) ?");
        plate_show(a, x, y, z);
        return;
    }
    menu_size(a, &cols, &rows);
    int k = menu_spot(a, cols * 8, rows * 8, &x, &y);
    if (frames_ready(a)) {
        SDL_Rect to = { x, y, cols * 8 * k, rows * 8 * k };
        bare_plate(a, cols * 8, rows * 8);
        painted_frame(a, to, cols * 8, rows * 8);
        look_middle(a, cols * 4, 13, "Resummoning", TINT_GREY);
        for (int i = 0; i < M_COUNT; i++) {
            SDL_Rect q = menu_line(a, i);
            char name[60];
            menu_name(a, i, name, sizeof name);
            look_middle(a, cols * 4, q.y + 3, name, TINT_NONE);
            if (i == a->menu_at) look_outline(a, q.x, q.y, q.w, q.h);
        }
        fine_over(a, to);
        return;
    }
    Screen *s = plate(a, cols * 8, rows * 8);
    frame_draw(s, &a->game, 0, 0, cols, rows, 61);
    if (a->classic) {
        SDL_Rect at[M_ALL];
        frame_picture(s, &a->game, a->game.art_portrait + 52, 13, 11); /* the original's computer */
        menu_text(a, s, at);
    } else {
        large(a, s, 10, "Resummoning");
        for (int i = 0; i < M_COUNT; i++) {
            SDL_Rect q = menu_line(a, i);
            char name[60];
            menu_name(a, i, name, sizeof name);
            middle(a, s, q.y + 3, name, TINT_NONE);
            if (i == a->menu_at) frame_outline(s, q.x, q.y, q.w, q.h, OUTLINE_BLUE);
        }
    }
    plate_show(a, x, y, k);
}

/* ---- Labels over the dungeon ---- */

static void use_name(App *a, int kind, int r, int c, char *out, size_t n)
{
    static const char *const word[] = { "", "Speak", "Climb", "Pull lever", "Keyhole", "Go through", "", "Push", "Set the seals" };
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
    use_name(a, kind, r, c, name, sizeof name);
    snprintf(s, sizeof s, key ? "%s (E)" : "%s", name);
    SDL_FRect q = use_box(a, kind, r, c);
    tag_at(a, half_zoom(a), (int)(q.x + q.w / 2), (int)(q.y - 4 * a->ui.scale), 1, (const char *const[]){ s }, bright, TINT_NONE);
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
    char part[WRAP_LINES][WRAP_LEN];
    const char *line[WRAP_LINES];
    int rw, rh, px, py, k = menu_spot(a, 1, 1, &px, &py), width = 280; /* as large as the menus */
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    panel_at(a, &px, &py);
    if (width > rw / k - 12) width = rw / k - 12;
    if (py < rh / 3 || a->map_open) py = rh;
    int n = wrap(a, s, width, part);
    for (int i = 0; i < n; i++) line[i] = part[i];
    tag_at(a, k, rw / 2, py - 5 * k, n, line, 0, TINT_NONE);
}

/* CODE.2 1f74:7ed7: the original's parchment. 320 x 400, so its pixels are twice as wide as they are tall. */
static void draw_map(App *a)
{
    const Level *lv = lv_of(a);
    Game *g = &a->game;
    int rw, rh, pitch;
    void *px;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int k = rw / 320 < rh / 200 ? rw / 320 : rh / 200;
    if (k < 1) k = 1;
    Screen *s = plate(a, 320, 400);
    static const struct { int16_t art, x, y; } part[5] = { { 0x4D, 237, 226 }, { 0x4E, 11, 230 }, { 0x4F, 0, 16 }, { 0x50, 226, 20 }, { 0x51, 99, 296 } };
    for (int y = 0; y < 400; y++) draw_image(s, g, 0x4B, y / 2, 0, y);
    for (int i = 0; i < 5; i++) frame_picture(s, g, part[i].art, part[i].x, part[i].y);
    for (int r = 0; r < lv->h; r++)
        for (int c = 0; c < lv->w; c++) {
            if (!lv->known[r][c]) continue;
            int t = lv->tile[r][c], x = 163 + 2 * (c - r), y = 40 + 2 * (r + c), on = (lv->sq[r][c].flags & (SQ_LINK | SQ_ACTIVE)) == (SQ_LINK | SQ_ACTIVE);
            if (t < 0x11 && on) draw_image(s, g, 0x4C, t == 1 ? 0x23 : 0x22, x, y);
            else if (t < 0x14) draw_image(s, g, 0x4C, t + 4, x, y);
            else if (t > 0x1E && t < 0x29 && (t != 0x24 || on)) draw_image(s, g, 0x4C, t - 7, x + 1, y + 1);
        }
    for (int i = 0; i < 4; i++) draw_image(s, g, 0x4C, i, 161 + 2 * (a->hero.col - a->hero.row), 2 * (a->hero.row + a->hero.col) + 36 + 4 * i);
    char *name = text_load(&g->text, 0x129 + (uint32_t)a->world.no);
    Image script;
    uint8_t wide[128];
    if (name && !font_load(&g->res, 0x44, &script, wide)) {
        int w = 0;
        for (char *t = name; *t; t++) w += wide[*t & 127];
        int x = (320 - w) / 2;
        for (char *t = name; *t; x += wide[*t++ & 127])
            for (int r = 0; r < script.h; r++)
                for (int c = 0; c < script.w; c++) {
                    int v = script.pixels[((*t & 127) * script.h + r) * script.w + c];
                    if (v != script.transparent && x + c >= 0 && x + c < 320) s->px[(18 + r) * 320 + x + c] = (uint8_t)v;
                }
        image_free(&script);
    }
    free(name);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
    SDL_RenderClear(a->ren);
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 320, 200 * k);
    if (!t) return;
    if (SDL_LockTexture(t, NULL, &px, &pitch) == 0) {
        for (int y = 0; y < 200 * k; y++) /* each line of the window covers 2/k lines of the map */
            for (int x = 0; x < 320; x++) {
                int sum[3] = { 0, 0, 0 };
                for (int i = 0; i < 2; i++) {
                    const uint8_t *p = g->map_palette + s->px[(y * 2 + i) / k * 320 + x] * 3;
                    for (int j = 0; j < 3; j++) sum[j] += p[j];
                }
                ((uint32_t *)((char *)px + y * pitch))[x] = 0xFF000000u | (uint32_t)(sum[0] / 2) << 16 | (uint32_t)(sum[1] / 2) << 8 | (uint32_t)(sum[2] / 2);
            }
        SDL_UnlockTexture(t);
    }
    SDL_RenderCopy(a->ren, t, NULL, &(SDL_Rect){ (rw - 320 * k) / 2, (rh - 200 * k) / 2, 320 * k, 200 * k });
    SDL_DestroyTexture(t);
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
        int f = b->burst ? (b->burst < im->frames ? b->burst : im->frames - 1) : im->frames == 8 ? b->frame & 7 : 0; /* a burst is pictures 1-4; 0 is the bolt in flight, or blank */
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
    const Story *s = &w->story;
    a->hero.body = look(w, SLOT_BODY, s->made && !s->woman ? BARE_MAN : BARE_BODY);
    a->hero.helm = look(w, SLOT_HEAD, BARE_HEAD) + s->woman; /* each has one with a woman's hair after it */
    a->hero.hair = s->made ? s->hair : NULL;
    a->hero.held[0] = look(w, SLOT_RIGHT, 0);
    a->hero.held[1] = look(w, SLOT_LEFT, 0);
    a->hero.lift = s->aloft ? 4 : 0;
    a->hero.wade = world_wade(&a->world);
    a->hero.unseen = hero_unseen(w);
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
    for (int i = 0; i < w->rock_count && n < max; i++) {
        int r, k;
        if (!w->rock[i].live || w->rock[i].level != w->no) continue;
        const Rock at = drawn_rock(a, i);
        rock_square(&at, &r, &k);
        if (r < 0 || k < 0 || r >= lv->h || k >= lv->w || !lv->seen[r][k]) continue;
        to[n++] = (Actor){ at.y - at.x + 16, (at.x + at.y) / 2, rock_art(w, &at), at.frame, r, k };
    }
    const uint8_t *gate = w->story.gate;
    if (gate[1] && gate[0] == w->no && lv->seen[gate[1]][gate[2]] && n < max) { /* CODE.2 0048:c7c1: a step every 9 clock ticks */
        static const uint8_t step[4] = { 0, 1, 2, 1 };
        to[n++] = (Actor){ (gate[2] - gate[1]) * 32, (gate[1] + gate[2]) * 16 - 16, 60, step[(int)fmod(w->played * CLOCK_RATE / 90, 4)], gate[1], gate[2] };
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
        int half = half_zoom(a);
        SDL_Rect t = tag_at(a, half, (int)x, (int)(y - 6 * k), 1, (const char *const[]){ name }, i == a->target, TINT_NONE);
        int who, state = i == over ? aim_state(a, &who) : 0;
        if (state < 2) continue;
        const char *why = state == 2 ? "not in line" : "too far";
        tag_at(a, half, t.x + t.w + (hud_text_width(&a->hud, why) + 13) * half / 2, t.y + t.h, 1, &why, 0, TINT_RED);
    }
    if (a->throwing && a->throw_dir < 0 && a->world.pack[throw_slot(a)] >= 0) {
        char name[80], s[160];
        item_name(&a->world, a->world.pack[throw_slot(a)], name, sizeof name);
        snprintf(s, sizeof s, "%s: let go of Q to throw", name);
        int half = half_zoom(a);
        tag_at(a, half, (int)((square_x(a->hero.row, a->hero.col) + a->hero.dx + 16 - cx) * z + a->view_x),
            (int)((square_y(a->hero.row, a->hero.col) + a->hero.dy + 38 - cy) * z + a->view_y) + 15 * half, 1, (const char *const[]){ s }, 0, TINT_NONE);
    }
}

/* ---- Keys on the gems, and the quick slots (Modern) ---- */

/* A key's name in the game's lettering, or a mouse with a button lit ("<" left, "|" middle, ">" right), or Shift ("^").
 * x and y are panel pixels. Returns the width. */
static int key_mark(App *a, int x, int y, const char *t)
{
    static const char *const mouse[8] = { " ##### ", "#aabcc#", "#aabcc#", "#aabcc#", "#######", "#.....#", "#.....#", " ##### " };
    static const char *const shift[8] = { "   #   ", "  ###  ", " ##### ", "#######", "  ###  ", "  ###  ", "  ###  ", "       " };
    int x0, y0, k = panel_at(a, &x0, &y0), art = *t == '^' || strchr("<|>", *t) != NULL, w = art ? 7 : hud_text_width(&a->hud, t);
    if (panel_painted(a)) {
        if (!art) { for (int i = 0; i < 3; i++) look_words(a, x, y, t, TINT_NONE, 0); return look_wide(NULL, t) + 1; } /* their dark edges add up */
        fine_add(a, (Fine){ .what = *t == '^' ? FINE_SHIFT : FINE_MOUSE, .x = x, .y = y, .tint = *t == '<' ? 0 : *t == '|' ? 1 : 2 });
        return w + 1;
    }
    Screen *s = plate(a, w + 2, 11);
    if (!art) hud_text_tint(&a->hud, s, 1, 1, t, TINT_NONE);
    else for (int r = 0; r < 8; r++)
        for (int c = 0; c < 7; c++) {
            char p = (*t == '^' ? shift : mouse)[r][c];
            int lit = p == (*t == '<' ? 'a' : *t == '|' ? 'b' : 'c');
            if (p != ' ') s->px[(r + 1) * s->w + c + 1] = p == '#' ? 0x5D : lit ? 0x3B : 0x07;
        }
    for (int y1 = 0; y1 < s->h; y1++) /* a dark edge */
        for (int x1 = 0; x1 < s->w; x1++)
            for (int d = 0; d < 9 && s->px[y1 * s->w + x1] == CLEAR; d++) {
                int u = x1 + d % 3 - 1, v = y1 + d / 3 - 1;
                if (u >= 0 && v >= 0 && u < s->w && v < s->h && s->px[v * s->w + u] != CLEAR && s->px[v * s->w + u] != 0) s->px[y1 * s->w + x1] = 0;
            }
    plate_show(a, x0 + (x - 1) * k, y0 + (y - 1) * k, k);
    return w + 1;
}

static void draw_keys(App *a)
{
    const World *w = &a->world;
    int x0, y0, s = panel_at(a, &x0, &y0);
    int hand[2] = { best_hand(w, 0), best_hand(w, 1) }, magic = hand[1] < 0 ? magic_hand(w) : -1;
    for (int h = 0; h < 2; h++) {
        int y = 18 + 26 * h + 15, x = 188, it = w->pack[h ? SLOT_LEFT : SLOT_RIGHT];
        for (int b = 0; b < 2; b++) {
            int act = attack_action(w, h, b), other = attack_action(w, !h, b);
            /* two weapons take turns, so both show the button; a fist or a shield only when it is what will be used */
            int shown = hand[b] == h || (it >= 0 && act >= 110 && act != 255 && hand[b] >= 0 && other >= 110 && other != 255) || (b && magic == h);
            if (shown) key_mark(a, x + 25 * b, y, b ? ">" : "<");
        }
        if (it >= 0) { int q = x + 50; if (h) q += key_mark(a, q, y, "^"); key_mark(a, q, y, "Q"); }
    }
    for (int i = 0; i < CLASSES && !w->magic.casting; i++) {
        char f[4] = { 'F', (char)('1' + i), 0, 0 };
        int x = 263 + 25 * (i % 2), y = 18 + 26 * (i / 2) + 15, q = key_mark(a, x, y, f);
        if (i == a->last_spell && magic_held(w, i)) key_mark(a, x + q, y, "|");
    }
    int sharp = panel_painted(a);
    if (sharp) panel_words(a);
    for (int i = 0; i < QUICK; i++) {
        SDL_FRect q = quick_rect(a, i);
        int n, slot = quick_find(w, a->quick[i], &n), held = slot >= SLOT_HEAD && slot < SLOT_MORE;
        char t[16] = { (char)(i == 3 ? '0' : '7' + i), 0 };
        Screen *p = plate(a, 24, 24);
        frame_tag(p, &a->game, 0, 0, 24, 24, held || inside(a, q));
        if (sharp) {
            plate_show(a, (int)q.x, (int)q.y, s);
            if (a->quick[i]) paint_put(a, a->game.art_icon + object_info(&a->game, a->quick[i])[OB_ICON], 0, q.x + 4 * s, q.y + 4 * s, (float)s, 0, PANEL_H, 0, n ? 255 : 90, 0);
            plate(a, 24, 24);
            a->fines = 0;
            look_words(a, 3, 1, t, TINT_NONE, 0);
            if (n > 1) { snprintf(t, sizeof t, "%d", n); look_words(a, 22, 14, t, TINT_NONE, 1); }
            fine_show(a, (int)q.x, (int)q.y, s);
            continue;
        }
        if (a->quick[i]) draw_image(p, &a->game, a->game.art_icon + object_info(&a->game, a->quick[i])[OB_ICON], 0, 5, 5);
        if (a->quick[i] && !n) for (int c = 0; c < 20 * 20; c++) if ((c / 20 + c) & 1) p->px[(2 + c / 20) * 24 + 2 + c % 20] = 0;
        hud_text_tint(&a->hud, p, 3, 3, t, TINT_NONE);
        if (n > 1) { snprintf(t, sizeof t, "%d", n); hud_text_tint(&a->hud, p, 22 - hud_text_width(&a->hud, t), 14, t, TINT_NONE); }
        plate_show(a, (int)q.x, (int)q.y, s);
    }
}

/* part 0: the box, 1: its button */
static SDL_FRect death_box(App *a, int part)
{
    int x, y, k = menu_spot(a, 26 * 8, 9 * 8, &x, &y);
    return on_window(x, y, k, part ? (SDL_Rect){ 44, 45, 120, 14 } : (SDL_Rect){ 0, 0, 26 * 8, 9 * 8 });
}

static SDL_Rect create_spot(const App *a)
{
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int w = rw * PANEL_H < rh * PANEL_W ? rw : rh * PANEL_W / PANEL_H, h = w * PANEL_H / PANEL_W;
    return (SDL_Rect){ (rw - w) / 2, (rh - h) / 2, w, h };
}

/* Draws a large screen of the original's. Where it is CLEAR, what is there already stays. */
static void tall_show(App *a, const Screen *s, const uint8_t palette[768])
{
    enum { SHARP = 4 }; /* drawn larger first, so that uneven sizes only soften the edges */
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s->w * SHARP, s->h * SHARP);
    void *px;
    int pitch;
    if (!t) return;
    if (SDL_LockTexture(t, NULL, &px, &pitch) == 0) {
        for (int y = 0; y < s->h * SHARP; y++)
            for (int x = 0; x < s->w * SHARP; x++) {
                int v = s->px[y / SHARP * s->w + x / SHARP];
                const uint8_t *p = palette + v * 3;
                ((uint32_t *)((char *)px + y * pitch))[x] = v == CLEAR ? 0 : 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
            }
        SDL_UnlockTexture(t);
    }
    SDL_Rect to = create_spot(a);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    SDL_RenderCopy(a->ren, t, NULL, &to);
    SDL_DestroyTexture(t);
}

/* ---- Modern's council story with painted pictures ---- */

/* story/NAME.bmp beside the program. All of them, or the original's pictures are shown. */
static int story_ready(App *a)
{
    static const char *const name[STORIES] = { "council", "hall", "arrive", "offer", "oath", "khail", "jairus" }; /* as SHOW_ */
    int all = 1;
    for (int i = 0; i < STORIES; i++) {
        if (!a->story_tried) {
            char path[1100], *base = SDL_GetBasePath();
            snprintf(path, sizeof path, "%sstory/%s.bmp", base ? base : "", name[i]);
            SDL_free(base);
            SDL_Surface *in = SDL_LoadBMP(path);
            if (in) a->story[i] = SDL_CreateTextureFromSurface(a->ren, in);
            if (a->story[i]) SDL_SetTextureScaleMode(a->story[i], SDL_ScaleModeLinear);
            SDL_FreeSurface(in);
        }
        all &= a->story[i] != NULL;
    }
    a->story_tried = 1;
    return all;
}

/* Places below are in 320ths of the original's screen, which is at `to` on the window. */
static void story_picture(App *a, SDL_Rect to, int i, float x, float y, float w, float h)
{
    float k = to.w / 320.0f;
    SDL_RenderCopyF(a->ren, a->story[i], NULL, &(SDL_FRect){ to.x + x * k, to.y + y * k, w * k, h * k });
}

/* The painted portrait in the orb: it fades out toward the glass. */
static void story_face(App *a, SDL_Rect to, int face)
{
    enum { N = 384 };
    const float side = 60, mid_x = 159.3f, mid_y = 46, low = 2.5f, k = to.w / 320.0f, glass = 31.5f / side * N;
    const SDL_Surface *im = painted(a, face);
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, N, N);
    void *px;
    int pitch;
    if (t && im && SDL_LockTexture(t, NULL, &px, &pitch) == 0) {
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                uint32_t p = ((const uint32_t *)((const char *)im->pixels + y * im->h / N * im->pitch))[x * im->w / N];
                float d = (glass - hypotf(x - N / 2.0f, y - N / 2.0f + low / side * N)) / (glass * 0.22f), f = d < 0 ? 0 : d > 1 ? 1 : d * d * (3 - 2 * d);
                ((uint32_t *)((char *)px + y * pitch))[x] = (p & 0xFFFFFF) | (uint32_t)((p >> 24) * f) << 24;
            }
        SDL_UnlockTexture(t);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        SDL_RenderCopyF(a->ren, t, NULL, &(SDL_FRect){ to.x + (mid_x - side / 2) * k, to.y + (mid_y + low - side / 2) * k, side * k, side * k });
    }
    if (t) SDL_DestroyTexture(t);
}

/* The same lettering as in conversations. */
static void story_words(App *a, SDL_Rect to, const char *t, int middle, int grey, float x, float y, float w)
{
    enum { MOST_LINES = 8, PITCH = 10 };
    const float k = to.w / 320.0f, unit = 0.77f * k;
    char line[MOST_LINES][128];
    float wide[MOST_LINES];
    int n = 0, pitch;
    void *px;
    while (*t && n < MOST_LINES) {
        int fit = 0;
        float long_ = 0;
        for (int i = 0; i < (int)sizeof line[0] - 1; i++) {
            if (!t[i] || t[i] == ' ') {
                if (fit && long_ > w * k) break;
                fit = i;
                wide[n] = long_;
                if (!t[i]) break;
            }
            long_ += letter_wide((unsigned char)t[i]) * unit;
        }
        if (!fit) break;
        snprintf(line[n++], sizeof line[0], "%.*s", fit, t);
        for (t += fit; *t == ' '; t++) ;
    }
    Canvas c = { NULL, to.w, (int)((n * PITCH + 6) * k) };
    c.px = malloc(sizeof *c.px * c.w * c.h);
    for (int i = 0; c.px && i < c.w * c.h; i++) c.px[i] = 0xFF000000u;
    SDL_Texture *s = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, c.w, c.h);
    if (c.px && s) {
        for (int i = 0; i < n; i++) fine_line(a, &c, line[i], unit, x * k + (middle ? (w * k - wide[i]) / 2 : 0), (i * PITCH + 2) * k, grey, 0);
        if (SDL_LockTexture(s, NULL, &px, &pitch) == 0) {
            for (int r = 0; r < c.h; r++) memcpy((char *)px + r * pitch, c.px + (size_t)r * c.w, sizeof *c.px * c.w);
            SDL_UnlockTexture(s);
        }
        SDL_SetTextureBlendMode(s, SDL_BLENDMODE_ADD); /* there is only black behind it */
        SDL_RenderCopy(a->ren, s, NULL, &(SDL_Rect){ to.x, to.y + (int)((y - 2) * k), c.w, c.h });
    }
    free(c.px);
    if (s) SDL_DestroyTexture(s);
}

/* Which keys do what, or NULL. */
static const char *const *create_keys(const Create *c)
{
    static const char *const keys[3][2] = { { "Space: go on", "Esc: skip the story" }, { "Arrows: others", "Enter: this one" }, { "Enter: go on", "Esc: other faces" } };
    return create_telling(c) == 1 ? keys[0] : !c->modern ? NULL : c->step == STEP_FACE ? keys[1] : c->step == STEP_NAME ? keys[2] : NULL;
}

enum { ARROW_W = 18, ARROW_H = 18 };
/* The sheet's painted arrows, beside the orb. */
static void story_arrows(App *a, SDL_Rect to)
{
    const float k = to.w / 320.0f;
    for (int i = 0; i < 2; i++)
        SDL_RenderCopyF(a->ren, a->arrow[i], NULL, &(SDL_FRect){ to.x + (i ? FACE_MORE : FACE_LESS - 1) * k, to.y + FACE_ROW * k, ARROW_W * k, ARROW_H * k });
}

/* Cuts the arrows out of the sheet: they are silver, and what is round them is dark or coloured, but for bits of the vine above. */
static void arrows_ready(App *a, SDL_Surface *sheet)
{
    SDL_Surface *in = SDL_ConvertSurfaceFormat(sheet, SDL_PIXELFORMAT_ARGB8888, 0);
    int w = sheet->w * ARROW_W / 320, h = sheet->h * ARROW_H / 200;
    for (int i = 0; in && i < 2; i++) {
        SDL_Surface *out = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
        int left = (i ? 63 : 8) * in->w / 320, top = 74 * in->h / 200;
        if (!out) break;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint32_t p = ((uint32_t *)((char *)in->pixels + (top + y) * in->pitch))[left + x];
                int r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255, low = r < g ? r : g, high = r > g ? r : g, v;
                if (b < low) low = b;
                if (b > high) high = b;
                v = (low - 60) * 5;
                ((uint32_t *)((char *)out->pixels + y * out->pitch))[x] = (p & 0xFFFFFF) | (uint32_t)(v < 0 || (y < h / 8 && high - low > 24) ? 0 : v > 255 ? 255 : v) << 24;
            }
        a->arrow[i] = SDL_CreateTextureFromSurface(a->ren, out);
        if (a->arrow[i]) { SDL_SetTextureBlendMode(a->arrow[i], SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(a->arrow[i], SDL_ScaleModeLinear); }
        SDL_FreeSurface(out);
    }
    SDL_FreeSurface(in);
}

static int draw_story(App *a)
{
    Part p;
    SDL_Rect to = create_spot(a);
    if (!story_ready(a)) return 0;
    create_part(&a->create, &p);
    if (p.face >= 0 && !painted(a, p.face)) return 0;
    if (a->create.step == STEP_FACE && (!a->arrow[0] || !a->arrow[1])) return 0;
    const char *const *keys = create_keys(&a->create);
    switch (p.show) {
    case SHOW_COUNCIL:
        story_picture(a, to, SHOW_COUNCIL, 12, 0, 296, 166);
        if (p.face >= 0) story_face(a, to, p.face);
        for (int i = 0; keys && i < 2; i++) story_words(a, to, keys[i], 0, 1, 222, 5 + 10 * i, 98);
        if (a->create.step == STEP_FACE) story_arrows(a, to);
        story_words(a, to, p.text, 1, 0, 8, 168, 304);
        if (a->create.step == STEP_NAME) {
            const float k = to.w / 320.0f;
            float end = 80;
            for (const char *t = p.under; *t; t++) end += letter_wide((unsigned char)*t) * 0.77f;
            story_words(a, to, p.under, 0, 0, 80, 186, 230);
            SDL_SetRenderDrawColor(a->ren, 70, 110, 255, 255);
            if (a->create.blink < 0.5) SDL_RenderFillRectF(a->ren, &(SDL_FRect){ to.x + (end + 1) * k, to.y + 186 * k, k, 9 * k });
        }
        break;
    case SHOW_KHAIL:
        story_picture(a, to, SHOW_KHAIL, 24, 18, 100, 164);
        story_words(a, to, p.text, 0, 0, 146, 30, 160);
        break;
    case SHOW_JAIRUS:
        story_picture(a, to, SHOW_JAIRUS, 200, 18, 100, 164);
        story_words(a, to, p.text, 0, 0, 16, 30, 172);
        break;
    case SHOW_BOTH:
        story_picture(a, to, SHOW_KHAIL, 40, 29, 86, 141);
        story_picture(a, to, SHOW_JAIRUS, 194, 29, 86, 141);
        story_words(a, to, p.text, 1, 0, 12, 4, 296);
        story_words(a, to, p.under, 1, 0, 12, 173, 296);
        break;
    default:
        story_picture(a, to, p.show, 62, 8, 196, 128);
        story_words(a, to, p.text, 1, 0, 20, 145, 280);
    }
    return 1;
}

/* ---- Modern's sheet: the same lettering, and the painted portrait in a painted frame ---- */

static int look_wide(void *who, const char *t)
{
    float w = 0;
    (void)who;
    for (; *t; t++) w += letter_wide((unsigned char)*t);
    return (int)ceilf(w * LETTER_SIZE);
}

static void look_words(void *who, int x, int y, const char *t, int tint, int ends)
{
    Fine f = { .what = FINE_WORDS, .x = x, .y = y, .h = ends, .tint = tint };
    snprintf(f.words, sizeof f.words, "%s", t);
    fine_add(who, f);
}

static void look_outline(void *who, int x, int y, int w, int h) { fine_add(who, (Fine){ .what = FINE_BOX, .x = x, .y = y, .w = w, .h = h }); }

static int look_face(void *who, int face, int x, int y)
{
    if (!painted(who, face)) return 0;
    fine_add(who, (Fine){ .what = FINE_FACE, .x = x, .y = y, .w = face, .tint = 255 });
    return 1;
}

/* story/sheet.bmp beside the program, or the original's frame is shown. */
static void look_ready(App *a)
{
    char path[1100], *base = SDL_GetBasePath();
    snprintf(path, sizeof path, "%sstory/sheet.bmp", base ? base : "");
    SDL_free(base);
    SDL_Surface *in = a->sheet ? NULL : SDL_LoadBMP(path);
    if (in) { a->sheet = SDL_CreateTextureFromSurface(a->ren, in); arrows_ready(a, in); }
    if (a->sheet) SDL_SetTextureScaleMode(a->sheet, SDL_ScaleModeLinear);
    SDL_FreeSurface(in);
    a->look = (Look){ .who = a, .bare = a->sheet != NULL, .wide = look_wide, .words = look_words, .outline = look_outline, .face = look_face };
    a->create.look = &a->look;
}

static void draw_create(App *a)
{
    uint8_t palette[768];
    Screen *s = plate(a, TALL_W, create_height(&a->create));
    if (a->quit) return;
    a->fines = 0;
    create_draw(&a->create, s, palette);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
    SDL_RenderClear(a->ren);
    if (a->create.modern && draw_story(a)) return;
    if (a->fines && a->sheet) { SDL_Rect to = create_spot(a); SDL_RenderCopy(a->ren, a->sheet, NULL, &to); }
    tall_show(a, s, palette);
    if (a->fines) fine_over(a, create_spot(a));
    const char *const *keys = create_keys(&a->create);
    if (keys) {
        SDL_Rect r = create_spot(a);
        int rw, k = r.w / TALL_W > 1 ? r.w / TALL_W : 1;
        SDL_GetRendererOutputSize(a->ren, &rw, NULL);
        tag_at(a, k, rw - 44 * k, 28 * k, 2, keys, 0, TINT_GREY); /* the corner, where no picture reaches */
    }
}

/* ---- The endings ---- */

static void film_start(App *a)
{
    World *w = &a->world;
    int which = w->ending;
    w->ending = ENDING_NONE;
    if (which == ENDING_MAGIC || which == ENDING_WITCH) w->story.var[STAFF_STORY] = 2; /* the save from just before it can try another way */
    save_game(a, "auto.sav");
    if (ending_open(&a->film, &a->game, which, a->classic)) a->film.which = which; /* no memory for it: go straight on */
    a->film.over = !a->film.frames;
    a->filming = 1;
    a->film_painted = 0;
    a->path_len = 0;
    a->fire = a->throwing = 0;
    a->target = a->drag = -1;
    a->map_open = a->memo_open = a->menu_open = a->list_open = a->page[0] = 0;
    a->toast_left = 0;
    SDL_ShowCursor(0);
}

/* Goes on once it is over. */
static void film_end(App *a)
{
    int which = a->film.which;
    if (!a->film.over) return;
    if (a->film.frames) ending_close(&a->film);
    a->filming = 0;
    a->hold = 1e9;
    SDL_ShowCursor(1);
    if (which == ENDING_BOREL) {
        magic_after_borel(&a->world);
        settle(a);
    } else { /* back to the title, as the original does */
        a->no_game = 1;
        create_start(a);
        if (!a->classic && which != ENDING_LAST) create_title(&a->create);
    }
}

/* Any key goes on, as in the original. In Modern Escape leaves. */
static void film_key(App *a, SDL_Keysym k)
{
    if (k.sym == SDLK_F11 || (k.sym == SDLK_RETURN && (k.mod & KMOD_ALT))) set_full(a);
    else if (!a->classic && k.sym == SDLK_ESCAPE) a->film.over = 1;
    else ending_skip(&a->film);
}

static const Paint *film_paint(App *a, const EndShow *p, float k, float high)
{
    const Paint *q = paint_find(a, p->id == ENDING_FRAME ? VINES : p->id, p->frame, k, p->full_w, p->full_h, high);
    return q && q->painted ? q : NULL;
}

/* Modern's endings are painted when every picture in them is. */
static void film_look(App *a, float k, float high)
{
    Ending *e = &a->film;
    int was = e->at;
    EndShow p[ENDING_SHOWS];
    EndLight light;
    a->film_painted = 1;
    for (e->at = 0; e->at < e->frames && a->film_painted; e->at++) {
        int n = ending_list(e, p, &light);
        free(light.credit);
        for (int i = 0; i < n && a->film_painted; i++) a->film_painted = film_paint(a, &p[i], k, high) != NULL;
    }
    e->at = was;
}

static int draw_film_painted(App *a, SDL_Rect to)
{
    const float k = to.w / (float)TALL_W, high = to.h / (float)ending_height(&a->film) / k;
    EndShow p[ENDING_SHOWS];
    EndLight light;
    if (a->classic || !a->film.frames) return 0;
    if (!a->film_painted) film_look(a, k, high);
    if (a->film_painted == 1) a->film_painted = 2; /* seen to be so */
    if (a->film_painted != 2) { a->film_painted = -1; return 0; }
    int n = ending_list(&a->film, p, &light);
    SDL_RenderSetClipRect(a->ren, &to);
    for (int i = 0; i < n; i++) {
        const Paint *q = film_paint(a, &p[i], k, high);
        Uint8 on = (Uint8)(p[i].share * 255 / 8);
        if (!q) continue;
        SDL_SetTextureAlphaMod(q->t, (Uint8)p[i].solid);
        SDL_SetTextureColorMod(q->t, p[i].green ? 0 : on, on, on);
        SDL_RenderCopyExF(a->ren, q->t, NULL, &(SDL_FRect){ to.x + p[i].x * k, to.y + p[i].y * k * high, p[i].w * k, p[i].h * k * high }, 0, NULL, p[i].mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }
    if (light.say) story_words(a, to, light.say, 1, 0, 8, 168, 304);
    if (light.credit) story_words(a, to, light.credit, 1, 0, 8, 181, 304);
    free(light.credit);
    if (light.part) {
        SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(a->ren, light.rgb[0], light.rgb[1], light.rgb[2], (Uint8)light.part);
        SDL_RenderFillRect(a->ren, &to);
        SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_NONE);
    }
    SDL_RenderSetClipRect(a->ren, NULL);
    return 1;
}

static void draw_film(App *a)
{
    uint8_t palette[768];
    int w, h;
    Screen *s = plate(a, TALL_W, ending_height(&a->film));
    if (a->quit) return;
    ending_draw(&a->film, s, palette);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
    if (a->film.which != ENDING_LAST) SDL_RenderClear(a->ren);
    SDL_Rect to = create_spot(a);
    SDL_GetRendererOutputSize(a->ren, &w, &h);
    const SDL_Rect round[4] = { { 0, 0, to.x, h }, { to.x + to.w, 0, w - to.x - to.w, h }, { 0, 0, w, to.y }, { 0, to.y + to.h, w, h - to.y - to.h } };
    for (int i = 0; i < 4; i++) if (round[i].w > 0 && round[i].h > 0) SDL_RenderFillRect(a->ren, &round[i]);
    if (draw_film_painted(a, to)) return;
    tall_show(a, s, palette);
}

static void create_point(App *a, int button)
{
    SDL_Rect r = create_spot(a);
    if (r.w < 1 || r.h < 1) return;
    create_mouse(&a->create, (a->mx - r.x) * TALL_W / r.w, (a->my - r.y) * create_height(&a->create) / r.h);
    if (button == SDL_BUTTON_LEFT || button == SDL_BUTTON_RIGHT) create_click(&a->create, button == SDL_BUTTON_RIGHT);
}

static void create_press(App *a, SDL_Keysym k)
{
    static const int32_t keys[][2] = { { SDLK_RETURN, KEY_ENTER }, { SDLK_KP_ENTER, KEY_ENTER }, { SDLK_ESCAPE, KEY_ESCAPE }, { SDLK_UP, KEY_UP }, { SDLK_DOWN, KEY_DOWN },
        { SDLK_LEFT, KEY_LEFT }, { SDLK_RIGHT, KEY_RIGHT }, { SDLK_BACKSPACE, KEY_BACK }, { SDLK_KP_PLUS, '+' }, { SDLK_KP_MINUS, '-' } };
    if (k.sym == SDLK_F11 || (k.sym == SDLK_RETURN && (k.mod & KMOD_ALT))) { set_full(a); return; }
    if (k.sym == SDLK_TAB) { create_key(&a->create, k.mod & KMOD_SHIFT ? KEY_BEFORE : KEY_NEXT); return; }
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) if (k.sym == keys[i][0]) { create_key(&a->create, keys[i][1]); return; }
    if (k.sym == SDLK_SPACE && create_telling(&a->create)) { create_key(&a->create, KEY_ENTER); return; }
    if (k.sym > ' ' && k.sym < 127) create_key(&a->create, k.sym);
}

/* 0 on success */
static int load_newest(App *a)
{
    char dir[1200], path[1300];
    saves_dir(dir, sizeof dir);
    int n = saves_list(dir, a->folder, 0, a->save);
    for (int i = 0; i < n && a->save[i].kind != SAVE_OLD; i++) { /* the original's are for choosing only */
        saves_path(dir, &a->save[i], path, sizeof path);
        if (world_load(&a->world, path)) continue;
        a->page[0] = 0;
        a->drag = -1;
        place(a);
        return 0;
    }
    return -1;
}

/* Goes on once the hero is ready, or the player thinks better of it. */
static void create_end(App *a)
{
    SDL_ShowCursor(!a->create.classic || (a->create.modern && a->create.step == STEP_FACE)); /* the original has its own pointer there */
    int how = a->create.result;
    Person who = a->create.who;
    a->create.result = CREATE_GOING;
    if (how == CREATE_GOING) return;
    if (how == CREATE_RESTORE) { list_show(a, LIST_LOAD); return; } /* list_load() goes on from there */
    a->creating = 0;
    create_close(&a->create);
    SDL_ShowCursor(1);
    a->hold = 0.3;
    if (how == CREATE_LEFT) { a->quit = a->no_game; return; }
    a->no_game = 0;
    if (new_game(a, &who)) { a->quit = 1; return; }
    a->page[0] = 0;
    if (a->classic) toast(a, "Arrow keys or click to move. Esc opens the menu.");
    else toast(a, "WASD or click to move. E to use, I for your pack and gear, F10 for spells, M for the map, Esc for the menu.");
}

static void draw_death(App *a)
{
    int x, y, k = menu_spot(a, 26 * 8, 9 * 8, &x, &y);
    Screen *s = plate(a, 26 * 8, 9 * 8);
    frame_draw(s, &a->game, 0, 0, 26, 9, 33);
    large(a, s, 11, "You have been slain");
    middle(a, s, 28, !a->classic && a->world.fight.dead == DEAD_GAZE ? "Its gaze kills. A mirror protects." : "You can go back to your last save.", TINT_NONE);
    middle(a, s, 48, "Load last save", TINT_NONE);
    frame_outline(s, 44, 45, 120, 14, OUTLINE_BLUE);
    plate_show(a, x, y, k);
}

static void draw_scene(App *a, double cx, double cy)
{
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
    memcpy(a->under, a->scr.px, (size_t)a->scr.w * a->scr.h);
    a->seen_x = cx;
    a->seen_y = cy;
    a->hero_x = square_x(a->hero.row, a->hero.col) + a->hero.dx - (int)floor(cx);
    a->hero_y = square_y(a->hero.row, a->hero.col) + a->hero.dy - (int)floor(cy);
}

static void draw(App *a)
{
    int pitch;
    double cx, cy;
    void *px;
    resize(a);
    if (a->creating) { draw_create(a); if (a->list_open) { SDL_ShowCursor(1); draw_list(a); } return; }
    if (a->filming && a->film.which != ENDING_LAST) { draw_film(a); return; }
    if (!a->tex) return;
    camera(a, &cx, &cy);
    if (a->effect) {
        cx = a->seen_x;
        cy = a->seen_y;
        memcpy(a->scr.px, a->under, (size_t)a->scr.w * a->scr.h);
        effect_draw(&a->scr, &a->game, a->effect, a->effect_t, a->effect_x, a->effect_y);
    } else draw_scene(a, cx, cy);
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
    if (a->effect) draw_effect(a, to);
    if (!a->classic && !a->map_open && !a->menu_open && !a->memo_open && !a->page[0] && !a->talk_open && !a->effect) { draw_labels(a); draw_names(a); }
    if (a->map_open) draw_map(a);
    else { draw_panel(a); if (!a->classic) draw_keys(a); }
    if (!a->map_open && !a->menu_open) { draw_slot_label(a); draw_carried(a); }
    if (a->memo_open) draw_memo(a);
    if (a->talk_open && !a->effect) draw_talk(a);
    if (a->page[0]) draw_speech(a, a->page);
    else if (a->toast_left > 0 && !a->menu_open && !a->talk_open && !(a->memo_open && !a->classic) && !fits_strip(a)) draw_note(a, a->toast);
    if (a->world.fight.dead && !a->effect) draw_death(a);
    if (a->list_open) draw_list(a);
    else if (a->menu_open) draw_menu(a);
    if (a->filming) draw_film(a);
}

/* ---- Conversations ---- */

enum { ASK_BYE = TOPICS + 1, LINKS = 10, ART_SIGN = 54, ART_CRYSTAL = 21, LINE = 10, LIST_LINE = 13 };
enum { SAY_X = 0x18, SAY_COLS = 33, SAY_TEXT = 0x59, SAY_UNDER = 0x2C, SAY_RIGHT = 0x117 };

/* The keywords on offer, in order. Returns how many. */
static int topics(const App *a, int k[TOPICS])
{
    int n = 0;
    for (int i = 0; i < TOPICS; i++) if (a->world.talk.topic[i] >= 0) k[n++] = a->world.talk.topic[i];
    return n;
}

/* A new window is up, or the conversation is over. */
static void talk_shown(App *a)
{
    Talk *t = &a->world.talk;
    if (t->show == TALK_ASK && a->talk_pick >= 0) { /* a word in the last speech was chosen */
        int k = a->talk_pick;
        a->talk_pick = NO_WORD;
        talk_word(&a->world, k);
        if (t->show != TALK_ASK) { talk_shown(a); return; }
    }
    a->talk_pick = NO_WORD;
    a->talk_since = a->talk_at = 0;
    a->talk_typed[0] = 0;
    a->talk_seed += 37;
    if (t->show == TALK_SAY) { snprintf(a->said, sizeof a->said, "%s", t->text); a->said_face = t->face; }
    if (a->world.effect) begin_effect(a); /* before the window that comes after it */
    if (t->show) return;
    a->talk_open = 0;
    a->hold = 1e9;
    settle(a);
}

/* The rules may begin a conversation too. */
static void talk_open(App *a)
{
    const Talk *t = &a->world.talk;
    if (!t->show || a->talk_open) return;
    a->talk_open = 1;
    a->talk_pick = NO_WORD;
    a->said[0] = 0;
    a->said_face = -1;
    a->path_len = 0;
    a->fire = a->throwing = 0;
    a->target = a->drag = -1;
    a->map_open = a->memo_open = a->page[0] = 0;
    a->talk_eat = a->talk_sudden = 1;
    a->want = USE_NONE;
    if (a->lift_to > 0) slide(a, 0);
    talk_shown(a);
}

static void talk_to(App *a, int i)
{
    const Creature *c = &a->world.fight.c[i];
    if (!a->classic) a->hero.facing = a->world.facing = facing_to(a, c);
    talk_start(&a->world, c->id, i);
    talk_open(a);
    a->talk_sudden = 0;
}

/* C: the nearest person or sign in view, however far. CODE.2 0048:df55 */
static void talk_near(App *a)
{
    World *w = &a->world;
    const Level *lv = lv_of(a);
    int best = 1 << 30, who = -1, row = -1, col = -1;
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        if (!creature_talks(w, c) || !monsters_seen(w, c)) continue;
        int d = abs((c->y - c->x) - (w->hy - w->hx)) + abs(c->x + c->y - w->hx - w->hy) / 2;
        if (d < best) { best = d; who = i; }
    }
    for (int r = 0; r < lv->h; r++)
        for (int c = 0; c < lv->w; c++) {
            if (!lv->seen[r][c] || world_use_kind(w, r, c) != USE_SIGN) continue;
            int dx = abs((c - w->col - r + w->row) * 32), dy = abs((c - w->col + r - w->row) * 16);
            if (dx < 160 && dy < 64 && dx + dy < best) { best = dx + dy; who = -1; row = r; col = c; }
        }
    if (who >= 0) talk_to(a, who);
    else if (row >= 0) use(a, row, col);
    else if (!a->classic) toast(a, "There is nobody here to talk to.");
}

/* The window has been read. */
static void talk_on(App *a) { talk_next(&a->world); talk_shown(a); }

/* Leaving. In Modern whatever was being handed over still is; the original forgets it. */
static void talk_leave(App *a)
{
    talk_stop(&a->world, !a->classic);
    talk_shown(a);
}

static void talk_ask(App *a, int keyword)
{
    if (keyword >= 0 && talk_word(&a->world, keyword)) talk_shown(a);
    else a->talk_typed[0] = 0;
}

/* The chosen line of the list: a topic, what was typed, or goodbye. */
static void talk_choose(App *a)
{
    int k[TOPICS], n = topics(a, k);
    if (a->talk_at < n) { talk_ask(a, k[a->talk_at]); return; }
    if (a->talk_at == ASK_BYE || (a->classic && !n && !a->talk_at) || !SDL_strcasecmp(a->talk_typed, "bye")) { talk_leave(a); return; }
    if (a->talk_typed[0]) talk_ask(a, talk_keyword(&a->world, a->talk_typed));
}

/* What a conversation shows: the original's pixels in Classic, smooth in Modern. */
static void talk_text(App *a, Screen *s, int x, int y, const char *t, int tint)
{
    if (a->classic) { hud_text_tint(&a->hud, s, x, y, t, tint); return; }
    Fine f = { .what = FINE_WORDS, .x = x, .y = y, .tint = tint };
    snprintf(f.words, sizeof f.words, "%.*s", (int)sizeof f.words - 1, t);
    fine_add(a, f);
}

static int talk_wide(const App *a, const char *t)
{
    return a->classic ? hud_text_width(&a->hud, t) : look_wide(NULL, t);
}

static void talk_outline(App *a, Screen *s, int x, int y, int w, int h)
{
    if (a->classic) frame_outline(s, x, y, w, h, OUTLINE_BLUE);
    else fine_add(a, (Fine){ .what = FINE_BOX, .x = x, .y = y, .w = w, .h = h });
}

/* Lays the speech out as the original does, and draws it unless s is NULL. Returns how many lines. */
static int say_text(App *a, Screen *s, const char *t, int face, int top, int rows)
{
    int space = talk_wide(a, " "), lines = 1, wide = 0, limit = 0xBE;
    char word[128];
    for (int pass = 0, x = SAY_TEXT, y = 0; pass < 2; pass++) {
        const char *p = t;
        if (pass) {
            if (!s) break;
            y = top + 8 + ((rows - 2) * 8 - lines * LINE) / 2;
            a->links = 0;
        }
        while (*p) {
            int link = 0;
            size_t n = 0;
            while (*p == ' ') p++;
            if (*p == '*') { link = 1; p++; }
            const char *from = p;
            for (; *p && *p != ' '; p++) if (n < sizeof word - 1) word[n++] = *p;
            word[n] = 0;
            if (!n) break;
            if (word[n - 1] == '"') word[n - 1] = '%'; /* the closing quote in the original's lettering */
            int w = talk_wide(a, word);
            if (!pass) { /* CODE.2 0048:6d77 */
                if (wide + w + space > limit) { lines++; wide = 0; limit = lines <= 5 ? 0xBE : 0xEB; }
                wide += w + space;
                continue;
            }
            if (x + w + space > SAY_RIGHT) { y += LINE; x = face >= 0 && y < top + 0x3C ? SAY_TEXT : SAY_UNDER; }
            talk_text(a, s, x - SAY_X, y, word, TINT_NONE);
            if (link && a->links < LINKS) {
                int skip = 0, at = x;
                while (word[skip] && !isalpha((unsigned char)word[skip])) { at += talk_wide(a, (char[]){ word[skip], 0 }); skip++; }
                while (n > (size_t)skip && !isalpha((unsigned char)word[n - 1])) word[--n] = 0;
                int long_ = talk_wide(a, word + skip);
                frame_underline(s, &a->game, at - SAY_X, y + 8, long_ - 1);
                a->link[a->links] = (SDL_Rect){ at - SAY_X, y, long_, LINE };
                a->link_word[a->links] = talk_keyword(&a->world, from + skip);
                a->link_letter[a->links++] = (char)toupper((unsigned char)word[skip]);
            }
            x += w + space;
        }
    }
    return lines;
}

/* Where the window goes: the original's place in Classic, the top of the window at the menus' size in Modern. */
static void talk_show_plate(App *a, int x, int y)
{
    int px, py, rw, rh;
    a->talk_zoom = a->zoom;
    a->talk_x = a->view_x + x * a->zoom;
    a->talk_y = a->view_y + y * a->zoom;
    if (!a->classic) {
        SDL_GetRendererOutputSize(a->ren, &rw, &rh);
        a->talk_zoom = menu_spot(a, a->plate.w, a->plate.h, &px, &py);
        a->talk_x = px;
        a->talk_y = 8 * a->talk_zoom;
    }
    if (a->classic) plate_show(a, a->talk_x, a->talk_y, a->talk_zoom);
    else fine_show(a, a->talk_x, a->talk_y, a->talk_zoom);
}

static void talk_face(App *a, Screen *s, int face, int x, int y)
{
    int hero = face < 0;
    if (hero) face = hero_portrait(&a->world);
    const Image *im = game_image(&a->game, a->game.art_portrait + face);
    if (!im) return;
    int back = hero && a->world.story.turned; /* the hero looks at who they talk to */
    if (!a->classic && painted(a, face)) { fine_add(a, (Fine){ .what = FINE_FACE, .x = x, .y = y, .w = face, .h = back, .tint = 255 }); return; }
    for (int i = 0; i < im->w * im->h * im->frames; i++) {
        int v = im->pixels[i], X = x + (back ? im->w - 1 - i % im->w : i % im->w), Y = y + i / im->w;
        if (v != im->transparent && X >= 0 && Y >= 0 && X < s->w && Y < s->h) s->px[Y * s->w + X] = (uint8_t)v;
    }
}

/* The shadow that becomes the seer; painted when both portraits are there. */
static void talk_crystal(App *a, Screen *s, int step, int x, int y)
{
    enum { SHADOW = 47, SEER = 49, LAST = 8 };
    if (step > LAST) step = LAST;
    a->fines = 0; /* not the portrait that is there already */
    if (a->classic || !painted(a, SHADOW) || !painted(a, SEER)) {
        draw_image(s, &a->game, ART_CRYSTAL, step, x, y);
        return;
    }
    int there = step * 255 / LAST, gone = (255 - there) * 2;
    if (gone) fine_add(a, (Fine){ .what = FINE_FACE, .x = x, .y = y, .w = SHADOW, .tint = gone > 255 ? 255 : gone });
    if (there) fine_add(a, (Fine){ .what = FINE_FACE, .x = x, .y = y, .w = SEER, .tint = there });
}

static void talk_cursor(Screen *s, int x, int y)
{
    for (int i = 0; i < 21; i++) s->px[(y + 1 + i / 3) * s->w + x + 1 + i % 3] = OUTLINE_BLUE;
}

/* Modern's list, under what was said last: item i's place on the plate. */
static SDL_Rect ask_spot(const App *a, int i, int n)
{
    int rows = (n + 1) / 2, last = i >= TOPICS;
    return (SDL_Rect){ i == ASK_BYE ? 200 : !last && i % 2 ? 140 : 18, a->ask_top + (last ? rows : i / 2) * LIST_LINE, i == ASK_BYE ? 48 : i == TOPICS ? 174 : 112, 12 };
}

static int say_rows(int lines) { return lines < 6 ? 9 : ((lines - 5) * 10 + 5) / 8 + 9; } /* CODE.2 0048:6f69 */

static void draw_said(App *a, int list)
{
    const Talk *t = &a->world.talk;
    int rows = say_rows(say_text(a, NULL, a->said, a->said_face, 0, 0)), k[TOPICS], n = topics(a, k), all = rows;
    if (list) all += ((n + 1) / 2 + 1) * LIST_LINE / 8 + 1;
    Screen *s = plate(a, SAY_COLS * 8, all * 8);
    frame_draw(s, &a->game, 0, 0, SAY_COLS, all, (unsigned)a->talk_seed);
    int face = a->said_face >= 0 ? a->said_face : t->person;
    talk_face(a, s, face, 0x24 - SAY_X, 10);
    int step = (int)(a->talk_since * 18.2 / 2);
    if (!list && t->special) talk_crystal(a, s, step, 0x24 - SAY_X, 10);
    a->links = 0;
    if (a->said[0]) say_text(a, s, a->said, face, 0, rows);
    if (!list) return;
    a->ask_top = rows * 8 - 5;
    char word[WORD_LEN + 16];
    for (int i = 0; i < n; i++) {
        SDL_Rect q = ask_spot(a, i, n);
        talk_topic(&a->world, word, k[i]);
        talk_text(a, s, q.x + 3, q.y + 2, word, TINT_NONE);
        if (i == a->talk_at) talk_outline(a, s, q.x, q.y, talk_wide(a, word) + 6, q.h);
    }
    SDL_Rect q = ask_spot(a, TOPICS, n), bye = ask_spot(a, ASK_BYE, n);
    snprintf(word, sizeof word, "Ask about: ");
    talk_text(a, s, q.x + 3, q.y + 2, word, TINT_GREY);
    int x = q.x + 3 + talk_wide(a, word);
    talk_text(a, s, x, q.y + 2, a->talk_typed, TINT_NONE);
    if (a->talk_at == TOPICS) talk_cursor(s, x + talk_wide(a, a->talk_typed), q.y + 1);
    if (a->talk_at == TOPICS) talk_outline(a, s, q.x, q.y, q.w, q.h);
    talk_text(a, s, bye.x + 3, bye.y + 2, "Goodbye", TINT_NONE);
    if (a->talk_at == ASK_BYE) talk_outline(a, s, bye.x, bye.y, bye.w, bye.h);
}

/* The original's list. CODE.2 0048:76c0 */
static void draw_words(App *a)
{
    int k[TOPICS], n = topics(a, k), rows = n < 4 ? 9 : (n - 3) * 10 / 8 + 10;
    char word[WORD_LEN];
    Screen *s = plate(a, 23 * 8, rows * 8);
    frame_draw(s, &a->game, 0, 0, 23, rows, (unsigned)a->talk_seed);
    talk_face(a, s, -1, 0xE7 - 0x6A, 10);
    for (int i = 0; i < (n ? n : 1); i++) {
        if (!n) snprintf(word, sizeof word, "Bye");
        else talk_topic(&a->world, word, k[i]);
        talk_text(a, s, 16, 0x11 + LINE * i, word, TINT_NONE);
        if (i == a->talk_at) talk_outline(a, s, 15, 0x10 + LINE * i, talk_wide(a, word) + 2, 11);
    }
    if (!n) n = 1;
    talk_text(a, s, 17, 0x11 + LINE * n, a->talk_typed, TINT_NONE);
    talk_cursor(s, 17 + talk_wide(a, a->talk_typed), 0x11 + LINE * n);
    if (a->talk_at >= n) talk_outline(a, s, 15, 0x10 + LINE * n, 0x6C, 11);
}

static void draw_talk(App *a)
{
    const Talk *t = &a->world.talk;
    a->fines = 0;
    if (t->show == TALK_SAY || (t->show == TALK_ASK && !a->classic)) {
        draw_said(a, t->show == TALK_ASK);
        talk_show_plate(a, SAY_X, 8);
    } else if (t->show == TALK_ASK) {
        draw_words(a);
        talk_show_plate(a, 0x6A, 10);
    } else if (t->show == TALK_SIGNS) { /* CODE.2 0048:6e24 */
        uint8_t sign[SPELL_LEN];
        int n = talk_signs(&a->world, sign);
        Screen *s = plate(a, 34 * 8, 80);
        frame_draw(s, &a->game, 0, 0, 34, 10, (unsigned)a->talk_seed);
        for (int i = 0; i < n && i <= a->talk_since * 18.2 / 12; i++) draw_image(s, &a->game, ART_SIGN, sign[i] + 1, (320 - 32 * n) / 2 + 4 + 32 * i - 0x18, 0x28 - 0x14);
        talk_show_plate(a, 0x18, 0x14);
    } else { /* CODE.2 0048:723b */
        char part[WRAP_LINES][WRAP_LEN];
        char text[TALK_LEN];
        int len = snprintf(text, sizeof text, "%s", t->text);
        if (len > 0 && text[len - 1] == '"') text[len - 1] = '%';
        int n = wrap(a, text, 0xB4 - talk_wide(a, " "), part);
        Screen *s = plate(a, 31 * 8, 72);
        frame_draw(s, &a->game, 0, 0, 31, 9, (unsigned)a->talk_seed);
        talk_face(a, s, t->show == TALK_AS ? t->face : -1, 0xE4 - 0x28, 10);
        for (int i = 0; i < n; i++) talk_text(a, s, 0x36 - 0x28, 0x55 - 0x30 - 5 * n + LINE * i, part[i], TINT_NONE);
        talk_show_plate(a, 0x28, 0x30);
    }
}

static int talk_link(const App *a)
{
    int x = (a->mx - a->talk_x) / a->talk_zoom, y = (a->my - a->talk_y) / a->talk_zoom;
    for (int i = 0; i < a->links; i++) {
        const SDL_Rect *q = &a->link[i];
        if (a->mx >= a->talk_x && a->my >= a->talk_y && x >= q->x && x < q->x + q->w && y >= q->y && y < q->y + q->h) return i;
    }
    return -1;
}

/* The line of the list under the mouse, or -1. */
static int talk_line(const App *a)
{
    int k[TOPICS], n = topics(a, k);
    if (a->mx < a->talk_x || a->my < a->talk_y || !a->talk_zoom) return -1;
    int x = (a->mx - a->talk_x) / a->talk_zoom, y = (a->my - a->talk_y) / a->talk_zoom;
    if (a->classic) {
        int i = y < 0x11 ? -1 : (y - 0x11) / LINE;
        return x >= 15 && x < 15 + 0x6C && i >= 0 && i <= (n ? n : 1) ? i : -1;
    }
    for (int i = 0; i <= ASK_BYE; i++) {
        if (i >= n && i < TOPICS) continue;
        SDL_Rect q = ask_spot(a, i, n);
        if (x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h) return i;
    }
    return -1;
}

static void talk_mouse(App *a)
{
    int i = a->world.talk.show == TALK_ASK ? talk_line(a) : -1;
    if (i >= 0) a->talk_at = i;
}

/* 1 while keys and clicks meant for a fight are still coming in. */
static int talk_early(App *a)
{
    if (a->talk_sudden && a->talk_since < 0.7) return 1;
    a->talk_sudden = 0;
    return 0;
}

static void talk_button(App *a, int button)
{
    if (talk_early(a)) return;
    const Talk *t = &a->world.talk;
    int k = a->links ? talk_link(a) : -1, line_ = t->show == TALK_ASK ? talk_line(a) : -1;
    a->hold = 1e9;
    if (button == SDL_BUTTON_RIGHT) { talk_leave(a); return; }
    if (button != SDL_BUTTON_LEFT) return;
    if (t->show != TALK_ASK) {
        if (t->show == TALK_SAY && k >= 0) a->talk_pick = a->link_word[k];
        talk_on(a);
    } else if (!a->classic && k >= 0) talk_ask(a, a->link_word[k]);
    else if (line_ >= 0) { a->talk_at = line_; talk_choose(a); }
}

static void talk_key(App *a, SDL_Keysym k)
{
    const Talk *t = &a->world.talk;
    int list[TOPICS], n = topics(a, list), typing = a->classic ? (n ? n : 1) : TOPICS;
    size_t len = strlen(a->talk_typed);
    a->talk_eat = 1; /* the letter this key makes is not for the next window */
    if (talk_early(a)) return;
    if (k.sym == SDLK_ESCAPE) { talk_leave(a); return; }
    if ((k.sym >= SDLK_LCTRL && k.sym <= SDLK_RGUI) || k.sym == SDLK_CAPSLOCK) return;
    if (t->show != TALK_ASK) {
        if (t->show == TALK_SAY && (!a->classic || (k.mod & (KMOD_SHIFT | KMOD_CAPS)))) /* the first letter of a red word */
            for (int i = 0; i < a->links; i++) if (k.sym == tolower(a->link_letter[i])) { a->talk_pick = a->link_word[i]; break; }
        talk_on(a);
        return;
    }
    a->talk_eat = 0;
    if (k.sym == SDLK_RETURN || k.sym == SDLK_KP_ENTER) { a->talk_eat = 1; talk_choose(a); }
    else if (k.sym == SDLK_BACKSPACE) { if (len) a->talk_typed[len - 1] = 0; }
    else if (a->classic) {
        if (k.sym == SDLK_UP && a->talk_at > 0) a->talk_at--;
        else if (k.sym == SDLK_DOWN && a->talk_at < typing) a->talk_at++;
    } else if (k.sym == SDLK_LEFT || k.sym == SDLK_RIGHT) {
        if (a->talk_at >= TOPICS) a->talk_at = a->talk_at == TOPICS ? ASK_BYE : TOPICS;
        else if ((a->talk_at ^ 1) < n) a->talk_at ^= 1;
    } else if (k.sym == SDLK_DOWN) {
        if (a->talk_at + 2 < n) a->talk_at += 2;
        else if (a->talk_at < TOPICS) a->talk_at = a->talk_at / 2 < (n - 1) / 2 ? n - 1 : a->talk_at % 2 ? ASK_BYE : TOPICS;
    } else if (k.sym == SDLK_UP) {
        if (a->talk_at >= TOPICS) { if (n) a->talk_at = a->talk_at == ASK_BYE || n % 2 == 0 ? n - 1 - (a->talk_at == TOPICS) : n - 1; }
        else if (a->talk_at >= 2) a->talk_at -= 2;
    }
}

static void talk_type(App *a, const char *s)
{
    if (a->talk_eat || a->world.talk.show != TALK_ASK) return;
    int k[TOPICS], n = topics(a, k);
    size_t len = strlen(a->talk_typed);
    if (s[0] < 32 || s[0] > 126 || s[1] || (s[0] == ' ' && !len) || len + 1 >= sizeof a->talk_typed) return;
    a->talk_at = a->classic ? (n ? n : 1) : TOPICS;
    a->talk_typed[len] = s[0];
    a->talk_typed[len + 1] = 0;
    if (hud_text_width(&a->hud, a->talk_typed) > 0x5E) a->talk_typed[len] = 0;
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
static void come_back(App *a) { if (load_newest(a)) create_start(a); }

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
        else if (!alt) talk_near(a);
        return 1;
    case SDLK_q: if (!alt) return 0; a->menu_open = 1; a->list_open = a->disks = 0; a->menu_at = M_QUIT; a->path_len = 0; return 1;
    case SDLK_v: a->about = 1; a->toast_left = 0; return 1;
    case SDLK_a: if (!alt) break; a->menu_open = 1; a->list_open = a->disks = 0; a->menu_at = M_NEW; a->path_len = 0; return 1;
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

/* Somebody to talk to within two squares, or -1. */
static int beside(const App *a)
{
    const World *w = &a->world;
    int best = -1, least = 72;
    for (int i = 0; i < w->fight.count; i++) {
        const Creature *c = &w->fight.c[i];
        int d = abs(c->x - w->hx) > abs(c->y - w->hy) ? abs(c->x - w->hx) : abs(c->y - w->hy);
        if (d < least && creature_talks(w, c) && !(c->flags & C_HOSTILE) && monsters_seen(w, c)) { least = d; best = i; }
    }
    return best;
}

static void on_key(App *a, SDL_Keysym k)
{
    int r, c;
    if (k.sym == SDLK_F11 || (k.sym == SDLK_RETURN && (k.mod & KMOD_ALT))) { set_full(a); return; }
    if (a->list_open && a->creating) { list_key(a, k.sym); return; }
    if (a->effect) { if (k.sym == SDLK_ESCAPE || k.sym == SDLK_SPACE || k.sym == SDLK_RETURN) a->effect = EFFECT_NONE; return; }
    if (a->talk_open) { talk_key(a, k); return; }
    if (a->list_open) { list_key(a, k.sym); return; }
    if (a->menu_open && a->asking) { /* any key but Y is no */
        if (k.sym == SDLK_y) menu_do(a, M_NEW);
        else a->asking = a->menu_open = 0;
        return;
    }
    if (a->menu_open) {
        static const char modern[] = "lmfnq"; /* S goes down, as in WASD */
        static const int8_t line[] = { M_LOAD, M_MODE, M_FULL, M_NEW, M_QUIT };
        const char *from = a->classic ? menu_letter[a->disks] : modern, *letter = k.sym >= 'a' && k.sym <= 'z' ? strchr(from, (char)k.sym) : NULL;
        int choice = !letter ? -1 : a->classic ? menu_order[a->disks][letter - from] : line[letter - from];
        if (k.sym == SDLK_ESCAPE) a->menu_open = 0;
        else if (a->classic) { if (letter) menu_do(a, choice); } /* no line is chosen, so no Enter */
        else if (k.sym == SDLK_UP || k.sym == SDLK_w) a->menu_at = (a->menu_at + M_COUNT - 1) % M_COUNT;
        else if (k.sym == SDLK_DOWN || k.sym == SDLK_s) a->menu_at = (a->menu_at + 1) % M_COUNT;
        else if (k.sym == SDLK_RETURN || k.sym == SDLK_SPACE || k.sym == SDLK_e) menu_do(a, a->menu_at);
        else if (k.sym == SDLK_r) menu_do(a, M_RESUME);
        else if (letter) { a->menu_at = choice; if (choice != M_NEW) menu_do(a, choice); } /* a new game still wants Enter */
        return;
    }
    if (a->world.fight.dead) { if (k.sym == SDLK_ESCAPE) { a->menu_open = 1; a->list_open = a->disks = 0; a->menu_at = 0; } else if (k.sym == SDLK_RETURN || k.sym == SDLK_SPACE || k.sym == SDLK_F9) come_back(a); return; }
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
        else { a->menu_open = 1; a->list_open = a->disks = 0; a->menu_at = 0; a->path_len = 0; }
        break;
    case SDLK_TAB: case SDLK_m:
        if (!a->classic && !(k.mod & KMOD_ALT)) a->map_open = !a->map_open;
        break;
    case SDLK_i: slide(a, a->lift_to > 64 ? 0 : PANEL_H); break;
    case SDLK_o: case SDLK_p: a->menu_open = 1; a->list_open = a->disks = 0; a->menu_at = 0; a->path_len = 0; break; /* the original's options and pause */
    case SDLK_t: world_take(&a->world, a->hero.row, a->hero.col, -1); settle(a); break;
    case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5: case SDLK_6:
        press_attack(a, k.sym >= SDLK_4, (k.sym - SDLK_1) % 3);
        break;
    case SDLK_e: case SDLK_SPACE: case SDLK_RETURN:
        if (k.sym == SDLK_SPACE && !a->classic && close_enemy(a) >= 0) break; /* fight_on() strikes while it is held */
        if (!a->map_open && nearest(a, &r, &c)) { a->path_len = 0; use(a, r, c); }
        else if (!a->map_open && (c = beside(a)) >= 0) talk_to(a, c);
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
    if (a->list_open && a->creating) { list_button(a, button); return; }
    if (a->effect) { a->effect = EFFECT_NONE; a->hold = 1e9; return; }
    if (a->talk_open) { talk_button(a, button); return; }
    if (a->list_open) { list_button(a, button); return; }
    if (a->menu_open && a->asking) { a->asking = a->menu_open = 0; a->hold = 1e9; return; }
    if (a->menu_open) {
        if (button == SDL_BUTTON_RIGHT) a->menu_open = 0; /* as in the original */
        for (int i = 0; i < M_ALL; i++) if (button == SDL_BUTTON_LEFT && inside(a, menu_rect(a, i))) { menu_do(a, i); break; }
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
        } else if (hit == HUD_DISK) { a->menu_open = 1; a->list_open = a->disks = 0; a->menu_at = 0; a->path_len = 0; }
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
    snprintf(a.folder, sizeof a.folder, "%s", folder);
    if (!shot) save_folder(folder);
    a.keep = !shot && at[0] < 0;
    if (!shot) load_settings(&a);
    if (force_classic) a.classic = 1;
    if (a.full) SDL_SetWindowFullscreen(a.win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    resize(&a);
    a.panel = SDL_CreateTexture(a.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, PANEL_W, PANEL_H);
    a.memo = SDL_CreateTexture(a.ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, MEMO_W, MEMO_H);
    if (!a.panel || !a.memo || hud_open(&a.hud, &a.game) || font_load(&a.game.res, 0, &a.big, a.big_w) || ui_open(&a.ui, a.ren, &a.game) || new_game(&a, NULL)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Resummoning", "The game files could not be read, or there is not enough memory.", a.win);
        SDL_Quit();
        return 1;
    }
    if (at[0] >= 0) { world_go(&a.world, at[0], at[1], at[2]); settle(&a); }
    else if (a.keep && (!load_game(&a, "auto.sav") || !load_newest(&a))) toast(&a, "Welcome back. Esc opens the menu.");
    else if (a.keep) { a.no_game = 1; create_start(&a); }

    Uint64 last = SDL_GetPerformanceCounter();
    SDL_RendererInfo info;
    int vsync = !SDL_GetRendererInfo(a.ren, &info) && (info.flags & SDL_RENDERER_PRESENTVSYNC);
    while (!a.quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) a.quit = 1;
            else if (a.filming && e.type == SDL_KEYDOWN) { if (!e.key.repeat) film_key(&a, e.key.keysym); }
            else if (a.filming && e.type == SDL_MOUSEBUTTONDOWN) ending_skip(&a.film);
            else if (a.filming && e.type == SDL_DROPFILE) SDL_free(e.drop.file);
            else if (a.filming && e.type != SDL_WINDOWEVENT) ;
            else if (a.creating && !a.list_open && a.create.result) ; /* made up their mind already */
            else if (a.creating && !a.list_open && e.type == SDL_KEYDOWN && (!e.key.repeat || (e.key.keysym.sym != SDLK_RETURN && (a.classic || e.key.keysym.sym != SDLK_ESCAPE) && !create_telling(&a.create)))) create_press(&a, e.key.keysym);
            else if (a.creating && !a.list_open && e.type == SDL_TEXTINPUT) create_type(&a.create, e.text.text);
            else if (a.creating && !a.list_open && e.type == SDL_MOUSEMOTION) { mouse_at(&a, e.motion.x, e.motion.y); create_point(&a, 0); }
            else if (a.creating && !a.list_open && e.type == SDL_MOUSEBUTTONDOWN) { mouse_at(&a, e.button.x, e.button.y); create_point(&a, e.button.button); }
            else if (a.creating && !a.list_open && e.type == SDL_DROPFILE) SDL_free(e.drop.file);
            else if (a.creating && !a.list_open && e.type != SDL_WINDOWEVENT) ;
            else if (e.type == SDL_KEYDOWN && (!e.key.repeat || a.packing || ((a.talk_open || a.list_open) && e.key.keysym.sym == SDLK_BACKSPACE))) on_key(&a, e.key.keysym);
            else if (e.type == SDL_TEXTINPUT && a.list_open) list_type(&a, e.text.text);
            else if (e.type == SDL_TEXTINPUT && a.talk_open) talk_type(&a, e.text.text);
            else if (e.type == SDL_KEYUP) on_key_up(&a, e.key.keysym);
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) { a.throwing = a.fire = 0; sticky_question(1); }
            else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) sticky_question(0);
            else if (e.type == SDL_MOUSEMOTION) {
                mouse_at(&a, e.motion.x, e.motion.y);
                if (a.talk_open) talk_mouse(&a);
                if (a.sliding) {
                    int px, py, k = panel_at(&a, &px, &py);
                    slide(&a, a.slide_was + (double)(a.slide_from - a.my) / k);
                    a.lift = a.lift_to;
                }
                if (a.list_open) { int i = a.classic && !a.list_ask ? list_hit(&a) : -1; if (i >= 0) a.list_at = i; }
                else if (a.menu_open) for (int i = 0; i < M_COUNT; i++) if (inside(&a, menu_rect(&a, i))) a.menu_at = i;
            } else if (e.type == SDL_MOUSEBUTTONDOWN) { mouse_at(&a, e.button.x, e.button.y); on_button(&a, e.button.button); }
            else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_MIDDLE) a.wheel_at = SDL_GetTicks() + 250; /* pressing a wheel often turns it */
            else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_RIGHT) { if (a.fire == SDL_BUTTON_RIGHT) a.fire = 0; }
            else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) { mouse_at(&a, e.button.x, e.button.y); end_drag(&a); if (a.fire == SDL_BUTTON_LEFT) a.fire = 0; }
            else if (e.type == SDL_MOUSEWHEEL && e.wheel.y && a.list_open) { if (!a.list_ask) list_move(&a, a.list_at + (e.wheel.y < 0 ? 1 : -1)); }
            else if (e.type == SDL_MOUSEWHEEL && (a.talk_open || a.effect)) ;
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
        if ((a.list_blink += dt) >= 1) a.list_blink = 0;
        if (a.creating && !a.list_open) { create_tick(&a.create, dt); create_end(&a); }
        if (a.filming) { ending_tick(&a.film, dt * CLOCK_RATE / 10); film_end(&a); }
        int waits = a.creating || a.filming;
        if (!waits && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) && a.hold <= 0 && a.drag < 0 && !a.sliding && !a.map_open && !a.memo_open && !a.menu_open && !a.page[0] && !a.talk_open) {
            click(&a, 0); /* keep following a held button */
            a.hold = 0.1;
        }
        if (!waits) { update(&a, dt); talk_open(&a); }
        if (!waits && a.world.ending && !a.world.talk.show && !a.talk_open && !a.effect) film_start(&a);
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
    while (a.world.talk.show) talk_stop(&a.world, 1); /* nothing promised is lost */
    save_game(&a, "auto.sav");
    ui_close(&a.ui);
    hud_close(&a.hud);
    fine_forget(&a);
    paint_forget(&a);
    free(a.paint);
    free(a.panel_fine);
    for (int i = 0; i < FACES; i++) SDL_FreeSurface(a.painted[i]);
    for (int i = 0; i < STORIES; i++) if (a.story[i]) SDL_DestroyTexture(a.story[i]);
    if (a.sheet) SDL_DestroyTexture(a.sheet);
    free(a.fine);
    image_free(&a.big);
    world_close(&a.world);
    game_close(&a.game);
    free(a.scr.px);
    SDL_Quit();
    return 0;
}
