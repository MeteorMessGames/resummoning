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

/* ---- Pictures of what people do in conversations (action 29) ----
 * Each is told frame by frame as the original's program goes: put() what is in the frame, then shown() for how long. shown() is 1 for the
 * frame wanted, and the program stops there. Where the original did not wait at all, a frame takes AT_ONCE. */
enum { PUTS = 12, EVER = 1 << 28 };
#define AT_ONCE 0.5
typedef enum { PLAIN, MIRROR = 1, WAVE = 2, GHOST = 4, ONE = 8, SPLIT = 16 } How; /* WAVE: like smoke, ONE: only frame `phase` of the picture, SPLIT: every other line goes the other way */
typedef struct { int pic, x, y, how, phase, left, right, top; } Put;
typedef struct { double t, spent; int n, w; Put put[PUTS]; } Show;

static Put *put(Show *p, int pic, int y, int x) /* down, then across, as in the original */
{
    Put *q = &p->put[p->n < PUTS ? p->n++ : PUTS - 1];
    *q = (Put){ pic, x, y, PLAIN, 0, -8, p->w + 8, 0 };
    return q;
}

/* The same, but nothing of it shows outside `left` to `right`. */
static Put *slip(Show *p, int pic, int y, int x, int left, int right)
{
    Put *q = put(p, pic, y, x);
    q->left = left;
    q->right = right;
    return q;
}

static int shown(Show *p, double ticks)
{
    if (p->t < p->spent + ticks) return 1;
    p->spent += ticks;
    p->n = 0;
    return 0;
}

/* The original rolls dice here; these fall the same way every time. */
static int dice(uint32_t *seed) { *seed = *seed * 1103515245u + 12345u; return (int)(*seed >> 16) % 100; }

/* 27b6:3541: Chesschantra's ghost rises from her bones. */
static void ghost(Show *p)
{
    enum { BONES = 10, CAVE, SPIRIT };
    int top = 0x4B, x = 9;
    for (int i = 0; i < 100; i++) {
        if (i % 16 == 15) x ^= 1;
        if (top > 0) top--;
        put(p, CAVE, 0, 0);
        Put *q = put(p, SPIRIT, 0, x);
        q->how = GHOST;
        q->phase = i & 15;
        q->top = top;
        put(p, BONES, 0x32, 0);
        if (shown(p, AT_ONCE)) return;
    }
}

/* 27b6:304b: Dunstan's shackles are unlocked, and he can move his toes. */
static void prisoner(Show *p)
{
    enum { MAN = 13, HAND, KEY, FREE, SMILE, TOES, IN = 0x17 };
    uint32_t seed = 4;
    put(p, MAN, 0, 0);
    if (shown(p, 15)) return;
    for (int i = 0, turn = 0; i < 2 * (IN + 1) + 50; i++) {
        int out = i <= IN ? IN - i : i <= IN + 50 ? 0 : i - IN - 51;
        put(p, MAN, 0, 0);
        put(p, HAND, 0x31, 0x14);
        slip(p, KEY, 0x31 + turn, -out, 0, 0x18);
        if (shown(p, AT_ONCE)) return;
        if (i > IN && i <= IN + 50) { if (dice(&seed) < 25) turn ^= 1; if (i == IN + 50) turn = 0; }
    }
    put(p, MAN, 0, 0);
    if (shown(p, AT_ONCE)) return;
    put(p, MAN, 0, 0);
    put(p, FREE, 0x2C, 0);
    if (shown(p, 5)) return;
    for (int i = 0; i < 150; i++) {
        put(p, MAN, 0, 0);
        put(p, FREE, 0x2C, 0);
        put(p, SMILE, 5, 0xF);
        if (i / 5 % 2 && i <= 50) put(p, TOES, 0x5A, 8);
        if (shown(p, AT_ONCE)) return;
    }
}

/* 27b6:2848: two guards wind the gates of the Citadel open; the right one is quicker off the mark. */
static void gates(Show *p)
{
    enum { HALL = 28, BARS, WALL, WINCH, L = 0x28, R = 0x50 };
    for (int i = 0; i < 25; i++) {
        int left = i < 4 ? 0 : i - 4, right = i < 20 ? i : 20;
        put(p, HALL, 0, L);
        slip(p, BARS, 0, L - left, L, R);
        slip(p, BARS, 0, L + 16 + right, L, R)->how = MIRROR;
        put(p, WALL, 0, 0);
        put(p, WALL, 0, R)->how = MIRROR;
        put(p, WINCH + left % 3, 8, 0);
        put(p, WINCH + right % 3, 8, 0x58)->how = MIRROR;
        if (shown(p, i < 24 ? 5 : 5 + 36)) return;
    }
}

/* 27b6:27b4 and 25e2: the armourer heats his metal and pours it, twice. */
static void armourer(Show *p)
{
    enum { FIRE = 34, ARM = 37, TONGS, POUR, MOULD, LADLE = 42, TIPPED = 45, SMOKE = 48 };
    for (int i = 0, flame = 0; i < 100; i++) {
        int n = (i + 20) % 60, pour = n >= 30;
        n %= 30;
        flame = (flame + 1) % 3;
        put(p, ARM, 0, 0x30);
        put(p, MOULD + pour, 5, 0x44);
        put(p, FIRE + flame, 0, 0);
        if (!pour) {
            put(p, TONGS, 0x23, 0x27);
            Put *q = put(p, LADLE + n / 10, 0x1F, 0xE);
            q->how = WAVE;
            q->phase = n;
        } else {
            put(p, POUR, 0x15, 0x30);
            put(p, TIPPED + (n > 14 ? 2 : n / 10), 4, 0x33);
            if (n >= 20 && n < 23) put(p, SMOKE + n - 20, -1, 0x3E);
        }
        if (shown(p, 5)) return;
    }
}

/* 27b6:1a66: the halves of the Staff are brought together and mend. */
static void mend(Show *p)
{
    enum { DARK = 56, STAFF, HEAD, TWIST, WHOLE = 62, GLOW, BOLTS, BURST = 67, SPLINTER, CHIP, FAR = 0x60 };
    uint32_t seed = 1;
    int turned = 0;
    for (int i = 0; i < FAR + 1 + 90 + 30; i++) {
        int apart = i < FAR ? FAR - i : 0, n = i - FAR - 1, flash = n - 90;
        for (int k = 0; k < 6; k++) slip(p, DARK, 0, k * 29, 0, p->w);
        if (n < 89) {
            slip(p, BURST, 2, 0x4E + apart, 0, p->w)->how = turned ? MIRROR : PLAIN;
            if ((n < 0 ? apart : n) % 3 == 0) turned ^= 1;
        }
        slip(p, STAFF, 8, -apart, 0, p->w);
        if (n < 30) slip(p, SPLINTER, 0xB, 0x57 - apart, 0, p->w);
        slip(p, HEAD, 5, 0x5C + apart, 0, p->w);
        if (n < 30) slip(p, CHIP, 9, 0x5C + apart, 0, p->w);
        else put(p, flash >= 0 ? WHOLE : TWIST + n / 15 - 2, 0xA, 0x55);
        if (flash == 29) put(p, GLOW, 5, 0);
        else if (flash >= 0) put(p, BOLTS + dice(&seed) % 3, 0, 0);
        if (shown(p, flash == 29 ? 5 + 108 : flash >= 0 ? 5 : n == 89 ? 18 : AT_ONCE)) return;
    }
}

/* 27b6:1780: Rukn pours out of his bottle. */
static void djinn(Show *p)
{
    enum { DARK = 90, BOTTLE, BODY, ARM, SMOKE, PUFF, CLOUD, CURL, TAIL, BOTTLED = 0x18 };
    put(p, DARK, 0, 0);
    put(p, BOTTLE, BOTTLED, 0);
    if (shown(p, 54)) return;
    for (int i = 0; i < 80; i++) {
        Put *q[3] = { NULL, NULL, NULL };
        put(p, DARK, 0, 0);
        if (i < 15) q[0] = put(p, PUFF, 8, 0xD);
        else if (i < 30) q[0] = put(p, CLOUD, 2, 0xB);
        else if (i < 45) { q[0] = put(p, CURL, 6, 0x11); q[1] = put(p, TAIL, 6, 0x1B); }
        else { q[0] = put(p, ARM, 6, 18); q[1] = put(p, SMOKE, 6, 37); q[2] = put(p, BODY, 2, 53); }
        for (int k = 0; k < 3; k++) if (q[k]) { q[k]->how = WAVE; q[k]->phase = (k == 1 ? -i : i) & 7; }
        put(p, BOTTLE, BOTTLED, 0);
        if (shown(p, AT_ONCE)) return;
    }
}

/* 27b6:11ae: Honorah is given the antidote, and wakes. */
static void antidote(Show *p)
{
    enum { ASLEEP = 70, VIAL, SWALLOW = 74, THROAT, EYES, AWAKE = 123, SLID = 0x28, OUT = 0x48, SECOND = 18 };
    put(p, ASLEEP, 0, 0);
    if (shown(p, SECOND)) return;
    for (int x = OUT; x >= SLID; x--) {
        put(p, ASLEEP, 0, 0);
        slip(p, VIAL, 0x13, x, 0, p->w);
        if (shown(p, AT_ONCE)) return;
    }
    for (int i = 0; i < 5; i++) {
        put(p, ASLEEP, 0, 0);
        put(p, VIAL + (i < 3 ? i : 5 - i), 0x13, SLID);
        if (shown(p, SECOND)) return;
    }
    for (int x = SLID; x <= OUT; x++) {
        put(p, ASLEEP, 0, 0);
        slip(p, VIAL, 0x13, x, 0, p->w);
        if (shown(p, AT_ONCE)) return;
    }
    for (int i = 0; i < 3; i++) {
        put(p, ASLEEP, 0, 0);
        put(p, SWALLOW, 0x1E, 0x26);
        if (i == 1) put(p, THROAT, 0x28, 0x20);
        if (shown(p, SECOND)) return;
    }
    for (int open = 1; open <= 32; open *= 2) { /* she blinks, longer each time */
        put(p, ASLEEP, 0, 0);
        if (shown(p, 3)) return;
        put(p, ASLEEP, 0, 0);
        put(p, EYES, 0x11, 0x1B);
        if (shown(p, open)) return;
    }
    put(p, ASLEEP, 0, 0);
    put(p, AWAKE, 2, 4);
    shown(p, 72);
}

/* 27b6:06f9: Kern forges, and now and then wipes his brow. */
static void smith(Show *p)
{
    enum { FORGE = 99, STRIKE, WIPE = 102, ARM };
    for (int i = 0, wipe = 0, n = 0; ; i++) {
        put(p, FORGE, 0, 0);
        if (wipe) {
            put(p, WIPE, 0xC, 0);
            if (n) put(p, ARM, 0xA, 0x18);
            if (++n == 4) { wipe = n = 0; if (i > 50) { shown(p, 5); return; } }
        } else {
            put(p, STRIKE + n, 1, 0);
            if (++n == 2) { n = 0; wipe = i == 25 || i == 26 || i > 50; }
        }
        if (shown(p, 5)) return;
    }
}

/* 27b6:048f: Murchad sews a boot. */
static void cobbler(Show *p)
{
    enum { MAN = 104, HAND, THREAD, KNEE = 108, X = 0x18 };
    uint32_t seed = 9;
    for (int y = 0x17; y > 0xE; y--) {
        put(p, MAN, 0, 0);
        put(p, HAND, y, X);
        put(p, KNEE, 0x23, X);
        if (shown(p, AT_ONCE)) return;
    }
    for (int i = 0, pull = 0, y = 0, back = 0, arm = 0, over = 0; !over; i++) {
        put(p, MAN, 0, 0);
        if (pull) {
            put(p, HAND, y, X);
            put(p, KNEE, 0x23, X);
            if (y < 0x14) { y += back ? 1 : -2; back ^= 1; } else y--;
            if (y == 0xE) { pull = 0; over = i > 75; }
        } else {
            put(p, THREAD + arm, 0x21, X);
            arm ^= 1;
            if (dice(&seed) < 10) { pull = 1; y = 0x19; over = i > 75; }
        }
        if (shown(p, (pull ? AT_ONCE : 6 - dice(&seed) % 3) + (over ? 18 : 0))) return;
    }
}

/* 27b6:00e3: Padrake mends the blade: a drop falls, and it shines. */
static void blade(Show *p)
{
    enum { MAN = 109, LADLE, DROP, STAR, SPLASH = 117, GLOW };
    put(p, MAN, 0, 0);
    if (shown(p, 54)) return;
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 18; i++) {
            put(p, MAN, 0, 0);
            if (i < 9) {
                put(p, LADLE, 0x28, 0x24);
                if (i >= 3) put(p, DROP, 0x33 + (i - 3) * 3, 0x25);
            } else {
                int fade = i >= 14, big = fade ? 17 - i : i - 9; /* 0 to 4 and back */
                if (fade ? i < 17 : i > 10) put(p, GLOW + (fade ? big - 1 : big - 2), 0x16, 0xB);
                for (int k = 0; k <= big && k < 4; k++) {
                    Put *q = put(p, SPLASH, 0x3F, 0xF);
                    q->how = ONE;
                    q->phase = fade ? big - k : k;
                }
                slip(p, STAR + big, 0x3A, 0x1A, 0, p->w)->how = fade ? MIRROR : PLAIN;
            }
            if (shown(p, i < 3 ? 3 : i < 9 ? AT_ONCE : 1)) return;
        }
        put(p, MAN, 0, 0);
        if (shown(p, 54)) return;
    }
}

/* How far line r of smoke or molten metal is pushed aside. */
static int wave(int pic, int r, int u)
{
    enum { MOLTEN = 42, MOLTEN_END = 44, RUKN = 92 };
    if (pic >= MOLTEN && pic <= MOLTEN_END) return (u & 3) == 3 ? 0 : (u & 3) - 1;
    if (pic == RUKN && r < 0x17) u = 2; /* his head and chest are still, his middle nearly */
    else if (pic == RUKN && r < 0x28) { u = u / 2 + 2; if (u > 3) u = 7 - u; }
    return u < 2 ? 0 : u < 4 ? u - 1 : u < 6 ? 3 : 8 - u;
}

/* How far line r of a bent picture is pushed aside. */
static int sway(int how, int pic, int phase, int r)
{
    int u = (r + phase) & (how == GHOST ? 15 : 7);
    if (how == WAVE) return wave(pic, r, u);
    if (how != GHOST) return 0;
    return r < 30 ? (u < 3 ? -1 : u >= 8 && u < 11) : (u < 3 ? 0 : u < 8 ? u - 2 : u < 11 ? 6 : 16 - u) - 3; /* the head sways less */
}

static void put_draw(Screen *s, Game *g, const Put *q, int x, int y)
{
    const Image *im = game_image(g, g->art_effect + q->pic);
    int one = q->how == ONE && im;
    for (int r = 0; im && r < (one ? im->h : lines(im)); r++) {
        int by = sway(q->how, q->pic, q->phase, r);
        if (q->how == GHOST && r < q->top) continue;
        for (int c = 0; c < im->w; c++) {
            int p = pixel(im, c, one ? q->phase * im->h + r : r), at = q->x + by + (q->how == MIRROR ? im->w - 1 - c : c);
            if (p != CLEAR && at >= q->left && at < q->right) dot(s, x + at, y + q->y + r, p);
        }
    }
}

/* 27b6:3803: a ladder goes by under the hero's hands, three pictures of each. Every picture of hands is mirrored each time it comes round. */
static void climb(Show *p, int up, int hands)
{
    enum { LADDER, HANDS = 3, STEPS = 24 };
    for (int i = 0, at = 0; i < STEPS; i++, at = (at + (up ? 1 : 5)) % 3) {
        put(p, LADDER + at, 0, 0);
        if (hands) put(p, HANDS + at, 0x26, 0)->how = (i / 3 + (up && !at)) % 2 ? MIRROR : PLAIN;
        if (shown(p, 5)) return;
    }
}

static void down(Show *p) { climb(p, 0, 1); }
static void up(Show *p) { climb(p, 1, 1); }
static void down_unseen(Show *p) { climb(p, 0, 0); }
static void up_unseen(Show *p) { climb(p, 1, 0); }

/* DS:0b88, and the program for each. */
static const struct { uint8_t w, h; void (*play)(Show *); } acts[] = {
    [EFFECT_DOWN] = { 96, 64, down }, [EFFECT_UP] = { 96, 64, up }, [EFFECT_DOWN_UNSEEN] = { 96, 64, down_unseen }, [EFFECT_UP_UNSEEN] = { 96, 64, up_unseen },
    [EFFECT_FALL] = { 56, 96, NULL }, [EFFECT_GHOST] = { 80, 80, ghost }, [EFFECT_PRISONER] = { 48, 112, prisoner },
    [EFFECT_GATES] = { 120, 88, gates }, [EFFECT_ARMOURER] = { 104, 64, armourer }, [EFFECT_SEALS] = { 72, 80, NULL },
    [EFFECT_MEND] = { 152, 32, mend },
    [EFFECT_DJINN] = { 96, 80, djinn }, [EFFECT_ANTIDOTE] = { 72, 64, antidote }, [EFFECT_SMITH] = { 72, 80, smith },
    [EFFECT_COBBLER] = { 72, 88, cobbler }, [EFFECT_BLADE] = { 72, 80, blade },
};
enum { ACTS = sizeof acts / sizeof acts[0] };

int effect_known(int effect) { return effect > 0 && effect < ACTS && acts[effect].w; }

int effect_ticks(int effect)
{
    if (effect == EFFECT_FALL) return 45;
    if (effect == EFFECT_SEALS) return SLIDE_AT + SLIDE + SEALS_WAIT;
    if (effect >= EFFECT_SPHERE) return FLASH_STEPS * FLASH_STEP;
    if (!effect_known(effect)) return 0;
    Show p = { EVER, 0, 0, acts[effect].w, { { 0 } } };
    acts[effect].play(&p);
    return (int)p.spent;
}

int effect_framed(int effect, int *w, int *h)
{
    *w = effect_known(effect) ? acts[effect].w : 72;
    *h = effect_known(effect) ? acts[effect].h : 80;
    return effect < EFFECT_SPHERE;
}

/* CODE.2 27b6:39bb */
void effect_draw(Screen *s, Game *g, int effect, double t, int x, int y)
{
    int w, h;
    if (!effect_framed(effect, &w, &h)) { flash(s, g, effect - EFFECT_SPHERE, t, x, y); return; }
    if (!effect_known(effect)) return;
    frame_draw(s, g, x - 8, y - 8, w / 8 + 2, h / 8 + 2, 7);
    if (effect == EFFECT_FALL) picture(s, g, PIC_FALL + (int)(t / 5) % 3, x, y, 0); /* 27b6:3740 */
    else if (effect == EFFECT_SEALS) seals(s, g, t, x, y);
    else {
        Show p = { t, 0, 0, w, { { 0 } } };
        acts[effect].play(&p);
        for (int i = 0; i < p.n; i++) put_draw(s, g, &p.put[i], x, y);
    }
}

/* The seals, as seals() draws them. The crack goes out in four frames; half the wall's lines slide left and half right. */
static int seals_list(const Game *g, double t, EffectPut out[EFFECT_PUTS])
{
    int step = (int)(t / CRACK_STEP), tick = (int)t, n = 0, w = acts[EFFECT_SEALS].w, e = g->art_effect;
    out[n++] = (EffectPut){ .id = e + PIC_HALL, .x = -4, .right = w };
    out[n++] = (EffectPut){ .id = e + PIC_HALL, .x = 36, .mirror = 1, .right = w };
    out[n++] = (EffectPut){ .id = e + PIC_WALL, .x = 12, .y = 4, .left = 12, .right = 60, .how = SPLIT, .phase = t < SLIDE_AT ? 0 : (int)((t - SLIDE_AT) * SLIDE_STEPS / SLIDE) };
    if (step < CRACK_STEPS - 1) out[n++] = (EffectPut){ .id = e + PIC_CRACK, .frame = step < 15 ? 0 : step - 14, .x = 8, .y = 60, .right = w, .dark = step < 7 };
    else out[n++] = (EffectPut){ .id = e + PIC_RING, .x = 8, .y = 60, .right = w };
    int beat = t < CRACK_STEPS * CRACK_STEP ? CRACK_STEP : 9;
    if (tick % beat == 0) {
        int right = (tick / beat * 7919 >> 3) & 1;
        out[n++] = (EffectPut){ .id = e + PIC_TORCH, .x = right ? 62 : 2, .y = 3, .mirror = right, .right = w };
    }
    return n;
}

int effect_bent(const EffectPut *p) { return p->how == WAVE || p->how == GHOST || p->how == SPLIT; }

int effect_bend(const EffectPut *p, int line, int *smooth)
{
    *smooth = p->how == WAVE || p->how == GHOST;
    return p->how == SPLIT ? (line & 1 ? p->phase : -p->phase) : sway(p->how, p->pic, p->phase, line);
}

int effect_list(const Game *g, int effect, double t, EffectPut out[EFFECT_PUTS])
{
    if (!effect_known(effect)) return 0;
    if (effect == EFFECT_SEALS) return seals_list(g, t, out);
    int w = acts[effect].w;
    if (effect == EFFECT_FALL) {
        out[0] = (EffectPut){ .id = g->art_effect + PIC_FALL + (int)(t / 5) % 3, .right = w };
        return 1;
    }
    Show p = { t, 0, 0, w, { { 0 } } };
    acts[effect].play(&p);
    for (int i = 0; i < p.n; i++) {
        const Put *q = &p.put[i];
        out[i] = (EffectPut){ .id = g->art_effect + q->pic, .frame = q->how == ONE ? q->phase : 0, .x = q->x, .y = q->y, .mirror = q->how == MIRROR, .left = q->left, .right = q->right,
                              .top = q->top, .pic = q->pic, .how = q->how, .phase = q->phase };
    }
    return p.n;
}
