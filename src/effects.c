#include "effects.h"
#include "frame.h"

/* Counted from the first effect picture. */
enum { PIC_FALL = 6, PIC_HALL = 51, PIC_WALL, PIC_CRACK, PIC_RING, PIC_TORCH };

static void dot(Screen *s, int x, int y, int c)
{
    if (x >= 0 && y >= 0 && x < s->w && y < s->h) s->px[y * s->w + x] = (uint8_t)c;
}

/* A picture stored a line at a time: pixel (c, r), or CLEAR. */
static int pixel(const Image *im, int c, int r)
{
    int p = im->pixels[(size_t)r * im->w + c];
    return p == im->transparent ? CLEAR : p;
}

static int lines(const Image *im) { return im->h > 1 ? im->h : im->frames; }

static void picture(Screen *s, Game *g, int pic, int x, int y, int mirrored)
{
    const Image *im = game_image(g, g->art_effect + pic);
    for (int r = 0; im && r < lines(im); r++)
        for (int c = 0; c < im->w; c++) {
            int p = pixel(im, c, r);
            if (p != CLEAR) dot(s, mirrored ? x + im->w - 1 - c : x + c, y + r, p);
        }
}

/* CODE.2 27b6:20bf: the wall at the end of a passage cracks, a ring closes round the seal, and the wall slides apart. */
enum { CRACK_STEPS = 19, CRACK_STEP = 6, CRACK_WAIT = 54, SLIDE_STEPS = 49, SLIDE = 25, SEALS_WAIT = 108, SLIDE_AT = CRACK_STEPS * CRACK_STEP + CRACK_WAIT };

static void seals(Screen *s, Game *g, double t, int x, int y)
{
    int step = (int)(t / CRACK_STEP), tick = (int)t;
    picture(s, g, PIC_HALL, x - 4, y, 0);
    picture(s, g, PIC_HALL, x + 36, y, 1);
    int by = t < SLIDE_AT ? 0 : (int)((t - SLIDE_AT) * SLIDE_STEPS / SLIDE);
    const Image *wall = game_image(g, g->art_effect + PIC_WALL);
    for (int r = 0; wall && r < lines(wall); r++)
        for (int c = 0; c < wall->w; c++) {
            int at = c + (r & 1 ? by : -by), p = pixel(wall, c, r);
            if (at >= 0 && at < 48 && p != CLEAR) dot(s, x + 12 + at, y + 4 + r, p);
        }
    const Image *crack = game_image(g, g->art_effect + PIC_CRACK);
    for (int r = 0; crack && step < CRACK_STEPS && r < lines(crack); r++)
        for (int c = 0; c < crack->w; c++) { /* black at first; the four colours go out one by one */
            int p = pixel(crack, c, r);
            if (p >= 0xE8 && p <= 0xEB && p <= 0xEB - (step - 14)) dot(s, x + 8 + c, y + 60 + r, step < 7 ? 0 : p);
        }
    if (step >= CRACK_STEPS - 1) picture(s, g, PIC_RING, x + 8, y + 60, 0);
    /* One torch or the other flares up for a tick. */
    int beat = t < CRACK_STEPS * CRACK_STEP ? CRACK_STEP : 9;
    if (tick % beat == 0) {
        int right = (tick / beat * 7919 >> 3) & 1;
        picture(s, g, PIC_TORCH, x + (right ? 62 : 2), y + 3, right);
    }
}

/* CODE.2 1f74:2bda: sparks. Each has an age, 8 to 15 while it shows, and the gap to the next one along. */
enum { SPARKS = 96, FLASH = 48, FLASH_STEPS = 25, FLASH_STEP = 2 };

static void flash(Screen *s, Game *g, int kind, double t, int x, int y)
{
    static const struct { uint8_t shift, art; } look[3] = { { 0x60, 95 }, { 0x80, 94 }, { 0x30, 94 } }; /* DS:0666 */
    static const uint8_t frame[8] = { 1, 2, 3, 4, 3, 2, 1, 0 };
    const Image *im = game_image(g, look[kind].art);
    uint8_t age[SPARKS], gap[SPARKS];
    int step = (int)(t / FLASH_STEP), a = 5, b = 9;
    if (step >= FLASH_STEPS || !im) return;
    for (int i = 0; i < SPARKS; i++) {
        age[i] = (uint8_t)a;
        gap[i] = (uint8_t)b;
        a = (a + 5) & 15;
        b = (b + 7) & 15;
        if (!b) b = 7;
        for (int k = 0; k < step; k++) if (FLASH_STEPS - k >= 11 || age[i] > 6) age[i] = (age[i] + 1) & 15; /* no new ones towards the end */
    }
    for (int layer = 7; layer < 12; layer++)
        for (int i = 0, X = 7, Y = 0; i < SPARKS && Y <= FLASH - 9; i++) {
            if ((age[i] == layer || age[i] == 23 - layer) && age[i] < 7 + step && age[i] >= 8) {
                const uint8_t *p = im->pixels + (size_t)frame[age[i] - 8] * im->w * im->h;
                for (int k = 0; k < im->w * im->h; k++) {
                    int c = p[k];
                    if (c == im->transparent) continue;
                    if (c >= 0x60 && c < 0x70) c += look[kind].shift - 0x60;
                    dot(s, x + X + k % im->w, y + Y + k / im->w, c);
                }
            }
            X += gap[i];
            if (X >= FLASH - 16) { X -= FLASH - 16; Y += 2; }
        }
}

int effect_ticks(int effect)
{
    return effect == EFFECT_FALL ? 45 : effect == EFFECT_SEALS ? SLIDE_AT + SLIDE + SEALS_WAIT : effect >= EFFECT_SPHERE ? FLASH_STEPS * FLASH_STEP : 0;
}

int effect_framed(int effect, int *w, int *h)
{
    *w = effect == EFFECT_FALL ? 56 : 72; /* DS:0b88 */
    *h = effect == EFFECT_FALL ? 96 : 80;
    return effect < EFFECT_SPHERE;
}

/* CODE.2 27b6:39bb */
void effect_draw(Screen *s, Game *g, int effect, double t, int x, int y)
{
    int w, h;
    if (!effect_framed(effect, &w, &h)) { flash(s, g, effect - EFFECT_SPHERE, t, x, y); return; }
    frame_draw(s, g, x - 8, y - 8, w / 8 + 2, h / 8 + 2, 7);
    if (effect == EFFECT_FALL) picture(s, g, PIC_FALL + (int)(t / 5) % 3, x, y, 0); /* 27b6:3740 */
    else seals(s, g, t, x, y);
}
