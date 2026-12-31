/* Resummoning: window, controls and the walk-around loop. */
#define _XOPEN_SOURCE 700
#include "game.h"
#include <SDL.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

enum { TICK_MS = 16, STEP_TICKS = 12, MIN_ZOOM = 1, MAX_ZOOM = 6 };

typedef struct {
    Game game;
    Level level;
    int level_no;
    Hero hero;
    int to_row, to_col, tick;             /* step in progress when tick > 0 */
    int16_t path[LEVEL_MAX * LEVEL_MAX];  /* click-to-move route, last square first */
    int path_len;
    int zoom, map_open, full;
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex;
    Screen scr;
} App;

/* Row and column step for each facing, clockwise from screen up-left. */
static const int8_t face_step[8][2] = { {-1,0}, {-1,1}, {0,1}, {1,1}, {1,0}, {1,-1}, {0,-1}, {-1,-1} };

static void config_path(char *out, size_t n)
{
    char *p = SDL_GetPrefPath("Resummoning", "Resummoning");
    snprintf(out, n, "%sgamefolder.txt", p ? p : "");
    SDL_free(p);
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

static void enter_level(App *a, int no, int row, int col)
{
    static Level next;
    if (no < 0 || (uint32_t)no >= a->game.levels.count || level_load(&a->game.levels, (uint32_t)no, &next)) return;
    if (!level_walkable(&next, row, col)) { /* nearest open square to the middle */
        int best = 1 << 30;
        for (int r = 0; r < next.h; r++)
            for (int c = 0; c < next.w; c++) {
                int d = abs(r - next.h / 2) + abs(c - next.w / 2);
                if (d < best && level_walkable(&next, r, c)) { best = d; row = r; col = c; }
            }
        if (best == 1 << 30) return;
    }
    a->level = next;
    a->level_no = no;
    a->hero = (Hero){ row, col, 0, 0, a->hero.facing, 0 };
    a->tick = a->path_len = 0;
    level_light(&a->level, row, col);
    level_shape(&a->level, &a->game.walls);
    char title[80];
    snprintf(title, sizeof title, "Resummoning - level %d", no);
    SDL_SetWindowTitle(a->win, title);
}

/* Diagonal steps may not cut wall corners. */
static int can_step(const Level *lv, int r, int c, int d)
{
    int dr = face_step[d][0], dc = face_step[d][1];
    if (!level_walkable(lv, r + dr, c + dc)) return 0;
    return !dr || !dc || (level_walkable(lv, r + dr, c) && level_walkable(lv, r, c + dc));
}

static void route_to(App *a, int row, int col)
{
    static int16_t from[LEVEL_MAX * LEVEL_MAX], queue[LEVEL_MAX * LEVEL_MAX];
    a->path_len = 0;
    if (!level_walkable(&a->level, row, col) || !a->level.seen[row][col]) return;
    int r0 = a->tick ? a->to_row : a->hero.row, c0 = a->tick ? a->to_col : a->hero.col;
    int start = r0 * LEVEL_MAX + c0, goal = row * LEVEL_MAX + col, head = 0, tail = 0;
    memset(from, -1, sizeof from);
    from[start] = (int16_t)start;
    queue[tail++] = (int16_t)start;
    while (head < tail && from[goal] < 0) {
        int at = queue[head++];
        for (int k = 0; k < 8; k++) {
            int d = k < 4 ? k * 2 : k * 2 - 7; /* straight steps first */
            int r = at / LEVEL_MAX, c = at % LEVEL_MAX;
            if (!can_step(&a->level, r, c, d)) continue;
            int to = (r + face_step[d][0]) * LEVEL_MAX + c + face_step[d][1];
            if (from[to] >= 0) continue;
            from[to] = (int16_t)at;
            queue[tail++] = (int16_t)to;
        }
    }
    if (from[goal] < 0) return;
    for (int at = goal; at != start; at = from[at]) a->path[a->path_len++] = (int16_t)at;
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

static void begin_step(App *a)
{
    int d = held_direction();
    if (d >= 0) {
        a->path_len = 0;
        a->hero.facing = d;
        if (!can_step(&a->level, a->hero.row, a->hero.col, d)) { /* slide along walls */
            int l = (d + 7) & 7, r = (d + 1) & 7;
            int okl = can_step(&a->level, a->hero.row, a->hero.col, l), okr = can_step(&a->level, a->hero.row, a->hero.col, r);
            if (okl == okr) d = -1; else d = okl ? l : r;
        }
    } else if (a->path_len) {
        int at = a->path[--a->path_len];
        int dr = at / LEVEL_MAX - a->hero.row, dc = at % LEVEL_MAX - a->hero.col;
        for (int k = 0; k < 8; k++) if (face_step[k][0] == dr && face_step[k][1] == dc) d = k;
        if (d < 0 || !can_step(&a->level, a->hero.row, a->hero.col, d)) { a->path_len = 0; d = -1; }
    }
    if (d < 0) { a->hero.step = 0; return; }
    a->hero.facing = d;
    a->to_row = a->hero.row + face_step[d][0];
    a->to_col = a->hero.col + face_step[d][1];
    a->tick = 1;
}

static void update(App *a)
{
    Hero *h = &a->hero;
    if (!a->tick) begin_step(a);
    if (!a->tick) return;
    int w = square_x(a->to_row, a->to_col) - square_x(h->row, h->col);
    int v = square_y(a->to_row, a->to_col) - square_y(h->row, h->col);
    h->dx = w * a->tick / STEP_TICKS;
    h->dy = v * a->tick / STEP_TICKS;
    h->step = 1 + a->tick * 2 / STEP_TICKS % 2 + ((h->row + h->col) & 1) * 2;
    if (++a->tick > STEP_TICKS) {
        h->row = a->to_row;
        h->col = a->to_col;
        h->dx = h->dy = 0;
        a->tick = 0;
        level_light(&a->level, h->row, h->col);
        level_shape(&a->level, &a->game.walls);
    }
}

static void camera(const App *a, int *x, int *y)
{
    *x = square_x(a->hero.row, a->hero.col) + a->hero.dx + 16 - a->scr.w / 2;
    *y = square_y(a->hero.row, a->hero.col) + a->hero.dy + 16 - a->scr.h / 2;
}

static void resize(App *a)
{
    int w, h;
    SDL_GetRendererOutputSize(a->ren, &w, &h);
    w = (w + a->zoom - 1) / a->zoom;
    h = (h + a->zoom - 1) / a->zoom;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (a->tex && w == a->scr.w && h == a->scr.h) return;
    uint8_t *px = malloc((size_t)w * h);
    SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!px || !t) { free(px); if (t) SDL_DestroyTexture(t); return; }
    free(a->scr.px);
    if (a->tex) SDL_DestroyTexture(a->tex);
    a->scr = (Screen){ w, h, px };
    a->tex = t;
}

static void click(App *a, int mx, int my)
{
    int ww, wh, rw, rh, cx, cy;
    SDL_GetWindowSize(a->win, &ww, &wh);
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    if (!ww || !wh) return;
    camera(a, &cx, &cy);
    /* The middle of a square's floor diamond is (16, 24) from its corner. */
    double x = (double)mx * rw / ww / a->zoom + cx - 16, y = (double)my * rh / wh / a->zoom + cy - 24;
    int col = (int)SDL_floor((x / 32 + y / 16) / 2 + 0.5), row = (int)SDL_floor((y / 16 - x / 32) / 2 + 0.5);
    if (row >= 0 && col >= 0 && row < a->level.h && col < a->level.w) route_to(a, row, col);
}

static void draw_map(App *a)
{
    int rw, rh;
    SDL_GetRendererOutputSize(a->ren, &rw, &rh);
    int sx = rw * 8 / 10 / a->level.w, sy = rh * 8 / 10 / a->level.h, s = sx < sy ? sx : sy;
    if (s < 1) s = 1;
    int x0 = (rw - s * a->level.w) / 2, y0 = (rh - s * a->level.h) / 2;
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(a->ren, 10, 10, 16, 215);
    SDL_Rect back = { x0 - s, y0 - s, s * (a->level.w + 2), s * (a->level.h + 2) };
    SDL_RenderFillRect(a->ren, &back);
    for (int r = 0; r < a->level.h; r++)
        for (int c = 0; c < a->level.w; c++) {
            if (!a->level.known[r][c]) continue;
            int t = a->level.tile[r][c];
            if (t < 0x0F) SDL_SetRenderDrawColor(a->ren, 150, 150, 165, 255);
            else if (level_walkable(&a->level, r, c)) SDL_SetRenderDrawColor(a->ren, 62, 66, 84, 255);
            else SDL_SetRenderDrawColor(a->ren, 130, 96, 50, 255);
            SDL_Rect q = { x0 + c * s, y0 + r * s, s, s };
            SDL_RenderFillRect(a->ren, &q);
        }
    SDL_SetRenderDrawColor(a->ren, 255, 210, 70, 255);
    SDL_Rect me = { x0 + a->hero.col * s, y0 + a->hero.row * s, s, s };
    SDL_RenderFillRect(a->ren, &me);
}

static void draw(App *a)
{
    int cx, cy, pitch;
    void *px;
    resize(a);
    if (!a->tex) return;
    camera(a, &cx, &cy);
    draw_level(&a->scr, &a->game, &a->level, &a->hero, cx, cy);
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
    SDL_Rect to = { 0, 0, a->scr.w * a->zoom, a->scr.h * a->zoom };
    SDL_RenderCopy(a->ren, a->tex, NULL, &to);
    if (a->map_open) draw_map(a);
    SDL_RenderPresent(a->ren);
}

static int on_key(App *a, SDL_Keysym k)
{
    switch (k.sym) {
    case SDLK_ESCAPE:
        if (a->map_open) { a->map_open = 0; return 1; }
        return 0;
    case SDLK_TAB: case SDLK_m: a->map_open = !a->map_open; break;
    case SDLK_RETURN: if (!(k.mod & KMOD_ALT)) break; /* fall through */
    case SDLK_F11:
        a->full = !a->full;
        SDL_SetWindowFullscreen(a->win, a->full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        break;
    case SDLK_PAGEDOWN: enter_level(a, a->level_no + 1, -1, -1); break; /* preview only */
    case SDLK_PAGEUP: enter_level(a, a->level_no - 1, -1, -1); break;
    }
    return 1;
}

int main(int argc, char **argv)
{
    static App a;
    char folder[1024] = "";
    const char *shot = NULL;
    int frames = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) { shot = argv[++i]; frames = 30; }
        else snprintf(folder, sizeof folder, "%s", argv[i]);
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    a.zoom = 2;
    a.win = SDL_CreateWindow("Resummoning", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720,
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
    a.hero.facing = 1;
    enter_level(&a, a.game.start_level, a.game.start_row, a.game.start_col);

    int run = 1;
    Uint32 last = SDL_GetTicks();
    while (run) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) run = 0;
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) run &= on_key(&a, e.key.keysym);
            else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT && !a.map_open) click(&a, e.button.x, e.button.y);
            else if (e.type == SDL_MOUSEMOTION && (e.motion.state & SDL_BUTTON_LMASK) && !a.map_open) click(&a, e.motion.x, e.motion.y);
            else if (e.type == SDL_MOUSEWHEEL) {
                a.zoom += (e.wheel.y > 0) - (e.wheel.y < 0);
                if (a.zoom < MIN_ZOOM) a.zoom = MIN_ZOOM;
                if (a.zoom > MAX_ZOOM) a.zoom = MAX_ZOOM;
            } else if (e.type == SDL_DROPFILE) SDL_free(e.drop.file);
        }
        Uint32 now = SDL_GetTicks();
        if (now - last > 250) last = now - 250;
        while (now - last >= TICK_MS) { update(&a); last += TICK_MS; }
        draw(&a);
        if (shot && --frames <= 0) {
            FILE *f = fopen(shot, "wb");
            if (f) {
                fprintf(f, "P6 %d %d 255\n", a.scr.w, a.scr.h);
                for (int i = 0; i < a.scr.w * a.scr.h; i++) fwrite(a.game.palette + a.scr.px[i] * 3, 1, 3, f);
                fclose(f);
            }
            run = 0;
        }
        SDL_Delay(1);
    }
    game_close(&a.game);
    free(a.scr.px);
    SDL_Quit();
    return 0;
}
