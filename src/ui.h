/* Pack pictures drawn over the game at any size. */
#ifndef UI_H
#define UI_H
#include "game.h"
#include <SDL.h>

typedef struct {
    SDL_Renderer *ren;
    SDL_Texture *icon[256];
    Game *game;
    float scale;       /* 1 at 720 lines */
} Ui;

int ui_open(Ui *u, SDL_Renderer *ren, Game *g);
void ui_close(Ui *u);
void ui_icon(Ui *u, int icon, SDL_FRect r); /* a pack picture, as from item_icon(); centred, whole-number zoom */
#endif
