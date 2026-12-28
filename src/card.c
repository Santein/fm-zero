/* SPDX-License-Identifier: GPL-3.0-only */
/* A synth's card (cards/<id>.card): what FM-Zero shows of it that the module itself does not say. Lines of
 * `key = value`, # comments:
 *   title, by, kind, blurb      the deck's words for it
 *   short = FARTER              the name the synth puts before its sounds' (FARTER FARTIE), and the stub's title
 *                               when the whole one does not fit
 *   accent = #rrggbb            its colour
 *   page = EDIT GUITAR | PICKUP | PICK | SUSTAIN | MUTE
 *                               one of the module's page buttons (the FM-1's name for it), what the module calls the
 *                               page, and its KNOB1..4; up to seven, on Z X C V B N M in the order given
 *   opens = 3                   the page the synth opens on, counted from 1 (the first, if not said)
 *   spin = WAH | BEND | STYLE   SELECT, ALGORITHM and PRESETS, named
 *   play, rec, save, sel        what PLAY (SPACE), REC (BKSP), SAVE (ENTER) and SEL (TAB) do in it
 *   oct = LOOP | BEAT           what OCT- (CTRL) and OCT+ (ALT) do, in a synth where they are not the octave
 * and its screen at half size beside it, <id>.thumb: 120 x 120 RGB565, little-endian (tools/thumb.py). */
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "zw.h"

static const char *const BTN_NAMES[] = {"OCT-", "OCT+", "FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE",
                                        "ARP", "SEQ", "PLAY", "REC"};

static char *trim(char *s)
{
    char *e;
    while (isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}
static void copy(char *d, size_t n, const char *s) { snprintf(d, n, "%s", s); }
/* "A | B | C" into up to n fields of 16 */
static int split(char *s, char (*out)[16], int n)
{
    int k = 0;
    char *p;
    while (k < n && s) {
        p = strchr(s, '|');
        if (p)
            *p = 0;
        copy(out[k++], 16, trim(s));
        s = p ? p + 1 : 0;
    }
    return k;
}

int card_load(const char *root, const char *id, card_t *c)
{
    char path[600], line[512];
    FILE *f;
    memset(c, 0, sizeof *c);
    copy(c->id, sizeof c->id, id);
    copy(c->title, sizeof c->title, id);
    c->accent = RGB565(240, 200, 120);
    snprintf(path, sizeof path, "%s/cards/%s.card", root, id);
    if (!(f = fopen(path, "r")))
        return -1;
    while (fgets(line, sizeof line, f)) {
        char *k = trim(line), *v = strchr(k, '=');
        if (*k == '#' || !v)
            continue;
        *v++ = 0;
        k = trim(k);
        v = trim(v);
        if (!strcmp(k, "title")) copy(c->title, sizeof c->title, v);
        else if (!strcmp(k, "opens")) c->opens = atoi(v) - 1;
        else if (!strcmp(k, "short")) copy(c->short_name, sizeof c->short_name, v);
        else if (!strcmp(k, "by")) copy(c->by, sizeof c->by, v);
        else if (!strcmp(k, "kind")) copy(c->kind, sizeof c->kind, v);
        else if (!strcmp(k, "blurb")) copy(c->blurb, sizeof c->blurb, v);
        else if (!strcmp(k, "play")) copy(c->play, sizeof c->play, v);
        else if (!strcmp(k, "rec")) copy(c->rec, sizeof c->rec, v);
        else if (!strcmp(k, "save")) copy(c->save, sizeof c->save, v);
        else if (!strcmp(k, "sel")) copy(c->sel, sizeof c->sel, v);
        else if (!strcmp(k, "spin")) split(v, c->spin, 3);
        else if (!strcmp(k, "oct")) split(v, c->oct, 2);
        else if (!strcmp(k, "accent") && *v == '#') {
            unsigned long x = strtoul(v + 1, 0, 16);
            c->accent = RGB565((unsigned)(x >> 16 & 255), (unsigned)(x >> 8 & 255), (unsigned)(x & 255));
        } else if (!strcmp(k, "page") && c->n_pages < CARD_PAGES) {
            char *sp = strchr(v, ' '), f5[5][16];
            unsigned b;
            int n;
            if (!sp)
                continue;
            *sp = 0;
            for (b = 0; b < 14u && strcmp(BTN_NAMES[b], v); b++)
                ;
            if (b == 14u)
                continue;
            n = split(sp + 1, f5, 5);
            c->page_btn[c->n_pages] = (uint8_t)b;
            copy(c->page[c->n_pages], 16, n > 0 ? f5[0] : "");
            for (b = 0; b < 4u; b++)
                copy(c->knob[c->n_pages][b], 16, (int)b + 1 < n ? f5[b + 1] : "");
            c->n_pages++;
        }
    }
    fclose(f);
    snprintf(path, sizeof path, "%s/cards/%s.thumb", root, id);
    if ((f = fopen(path, "rb"))) {
        uint8_t raw[120 * 120 * 2];
        if (fread(raw, 1, sizeof raw, f) == sizeof raw) {
            int i;
            for (i = 0; i < 120 * 120; i++)
                c->thumb[i] = (uint16_t)(raw[2 * i] | raw[2 * i + 1] << 8);
            c->has_thumb = 1;
        }
        fclose(f);
    }
    return 0;
}

static int by_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

/* the synths that have both a card and a built module */
int card_list(const char *root, char ids[][32], int max)
{
    char path[600];
    DIR *d;
    struct dirent *e;
    int n = 0;
    snprintf(path, sizeof path, "%s/cards", root);
    if (!(d = opendir(path)))
        return 0;
    while ((e = readdir(d)) && n < max) {
        size_t len = strlen(e->d_name);
        FILE *f;
        if (len < 6 || len - 5 >= 32 || strcmp(e->d_name + len - 5, ".card"))
            continue;
        snprintf(ids[n], 32, "%.*s", (int)(len - 5), e->d_name);
        snprintf(path, sizeof path, "%s/mods/%s.so", root, ids[n]);
        if ((f = fopen(path, "rb"))) {
            fclose(f);
            n++;
        }
    }
    closedir(d);
    qsort(ids, (size_t)n, 32, by_name);
    return n;
}
