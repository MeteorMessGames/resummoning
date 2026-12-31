#include "ui.h"
#include "world.h"
#include "font.h"
#include <string.h>

int ui_open(Ui *u, SDL_Renderer *ren, Game *g)
{
    memset(u, 0, sizeof *u);
    u->ren = ren;
    u->game = g;
    u->scale = 1;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, FONT_W, FONT_ROWS, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return -1;
    for (int y = 0; y < FONT_ROWS; y++) {
        uint32_t *p = (uint32_t *)((char *)s->pixels + y * s->pitch);
        for (int x = 0; x < FONT_W; x++) {
            char c = font_px[y][x];
            p[x] = (uint32_t)(c <= '9' ? c - '0' : c - 'a' + 10) * 17u << 24 | 0xFFFFFF;
        }
    }
    u->font = SDL_CreateTextureFromSurface(ren, s);
    SDL_FreeSurface(s);
    if (!u->font) return -1;
    SDL_SetTextureScaleMode(u->font, SDL_ScaleModeLinear);
    SDL_SetTextureBlendMode(u->font, SDL_BLENDMODE_BLEND);
    return 0;
}

void ui_close(Ui *u)
{
    if (u->font) SDL_DestroyTexture(u->font);
    for (int i = 0; i < 256; i++) if (u->icon[i]) SDL_DestroyTexture(u->icon[i]);
    memset(u, 0, sizeof *u);
}

static int glyph(char c) { return c >= 32 && c < 127 ? c - 32 : '?' - 32; }

static float width_n(const Ui *u, const char *s, size_t n, float size)
{
    float w = 0;
    for (size_t i = 0; i < n; i++) w += font_at[glyph(s[i])].w;
    return w * size * u->scale / FONT_H;
}

float ui_width(const Ui *u, const char *s, float size) { return width_n(u, s, strlen(s), size); }

static void text_n(Ui *u, float x, float y, float size, SDL_Color c, const char *s, size_t n)
{
    float k = size * u->scale / FONT_H;
    SDL_SetTextureColorMod(u->font, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(u->font, c.a);
    for (size_t i = 0; i < n; i++) {
        int g = glyph(s[i]);
        SDL_Rect from = { font_at[g].x, font_at[g].y, font_at[g].w + 2, FONT_H };
        SDL_FRect to = { x, y, (font_at[g].w + 2) * k, FONT_H * k };
        SDL_RenderCopyF(u->ren, u->font, &from, &to);
        x += font_at[g].w * k;
    }
}

void ui_text(Ui *u, float x, float y, float size, SDL_Color c, const char *s) { text_n(u, x, y, size, c, s, strlen(s)); }

float ui_wrap(Ui *u, float x, float y, float width, float size, SDL_Color c, const char *s, int draw)
{
    float line = size * u->scale * 1.1f, h = 0;
    while (*s) {
        size_t n = 0, cut = 0;
        while (s[n] && s[n] != '\n') {
            if (s[n] == ' ') cut = n;
            if (width_n(u, s, n + 1, size) > width) break;
            n++;
        }
        if (s[n] && s[n] != '\n' && cut) n = cut;
        if (!n && *s != '\n') n = 1;
        if (draw) text_n(u, x, y + h, size, c, s, n);
        h += line;
        s += n;
        if (*s == ' ' || *s == '\n') s++;
    }
    return h;
}

void ui_box(Ui *u, SDL_FRect r, SDL_Color fill, SDL_Color edge)
{
    SDL_SetRenderDrawBlendMode(u->ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(u->ren, fill.r, fill.g, fill.b, fill.a);
    SDL_RenderFillRectF(u->ren, &r);
    SDL_SetRenderDrawColor(u->ren, edge.r, edge.g, edge.b, edge.a);
    int t = u->scale >= 1.5f ? 2 : 1;
    for (int i = 0; i < t; i++) {
        SDL_FRect q = { r.x + i, r.y + i, r.w - 2 * i, r.h - 2 * i };
        SDL_RenderDrawRectF(u->ren, &q);
    }
}

void ui_icon(Ui *u, int type, SDL_FRect r)
{
    if (type < 0 || type > 255) return;
    const Image *im = game_image(u->game, u->game->art_icon + object_info(u->game, type)[OB_ICON]);
    if (!im) return;
    if (!u->icon[type]) {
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
        u->icon[type] = t;
    }
    float k = SDL_floorf((r.w < r.h ? r.w : r.h) / (im->w > im->h ? im->w : im->h));
    if (k < 1) k = 1;
    SDL_FRect to = { SDL_floorf(r.x + (r.w - im->w * k) / 2), SDL_floorf(r.y + (r.h - im->h * k) / 2), im->w * k, im->h * k };
    SDL_RenderCopyF(u->ren, u->icon[type], NULL, &to);
}
