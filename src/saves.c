#include "saves.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void saves_path(const char *dir, const Save *s, char *out, size_t n)
{
    if (s->kind == SAVE_AUTO || s->kind == SAVE_QUICK) snprintf(out, n, "%s%s.sav", dir, s->kind == SAVE_AUTO ? "auto" : "quick");
    else snprintf(out, n, "%ssave%02d.sav", dir, s->slot);
}

static int newer(const void *a, const void *b)
{
    const Save *p = a, *q = b;
    return p->info.when != q->info.when ? (p->info.when < q->info.when ? 1 : -1) : q->slot - p->slot;
}

int saves_list(const char *dir, const char *folder, int own, Save *out)
{
    char path[1300];
    int n = 0;
    for (int i = own ? 2 : 0; i < NAMED_MAX + 2; i++) {
        Save *s = &out[n];
        *s = (Save){ .kind = i == 0 ? SAVE_AUTO : i == 1 ? SAVE_QUICK : SAVE_NAMED, .slot = i - 2 };
        saves_path(dir, s, path, sizeof path);
        if (!world_peek(path, &s->info)) n++;
    }
    qsort(out, (size_t)n, sizeof *out, newer);
    OgSave *old = own ? NULL : malloc(OG_SLOTS * sizeof *old);
    if (!old) return n;
    int m = og_list(folder, old, OG_SLOTS);
    for (int i = 0; i < m; i++) {
        Save *s = &out[n++];
        *s = (Save){ .kind = SAVE_OLD, .slot = old[i].slot, .info = { .level = old[i].level, .face = old[i].face, .played = old[i].played } };
        snprintf(s->info.name, sizeof s->info.name, "%s", old[i].name[0] ? old[i].name : "(no name)");
        snprintf(s->info.hero, sizeof s->info.hero, "%s", old[i].hero);
    }
    free(old);
    return n;
}

int saves_free(const char *dir)
{
    for (int i = 0; i < NAMED_MAX; i++) {
        char path[1300];
        saves_path(dir, &(Save){ .kind = SAVE_NAMED, .slot = i }, path, sizeof path);
        FILE *f = fopen(path, "rb");
        if (!f) return i;
        fclose(f);
    }
    return -1;
}

int saves_named(const Save *s, int n, const char *name)
{
    for (int i = 0; i < n; i++) if (s[i].kind == SAVE_NAMED && !strcmp(s[i].info.name, name)) return i;
    return -1;
}
