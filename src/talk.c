#include "rules.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The script language: docs/formats.md. CODE.2 0048:8ccc tests rules, 0048:8f13 does what they say. */
enum { S_END = -1, S_IF = -2, S_DO = -3, S_STOP = -4 };
enum { IF_FIRST = 4, IF_START, IF_WORD, IF_NEVER, IF_HAS, IF_MORE, IF_SAME, IF_LESS, IF_DEAD, IF_HEALTHY, IF_COINS, IF_EMPTY, IF_WORN, IF_ALWAYS };
enum { DO_SAY = 18, DO_TOPIC, DO_TAKE, DO_END, DO_SET, DO_COUNT, DO_GIVE, DO_VANISH, DO_HEAL, DO_CLEAR, DO_PRINTER, DO_EFFECT, DO_PROVOKE,
       DO_SCRIPT, DO_NOTHING, DO_ENDING, DO_QUIT, DO_SAVE, DO_LOAD, DO_DELETE, DO_POSE, DO_SAY_AS, DO_GOTO, DO_GIVE_BAG, DO_SEND_HOME,
       DO_SIGNS, DO_FACE, DO_ASK_QUIT, DO_RENAME, DO_LAST };
enum { NAME = 20, COIN = 9, NO_ITEM = 0xFF, SINGLE_SIGN = 200, CITADEL = 6, CRYSTAL_BALL = 0x31, BOTTLE = 215, WISHED = 19 };
static const uint8_t args[DO_LAST - DO_SAY] = { 1, 1, 1, 0, 2, 1, 1, 0, 0, 0, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 2, 1, 6, 0, 1, 1, 0, 0 };

static int s16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* Word i of a script; past its end there is only the end mark. */
static int code(const World *w, int script, int i)
{
    const Game *g = w->game;
    if (script < 0 || script >= s16(g->talks) || i < 0) return S_END;
    size_t at = (size_t)u32(g->talks + 4 + 4 * script) + NAME;
    if (at + 2 > g->talks_len || i >= s16(g->talks + at) / 2) return S_END;
    at += 2 + 2 * (size_t)i;
    return at + 2 <= g->talks_len ? s16(g->talks + at) : S_END;
}

/* ---- Words ---- */

static int words(const World *w) { return s16(w->game->words) - 1; } /* the last is only a mark */

int talk_topic(const World *w, char out[WORD_LEN], int k)
{
    const Game *g = w->game;
    out[0] = 0;
    if (k < 0 || k >= words(w)) return 0;
    size_t at = (size_t)(s16(g->words + 2 + 2 * k) & 0xFFFF), n = 0;
    while (at + n < g->words_len && g->words[at + n] && n < WORD_LEN - 1) { out[n] = (char)g->words[at + n]; n++; }
    out[n] = 0;
    return 1;
}

/* CODE.2 0048:645f */
static void four(const char *s, char out[4])
{
    memset(out, 0, 4);
    for (int i = 0; i < 4 && s[i] && s[i] != ' ' && !ispunct((unsigned char)s[i]); i++) out[i] = (char)tolower((unsigned char)s[i]);
}

int talk_keyword(const World *w, const char *s)
{
    char want[4], have[4], word[WORD_LEN];
    four(s, want);
    if (!want[0]) return -1;
    for (int k = 0; talk_topic(w, word, k); k++) {
        four(word, have);
        if (!memcmp(want, have, 4)) return k;
    }
    return -1;
}

/* CODE.2 0048:8c76 */
static void drop_topic(Talk *t, int k)
{
    for (int i = 0; i < TOPICS; i++) if (t->topic[i] == k) t->topic[i] = -1;
}

static void add_topic(Talk *t, int k)
{
    drop_topic(t, k);
    for (int i = 0; i < TOPICS; i++) if (t->topic[i] < 0) { t->topic[i] = (int16_t)k; return; }
}

/* ---- Belongings ---- */

static int count_type(const World *w, int item, int type)
{
    int n = 0;
    for (; item >= 0; item = w->item[item].next) n += (w->item[item].type == type) + count_type(w, w->item[item].inside, type);
    return n;
}

static int carried(const World *w, int type)
{
    int n = 0;
    for (int i = 0; i < PACK_MAX; i++) if (w->pack[i] >= 0) n += count_type(w, w->pack[i], type);
    return n;
}

static int take_from(World *w, int16_t *list, int type)
{
    for (; *list >= 0; list = &w->item[*list].next) {
        int it = *list;
        if (w->item[it].type == type) { *list = w->item[it].next; rules_free_item(w, it); return 1; }
        if (take_from(w, &w->item[it].inside, type)) return 1;
    }
    return 0;
}

/* CODE.2 1f74:4978 */
static void take_type(World *w, int type)
{
    for (int i = 0; i < PACK_MAX; i++) if (w->pack[i] >= 0 && take_from(w, &w->pack[i], type)) return;
}

/* CODE.2 0048:8ed3: to a shelf, or the floor by the hero */
static void hand_over(World *w, int item)
{
    if (item < 0) return;
    int slot = rules_free_slot(w);
    if (slot >= 0) w->pack[slot] = (int16_t)item;
    else rules_put_item(w, w->no, w->row, w->col, item);
}

/* The original's own numbers for the figure. Scripts only ask about head, feet and body. */
static int in_slot(const World *w, int n)
{
    return w->pack[n == 0x14 ? SLOT_HEAD : n == 0x18 ? SLOT_FEET : n == 0x1A ? SLOT_BODY : n == 0x16 ? SLOT_RIGHT : SLOT_LEFT];
}

/* ---- Rules ---- */

static int skip_to(const World *w, int script, int i, int mark)
{
    while (code(w, script, i) != mark && code(w, script, i) != S_END) i++;
    return i;
}

/* Where the next rule starts, or -1. A rule is: S_IF, test, numbers, S_STOP, S_DO, actions, S_STOP. */
static int next_rule(const World *w, int script, int i)
{
    i = skip_to(w, script, i + 1, S_IF);
    return code(w, script, i) == S_IF ? i : -1;
}

static int holds(const World *w, int i)
{
    const Talk *t = &w->talk;
    const Story *s = &w->story;
    int test = code(w, t->script, i), a = code(w, t->script, i + 1), b = code(w, t->script, i + 2);
    int var = a >= 0 && a < STORY_VARS ? s->var[a] : 0;
    switch (test) {
    case IF_FIRST: return !t->met && t->start;
    case IF_START: return t->start;
    case IF_WORD:
        for (i++; code(w, t->script, i) >= 0; i++) if (t->word >= 0 && code(w, t->script, i) == t->word) return 1;
        return 0;
    case IF_HAS:
        for (i++; code(w, t->script, i) >= 0; i++) if (!carried(w, code(w, t->script, i))) return 0;
        return 1;
    case IF_MORE: return var > b;
    case IF_SAME: return var == b;
    case IF_LESS: return var < b;
    case IF_DEAD: return a >= 0 && a < STORY_KINDS && (s->npc[a] & NPC_DEAD);
    case IF_HEALTHY: return w->magic.health >= w->magic.health_max;
    case IF_COINS: return carried(w, COIN) >= a;
    case IF_EMPTY: return in_slot(w, a) < 0;
    case IF_WORN: return in_slot(w, a) >= 0 && w->item[in_slot(w, a)].type == b;
    case IF_ALWAYS: return 1;
    }
    return 0;
}

static void line(World *w, int show, int text, int face)
{
    Talk *t = &w->talk;
    char *s = text_load(&w->game->text, (uint32_t)text);
    const char *p = s ? s : "";
    t->show = (uint8_t)show;
    t->face = (int16_t)face;
    t->special = show == TALK_SAY && *p == '!';
    if (t->special) { p++; t->person = CRYSTAL_BALL; }
    size_t n = 0;
    for (; *p && n + HERO_NAME < sizeof t->text; p++) {
        if (*p == '@') n += (size_t)snprintf(t->text + n, sizeof t->text - n, "%s", w->story.name);
        else t->text[n++] = *p;
    }
    t->text[n] = 0;
    free(s);
}

/* Looks for a rule to follow, after passing over the first `from`. 1 if there is one. */
static int choose(World *w, int from)
{
    Talk *t = &w->talk;
    int i = code(w, t->script, 0) == S_IF ? 0 : -1;
    for (; from > 0 && i >= 0; from--) i = next_rule(w, t->script, i);
    while (i >= 0 && code(w, t->script, i + 1) != IF_NEVER && !holds(w, i + 1)) i = next_rule(w, t->script, i);
    t->at = -1;
    if (i < 0 || code(w, t->script, i + 1) == IF_NEVER) return 0;
    t->at = (int16_t)(skip_to(w, t->script, i, S_DO) + 1);
    if (code(w, t->script, i + 1) != IF_WORD) return 1;
    for (int k = i + 2; code(w, t->script, k) >= 0; k++) drop_topic(t, code(w, t->script, k));
    line(w, TALK_HERO, (int)w->game->text.count - 2 - t->word, -1);
    if (!t->text[0]) t->show = TALK_NONE; /* the hero does not always put it into words */
    return 1;
}

static int face_of(const World *w, int id)
{
    int face = w->story.face[id] ? w->story.face[id] : creature_info(w, id)[1];
    return w->story.made && face == w->story.portrait ? w->story.twin : face; /* CODE.2 0048:92a1 */
}

/* One action. 1 if it opened a window. */
static int act(World *w)
{
    Talk *t = &w->talk;
    Story *s = &w->story;
    int i = t->at, what = code(w, t->script, i), a = code(w, t->script, i + 1), b = code(w, t->script, i + 2);
    int var = a >= 0 && a < STORY_VARS;
    Creature *c = t->who >= 0 ? &w->fight.c[t->who] : NULL;
    if (what < DO_SAY || what >= DO_LAST) { t->at = -1; return 0; }
    t->at = (int16_t)(i + 1 + args[what - DO_SAY]);
    switch (what) {
    case DO_SAY: line(w, TALK_SAY, w->game->talk_text + a, t->person); return 1;
    case DO_SAY_AS: line(w, a ? TALK_AS : TALK_HERO, w->game->talk_text + b, a ? a : -1); return 1;
    case DO_SIGNS: {
        uint8_t sign[SPELL_LEN];
        t->show = TALK_SIGNS;
        t->spell = (int16_t)a;
        for (int n = talk_signs(w, sign); n > 0; n--) if (sign[n - 1] < HANDS) w->magic.hands[sign[n - 1]] = 1;
        return 1;
    }
    case DO_TOPIC: add_topic(t, a); break;
    case DO_CLEAR: memset(t->topic, -1, sizeof t->topic); break;
    case DO_TAKE: take_type(w, a); break;
    case DO_GIVE: hand_over(w, rules_new_item(w, a)); break;
    case DO_GIVE_BAG: {
        int bag = rules_new_item(w, a);
        for (int k = 5; k > 0 && bag >= 0; k--) { /* the first given is the first inside */
            int type = code(w, t->script, i + 1 + k), it = type == NO_ITEM ? -1 : rules_new_item(w, type);
            if (it < 0) continue;
            w->item[it].next = w->item[bag].inside;
            w->item[bag].inside = (int16_t)it;
        }
        hand_over(w, bag);
        break;
    }
    case DO_SET: if (var) s->var[a] = (uint8_t)b; break;
    case DO_COUNT: if (var) s->var[a]++; break;
    case DO_HEAL:
        w->fight.poisoned = 0;
        w->magic.health = w->magic.health_max;
        break;
    case DO_VANISH: if (c) creature_vanish(w, c); break;
    case DO_PROVOKE: if (c) creature_provoke(w, c); break;
    case DO_POSE: if (c) c->frame = (uint8_t)a; break;
    case DO_FACE: s->face[t->id] = (uint8_t)a; t->person = (int16_t)a; break;
    case DO_SCRIPT: rules_script(w, a); break;
    case DO_EFFECT:
        if (effect_known(a + 1)) { w->effect = a + 1; w->effect_who = c ? t->who + 1 : -1; }
        if (a == CITADEL) t->leave = CITADEL;
        break;
    case DO_SEND_HOME: t->leave = 1; break;
    case DO_ENDING: w->ending = ENDING_LAST; t->over = 1; t->at = -1; break; /* CODE.2 1f74:6929, which never comes back */
    case DO_END: t->over = 1; t->at = -1; break;
    case DO_GOTO: choose(w, a); return t->show != TALK_NONE;
    default: break; /* the rest are the disk menu's */
    }
    return 0;
}

static void begin(World *w, int id, int who)
{
    Talk *t = &w->talk;
    int16_t next[4], count = t->next_count;
    memcpy(next, t->next, sizeof next);
    memset(t, 0, sizeof *t);
    memcpy(t->next, next, sizeof next);
    t->next_count = count;
    memset(t->topic, -1, sizeof t->topic);
    t->id = (int16_t)id;
    t->who = (int16_t)who;
    t->script = creature_info(w, id)[0];
    t->person = (int16_t)face_of(w, id);
    t->met = w->story.npc[id] & NPC_MET;
    t->start = 1;
    t->word = NO_WORD;
    choose(w, 0);
    if (!t->show) talk_next(w);
}

/* CODE.2 0048:92a1 */
static void finish(World *w)
{
    Talk *t = &w->talk;
    int leave = t->leave;
    w->story.npc[t->id] |= NPC_MET;
    t->show = TALK_NONE;
    t->leave = 0;
    if (t->id == TALK_RUKN && w->story.var[WISHED]) take_type(w, BOTTLE); /* CODE.2 1f74:1acd: once he has granted the wish */
    const uint8_t *home = w->story.home;
    if (leave == CITADEL && w->count > 0x25) rules_travel(w, 0x25, 0x3D, 0x1E);
    else if (leave == 1 && home[1] && home[0] < w->count) rules_travel(w, home[0], home[1], home[2]);
    if (!t->next_count) return;
    int id = t->next[0];
    memmove(t->next, t->next + 1, sizeof t->next - sizeof t->next[0]);
    t->next_count--;
    begin(w, id, -1);
}

void talk_next(World *w)
{
    Talk *t = &w->talk;
    t->show = TALK_NONE;
    for (int guard = 0; t->at >= 0 && guard < 500; guard++) if (act(w)) return;
    t->start = 0;
    if (t->over) finish(w);
    else t->show = TALK_ASK;
}

int talk_word(World *w, int keyword)
{
    Talk *t = &w->talk;
    if (t->show != TALK_ASK) return 0;
    t->word = (int16_t)keyword;
    t->show = TALK_NONE;
    if (!choose(w, 0)) { t->show = TALK_ASK; return 0; }
    if (!t->show) talk_next(w);
    return 1;
}

void talk_stop(World *w, int all)
{
    Talk *t = &w->talk;
    if (!t->show) return;
    for (int guard = 0; all && t->at >= 0 && guard < 500; guard++) act(w);
    finish(w);
}

void talk_start(World *w, int id, int who)
{
    Talk *t = &w->talk;
    if (id < 0 || id >= STORY_KINDS || id >= w->game->npc_count || !creature_info(w, id)[0]) return;
    if (t->show) { if (t->next_count < 4) t->next[t->next_count++] = (int16_t)id; return; }
    begin(w, id, who);
}

/* CODE.2 0048:6e24 */
int talk_signs(const World *w, uint8_t signs[8])
{
    int n = w->talk.spell;
    if (n < SINGLE_SIGN) return n >= 0 && n < SPELLS ? spell_signs(w, n, signs) : 0;
    signs[0] = (uint8_t)(n - SINGLE_SIGN);
    return 1;
}

enum { OLD_PORTRAIT = 83 };
int hero_portrait(const World *w) { return w->story.made ? w->story.portrait : OLD_PORTRAIT; }

void story_start(World *w)
{
    memset(&w->story, 0, sizeof w->story);
    memset(&w->talk, 0, sizeof w->talk);
    snprintf(w->story.name, sizeof w->story.name, "Wanderer"); /* for saves from before heroes had names */
}
