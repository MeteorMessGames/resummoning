#include "archive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return rd16(p) | rd16(p + 2) << 16; }

int archive_open(Archive *a, const char *path)
{
    memset(a, 0, sizeof *a);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    long n = -1;
    if (fseek(f, 0, SEEK_END) == 0) n = ftell(f);
    if (n < 4 || fseek(f, 0, SEEK_SET) != 0 || !(a->data = malloc((size_t)n)) ||
        fread(a->data, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        archive_close(a);
        return -1;
    }
    fclose(f);
    a->size = (size_t)n;
    a->count = rd32(a->data);
    if (a->count > (a->size - 4) / 4) { archive_close(a); return -1; }
    uint32_t prev = 4 + 4 * a->count;
    for (uint32_t i = 0; i < a->count; i++) {
        uint32_t o = rd32(a->data + 4 + 4 * i);
        if (o < prev || o > a->size) { archive_close(a); return -1; }
        prev = o;
    }
    return 0;
}

void archive_close(Archive *a)
{
    free(a->data);
    memset(a, 0, sizeof *a);
}

const uint8_t *archive_entry(const Archive *a, uint32_t i, size_t *len)
{
    if (i >= a->count) return NULL;
    uint32_t o = rd32(a->data + 4 + 4 * i);
    size_t end = i + 1 < a->count ? rd32(a->data + 8 + 4 * i) : a->size;
    *len = end - o;
    return a->data + o;
}

/* CODE.2 1b78:2c6b - LZSS, 4 KB window filled with 0xFE, start 0xFEE. */
static int unlzss(const uint8_t *s, size_t n, uint8_t *d, size_t want)
{
    uint8_t win[4096];
    memset(win, 0xFE, sizeof win);
    unsigned pos = 0xFEE, flags = 0;
    size_t in = 0, out = 0;
    while (out < want) {
        flags >>= 1;
        if (!(flags & 0x100)) {
            if (in >= n) return -1;
            flags = s[in++] | 0xFF00u;
        }
        if (flags & 1) {
            if (in >= n) return -1;
            win[pos] = d[out++] = s[in++];
            pos = (pos + 1) & 0xFFF;
        } else {
            if (in + 2 > n) return -1;
            unsigned from = s[in] | (s[in + 1] & 0xF0u) << 4;
            unsigned len = (s[in + 1] & 0x0Fu) + 3;
            in += 2;
            for (unsigned k = 0; k < len && out < want; k++) {
                win[pos] = d[out++] = win[(from + k) & 0xFFF];
                pos = (pos + 1) & 0xFFF;
            }
        }
    }
    return 0;
}

/* CODE.2 1b78:22bb - PackBits-style runs, continuing across frames. */
static int unrle(const uint8_t *s, size_t n, uint8_t *d, size_t want)
{
    size_t in = 0, out = 0;
    while (out < want) {
        if (in >= n) return -1;
        int c = (int8_t)s[in++];
        size_t len = (size_t)(c < 0 ? -c : c) + 1;
        size_t take = len < want - out ? len : want - out;
        if (c >= 0) {
            if (in + take > n) return -1;
            memcpy(d + out, s + in, take);
            in += len;
        } else {
            if (in >= n) return -1;
            memset(d + out, s[in++], take);
        }
        out += take;
    }
    return 0;
}

int resource_type(const Archive *a, uint32_t i)
{
    size_t n;
    const uint8_t *p = archive_entry(a, i, &n);
    return p && n >= 5 && p[0] == 'E' && p[1] == 'H' ? p[2] : -1;
}

/* p + 5: seven bytes that describe the picture, then its pixels. */
static int unpack(const uint8_t *p, size_t n, Image *im)
{
    im->frames = (int)rd16(p + 5);
    im->h = p[7];
    im->w = p[8] * 8;
    im->transparent = p[9] == 0xFF ? -1 : p[9];
    size_t want = (size_t)im->frames * im->w * im->h;
    if (!want || !(im->pixels = malloc(want))) return -1;
    int r = -1;
    p += 12;
    n -= 12;
    switch (p[-2]) {
    case 0: if (n >= want) { memcpy(im->pixels, p, want); r = 0; } break;
    case 1: r = unrle(p, n, im->pixels, want); break;
    case 3: r = unlzss(p, n, im->pixels, want); break;
    }
    if (r) image_free(im);
    return r;
}

int image_load(const Archive *a, uint32_t i, Image *im)
{
    memset(im, 0, sizeof *im);
    size_t n;
    const uint8_t *p = archive_entry(a, i, &n);
    if (resource_type(a, i) != RES_IMAGE || rd16(p + 3) != 7 || n < 12) return -1;
    return unpack(p, n, im);
}

int font_load(const Archive *a, uint32_t i, Image *im, uint8_t width[128])
{
    memset(im, 0, sizeof *im);
    size_t n;
    const uint8_t *p = archive_entry(a, i, &n);
    if (resource_type(a, i) != RES_FONT || rd16(p + 3) != 0x87 || n < 5 + 0x87) return -1;
    memcpy(width, p + 5, 128);
    int r = unpack(p + 128, n - 128, im);
    return r || im->frames != 128 ? -1 : 0;
}

void image_free(Image *im)
{
    free(im->pixels);
    memset(im, 0, sizeof *im);
}

char *text_load(const Archive *a, uint32_t i)
{
    size_t n;
    const uint8_t *p = archive_entry(a, i, &n);
    char *s = p ? malloc(n + 1) : NULL;
    if (!s) return NULL;
    size_t k = 0;
    while (k < n && p[k]) { s[k] = (char)(p[k] ^ 0xDA); k++; }
    s[k] = 0;
    return s;
}
