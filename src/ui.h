/* Text, icons and panels drawn over the game at any size. */
#ifndef UI_H
#define UI_H
#include "game.h"
#include <SDL.h>

typedef struct {
    SDL_Renderer *ren;
    SDL_Texture *font, *icon[256];
    Game *game;
    float scale;       /* 1 at 720 lines */
} Ui;

int ui_open(Ui *u, SDL_Renderer *ren, Game *g);
void ui_close(Ui *u);
float ui_width(const Ui *u, const char *s, float size);
void ui_text(Ui *u, float x, float y, float size, SDL_Color c, const char *s);
/* Wraps to `width`; returns the height. Draws nothing when `draw` is 0. */
float ui_wrap(Ui *u, float x, float y, float width, float size, SDL_Color c, const char *s, int draw);
void ui_box(Ui *u, SDL_FRect r, SDL_Color fill, SDL_Color edge);
void ui_icon(Ui *u, int type, SDL_FRect r); /* centred, whole-number zoom */
#endif
