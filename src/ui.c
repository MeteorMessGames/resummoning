#include "ui.h"
#include "world.h"
#include <string.h>

int ui_open(Ui *u, SDL_Renderer *ren, Game *g)
{
    memset(u, 0, sizeof *u);
    u->ren = ren;
    u->game = g;
    u->scale = 1;
    return 0;
}

void ui_close(Ui *u)
{
    for (int i = 0; i < 256; i++) if (u->icon[i]) SDL_DestroyTexture(u->icon[i]);
    memset(u, 0, sizeof *u);
}

void ui_icon(Ui *u, int icon, SDL_FRect r)
{
    if (icon < 0 || icon > 255) return;
    const Image *im = game_image(u->game, u->game->art_icon + icon);
    if (!im) return;
    if (!u->icon[icon]) {
        SDL_Texture *t = SDL_CreateTexture(u->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, im->w, im->h);
        uint32_t *px = SDL_malloc((size_t)im->w * im->h * 4);
        if (!t || !px) { if (t) SDL_DestroyTexture(t); SDL_free(px); return; }
        for (int i = 0; i < im->w * im->h; i++) {
            const uint8_t *p = u->game->palette + im->pixels[i] * 3;
            px[i] = im->pixels[i] == im->transparent ? 0 : 0xFF000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
        }
        SDL_UpdateTexture(t, NULL, px, im->w * 4);
        SDL_free(px);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        u->icon[icon] = t;
    }
    float k = SDL_floorf((r.w < r.h ? r.w : r.h) / (im->w > im->h ? im->w : im->h));
    if (k < 1) k = 1;
    SDL_FRect to = { SDL_floorf(r.x + (r.w - im->w * k) / 2), SDL_floorf(r.y + (r.h - im->h * k) / 2), im->w * k, im->h * k };
    SDL_RenderCopyF(u->ren, u->icon[icon], NULL, &to);
}
