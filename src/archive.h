/* Readers for the original game's data files. Formats: docs/formats.md */
#ifndef ARCHIVE_H
#define ARCHIVE_H
#include <stddef.h>
#include <stdint.h>

/* RESOURCE, TEXT: u32 count, u32 offsets[count], then the entries. */
typedef struct {
    uint8_t *data;
    size_t size;
    uint32_t count;
} Archive;

int archive_open(Archive *a, const char *path);
void archive_close(Archive *a);
const uint8_t *archive_entry(const Archive *a, uint32_t i, size_t *len);

enum { RES_IMAGE = 1, RES_FONT = 2, RES_TYPE3 = 3 };

/* One image entry: `frames` 8-bit pictures of w*h pixels, stored in order. */
typedef struct {
    int frames, w, h;
    int transparent; /* colour index, or -1 when opaque */
    uint8_t *pixels;
} Image;

int resource_type(const Archive *a, uint32_t i);
int image_load(const Archive *a, uint32_t i, Image *out);
void image_free(Image *im);
/* A font is a picture with a frame for each of 128 characters, and their widths. */
int font_load(const Archive *a, uint32_t i, Image *out, uint8_t width[128]);

/* Decoded, NUL-terminated message; caller frees. NULL if out of range. */
char *text_load(const Archive *a, uint32_t i);

#endif
