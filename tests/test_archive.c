/* Usage: test_archive <game folder> [dump folder]
 * Checks that every archive entry decodes. Optionally dumps contact data. */
#include "../src/archive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    char path[1024];
    Archive r, t;
    int bad = 0, images = 0, other = 0;
    snprintf(path, sizeof path, "%s/RESOURCE", argv[1]);
    if (archive_open(&r, path)) { puts("cannot open RESOURCE"); return 1; }
    for (uint32_t i = 0; i < r.count; i++) {
        if (resource_type(&r, i) != RES_IMAGE) { other++; continue; }
        Image im;
        if (image_load(&r, i, &im)) { printf("image %u failed\n", i); bad++; continue; }
        images++;
        if (argc > 2) {
            snprintf(path, sizeof path, "%s/%04u_%d_%dx%d_%d.raw", argv[2], i, im.frames, im.w, im.h, im.transparent);
            FILE *f = fopen(path, "wb");
            if (!f) return 1;
            fwrite(im.pixels, 1, (size_t)im.frames * im.w * im.h, f);
            fclose(f);
        }
        image_free(&im);
    }
    snprintf(path, sizeof path, "%s/TEXT", argv[1]);
    if (archive_open(&t, path)) { puts("cannot open TEXT"); return 1; }
    int unprintable = 0;
    for (uint32_t i = 0; i < t.count; i++) {
        char *s = text_load(&t, i);
        if (!s) { bad++; continue; }
        for (char *c = s; *c; c++)
            if (((unsigned char)*c < 32 && *c != '\n' && *c != '\r') || (unsigned char)*c > 126) { unprintable++; break; }
        free(s);
    }
    printf("images ok %d, other resources %d, texts %u (%d with control codes), failures %d\n",
           images, other, t.count, unprintable, bad);
    archive_close(&r);
    archive_close(&t);
    return bad != 0;
}
