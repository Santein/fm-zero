/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-Zero's face for a synth, on the CardputerZero's 320 x 170, and its keys.
 *
 * The card: the synth's own screen on the left (its 240 x 240 brought to 170 x 170), then a perforation, then the
 * stub: the synth's name and the sound playing, the page row (Z X C V B N M) with the page open, its four knobs on
 * the number keys with a light that follows each turn, and the keyboard as a strip of punched holes, one per note
 * key, punched while it is held. FN + H: the whole keyboard drawn with what every key does in this synth.
 *
 * The keys (the CardputerZero's own rows):
 *   1 2 / 3 4 / 5 6 / 7 8   KNOB1..4 down / up (held: they keep turning, faster; SHIFT: five clicks a step)
 *   9 0                     PRESETS down / up        FN + 1 2 / 3 4 (F1-F4): SELECT / ALGORITHM
 *   A W S E D F T G Y H U J K O L P    the notes, C to D# an octave and a half up, black keys on the row above
 *   Z X C V B N M           the synth's pages        CTRL ALT: OCT- OCT+
 *   SPACE PLAY · BKSP REC · ENTER SAVE · TAB SEL · ESC HOME (held: back to the deck) · FN + H: the key map, on and off */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "zw.h"

#define INK   RGB565(14, 12, 11)
#define PAPER RGB565(237, 228, 208)
#define DIM   RGB565(112, 102, 90)
#define RULE  RGB565(46, 41, 36)
#define HOLE  RGB565(30, 27, 24)

static const card_t *card;
static const uint8_t DEFAULT_PAGES[CARD_PAGES] = {HB_BTN_EDIT, HB_BTN_SEQ, HB_BTN_GLO, HB_BTN_ENV, HB_BTN_FX,
                                                  HB_BTN_LFO, HB_BTN_ARP};
static int page = -1;                           /* the page last opened, -1 none yet */
static int oct;                                 /* the host's octave, for synths that leave the keys to it */
static uint8_t held[K_COUNT];
static int want_library;
static int show_map;                            /* fn + H: the key map over the card */
static uint32_t esc_at;
static int esc_down;

/* knobs held: the encoder, its direction, when the next click is due */
typedef struct { int enc, dir; uint32_t next, since; } spin_t;
static spin_t spins[K_COUNT];
static uint32_t knob_lit[7];                    /* when each encoder last turned (ms) */
static int knob_dir[7];
static uint32_t now;

/* the note keys: C to D#, an octave and a half */
static int note_of(int key)
{
    static const struct { int key, semi; } N[] = {
        {K_A, 0}, {K_W, 1}, {K_S, 2}, {K_E, 3}, {K_D, 4}, {K_F, 5}, {K_T, 6}, {K_G, 7}, {K_Y, 8}, {K_H, 9},
        {K_U, 10}, {K_J, 11}, {K_K, 12}, {K_O, 13}, {K_L, 14}, {K_P, 15}};
    unsigned i;
    for (i = 0; i < sizeof N / sizeof N[0]; i++)
        if (N[i].key == key)
            return N[i].semi;
    return -1;
}

static void ui(uint32_t ev, int32_t arg)
{
    const hb_module_t *m = host_mod();
    if (!m || !m->ui)
        return;
    host_lock();
    m->ui(ev, arg);
    host_unlock();
}
static void button(int id, int down) { ui((down ? HB_EV_BTN_DOWN : HB_EV_BTN_UP) | (uint32_t)id, 0); }
static void turn(int enc, int clicks)
{
    ui(HB_EV_ENC | (uint32_t)enc, clicks);
    knob_lit[enc] = now ? now : 1;
    knob_dir[enc] = clicks > 0 ? 1 : -1;
}
static void play(int semi, int down)
{
    const hb_module_t *m = host_mod();
    if (!m)
        return;
    host_lock();
    if (host_flags() & HB_F_PANEL) {            /* its keys are its own: key 0 is F3, so C4 is key 7 */
        if (m->ui)
            m->ui((down ? HB_EV_KEY_DOWN : HB_EV_KEY_UP) | (uint32_t)(7 + semi), down ? 100 : 0);
    } else if (m->note) {
        int n = 60 + 12 * oct + semi;
        if (n >= 0 && n < 128)
            m->note(0, (uint32_t)n, down ? 100u : 0u);
    }
    host_unlock();
}

/* the page last opened, kept beside the module's own settings: a synth that keeps its page (EFFIN does) opens on it
 * again, and the stub has to say the same */
static void page_keep(void)
{
    char path[600];
    FILE *f;
    snprintf(path, sizeof path, "%s/fm-zero-page", host_data_dir());
    if ((f = fopen(path, "w"))) {
        fprintf(f, "%d\n", page);
        fclose(f);
    }
}
static int page_kept(void)
{
    char path[600];
    FILE *f;
    int p = -1;
    snprintf(path, sizeof path, "%s/fm-zero-page", host_data_dir());
    if ((f = fopen(path, "r"))) {
        if (fscanf(f, "%d", &p) != 1)
            p = -1;
        fclose(f);
    }
    return p >= 0 && p < CARD_PAGES ? p : -1;
}

void shell_open(const card_t *c)
{
    card = c;
    page = page_kept();
    if (page < 0 && c && c->n_pages)            /* never opened here: the page the synth itself opens on */
        page = c->opens >= 0 && c->opens < c->n_pages ? c->opens : 0;
    want_library = 0;
    memset(held, 0, sizeof held);
    memset(spins, 0, sizeof spins);
}
int shell_wants_library(void) { return want_library; }

static int spin_of(int key, int *dir)
{
    static const int KN[] = {K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0};
    int i;
    if (key >= K_F1 && key <= K_F4) {           /* fn + 1..4 as the keyboard sends them */
        *dir = (key - K_F1) & 1 ? 1 : -1;
        return (key - K_F1) / 2 ? HB_ENC_ALGORITHM : HB_ENC_SELECT;
    }
    for (i = 0; i < 10; i++)
        if (KN[i] == key) {
            *dir = i & 1 ? 1 : -1;
            if (held[K_FN] && i < 4)
                return i / 2 ? HB_ENC_ALGORITHM : HB_ENC_SELECT;
            return i < 8 ? HB_ENC_KNOB1 + i / 2 : HB_ENC_PRESETS;
        }
    return -1;
}

void shell_key(int key, int down)
{
    int enc, dir, semi, i;
    static const int PAGE_KEYS[CARD_PAGES] = {K_Z, K_X, K_C, K_V, K_B, K_N, K_M};
    if (key <= K_NONE || key >= K_COUNT)
        return;
    if (down && held[key])                      /* the keyboard's own repeat: ours is spins[] */
        return;
    held[key] = (uint8_t)down;
    if (key == K_HELP || (show_map && key == K_ESC)) {   /* the key map: on and off (ESC only closes it) */
        if (down)
            show_map = key == K_HELP ? !show_map : 0;
        return;
    }
    if ((enc = spin_of(key, &dir)) >= 0) {
        if (down) {
            turn(enc, dir * (held[K_SHIFT] ? 5 : 1));
            spins[key] = (spin_t){enc, dir, now + 350u, now};
        } else
            spins[key].dir = 0;
        return;
    }
    if ((semi = note_of(key)) >= 0) {
        play(semi, down);
        return;
    }
    for (i = 0; i < CARD_PAGES; i++)
        if (PAGE_KEYS[i] == key) {
            int n = card && card->n_pages ? card->n_pages : CARD_PAGES;
            if (i < n) {
                button(card && card->n_pages ? card->page_btn[i] : DEFAULT_PAGES[i], down);
                if (down && page != i) {
                    page = i;
                    page_keep();
                }
            }
            return;
        }
    switch (key) {
    case K_SPACE: button(HB_BTN_PLAY, down); break;
    case K_BKSP: button(HB_BTN_REC, down); break;
    case K_ENTER: button(HB_BTN_SAVE, down); break;
    case K_TAB: button(HB_BTN_SEL, down); break;
    case K_CTRL:
    case K_ALT:
        if (host_flags() & HB_F_PANEL)
            button(key == K_CTRL ? HB_BTN_OCT_DOWN : HB_BTN_OCT_UP, down);
        else if (down)
            oct = key == K_CTRL ? (oct > -4 ? oct - 1 : oct) : (oct < 4 ? oct + 1 : oct);
        break;
    case K_ESC:                                 /* HOME to the synth; held a second, back to the deck */
        if (down) {
            esc_down = 1;
            esc_at = now;
            if (host_flags() & HB_F_PANEL)
                button(HB_BTN_HOME, 1);
        } else if (esc_down) {
            esc_down = 0;
            if (host_flags() & HB_F_PANEL)
                button(HB_BTN_HOME, 0);
        }
        break;
    case K_VOLUP: if (down) host_set_volume(host_volume() + 410); break;
    case K_VOLDN: if (down) host_set_volume(host_volume() - 410); break;
    default: break;
    }
}

void shell_tick(uint32_t ms)
{
    int k;
    now = ms;
    for (k = 0; k < K_COUNT; k++) {
        spin_t *s = &spins[k];
        if (!s->dir || (int32_t)(ms - s->next) < 0)
            continue;
        turn(s->enc, s->dir * (held[K_SHIFT] ? 5 : 1));
        s->next = ms + (ms - s->since > 1200u ? 25u : 70u);   /* held: it speeds up after a while */
    }
    if (esc_down && ms - esc_at > 1000u) {
        esc_down = 0;
        if (host_flags() & HB_F_PANEL)
            button(HB_BTN_HOME, 0);
        want_library = 1;
    }
}

/* ---- the card */
static const char *knob_name(int enc)
{
    static char buf[16];
    if (card && enc >= HB_ENC_KNOB1 && enc <= HB_ENC_KNOB4 && page >= 0 && card->knob[page][enc - 2][0])
        return card->knob[page][enc - 2];
    if (card && enc == HB_ENC_SELECT && card->spin[0][0]) return card->spin[0];
    if (card && enc == HB_ENC_ALGORITHM && card->spin[1][0]) return card->spin[1];
    if (card && enc == HB_ENC_PRESETS && card->spin[2][0]) return card->spin[2];
    switch (enc) {
    case HB_ENC_SELECT: return "SELECT";
    case HB_ENC_ALGORITHM: return "ALGORITHM";
    case HB_ENC_PRESETS: return "PRESETS";
    default: snprintf(buf, sizeof buf, "KNOB %d", enc - 1); return buf;
    }
}

static void keycap(uint16_t *fb, int x, int y, const char *s, uint16_t fg, uint16_t bg)
{
    int w = zd_text_w(1, s) + 4;
    zd_fill(fb, x, y, w, 9, bg);
    zd_text(fb, x + 2, y + 1, 1, s, fg);
}

static void clipped(uint16_t *fb, int x, int y, int scale, const char *s, int max, uint16_t c)
{
    char buf[48];
    int n = max / (6 * scale);
    snprintf(buf, sizeof buf, "%.*s", n < 47 ? n : 47, s);
    zd_text(fb, x, y, scale, buf, c);
}

/* the light after a turn: bright, fading over 600 ms */
static uint16_t lit(int enc, uint16_t accent)
{
    uint32_t age = knob_lit[enc] ? now - knob_lit[enc] : 99999u;
    return age < 600u ? zd_mix(accent, RULE, (int)(age * 256u / 600u)) : RULE;
}

static void paint_map(uint16_t *fb, uint16_t accent);

void shell_paint(uint16_t *fb, uint32_t ms)
{
    uint16_t accent = card ? card->accent : PAPER;
    int x0 = 180, w = ZW_W - x0 - 4, i, y;
    char buf[48];
    now = ms;
    if (show_map) {
        paint_map(fb, accent);
        return;
    }
    zd_fill(fb, 0, 0, ZW_W, ZW_H, INK);
    zd_scale240(fb, 0, 0, 170, hb_fb);
    for (y = 2; y < ZW_H; y += 6)               /* the perforation: where the stub tears off */
        zd_fill(fb, 174, y, 2, 2, RULE);

    /* the name, and the sound playing */
    {
        const char *t = card ? card->title : "";
        if (card && card->short_name[0] && zd_text_w(1, t) > w)
            t = card->short_name;
        clipped(fb, x0, 5, 1, t, w, accent);
    }
    {                                           /* the sound, without the synth's name before it */
        const char *snd = hb_sound, *pre[2] = {card ? card->short_name : "", card ? card->title : ""};
        for (i = 0; i < 2; i++) {
            size_t tl = strlen(pre[i]);
            if (tl && !strncasecmp(snd, pre[i], tl) && snd[tl] == ' ') {
                snd += tl + 1;
                break;
            }
        }
        clipped(fb, x0, 16, 1, *snd ? snd : card ? card->kind : "", w, PAPER);
    }
    zd_dots(fb, x0, 28, w, DIM);

    /* the pages: Z X C V B N M, the one open filled */
    {
        static const char *const KEYS[CARD_PAGES] = {"Z", "X", "C", "V", "B", "N", "M"};
        int n = card && card->n_pages ? card->n_pages : 0, cw = w / CARD_PAGES;
        for (i = 0; i < CARD_PAGES; i++) {
            uint16_t bg = i == page ? accent : i < n ? RULE : INK, fg = i == page ? INK : i < n ? PAPER : RULE;
            zd_fill(fb, x0 + i * cw, 33, cw - 2, 11, bg);
            zd_text(fb, x0 + i * cw + (cw - 2 - 5) / 2, 35, 1, KEYS[i], fg);
        }
        if (page >= 0 && n)
            clipped(fb, x0, 50, 2, card->page[page], w, PAPER);
        else
            zd_text(fb, x0, 54, 1, n ? "Z TO M: ITS PAGES" : "", DIM);
    }

    /* the four knobs, then PRESETS */
    for (i = 0; i < 5; i++) {
        static const char *const CAPS[5] = {"1 2", "3 4", "5 6", "7 8", "9 0"};
        int enc = i < 4 ? HB_ENC_KNOB1 + i : HB_ENC_PRESETS;
        uint16_t l = lit(enc, accent);
        y = 70 + i * 12;
        keycap(fb, x0, y, CAPS[i], l == RULE ? DIM : INK, l == RULE ? RULE : l);
        clipped(fb, x0 + 26, y + 1, 1, knob_name(enc), w - 40, l == RULE ? PAPER : accent);
        if (l != RULE)                          /* which way it went */
            zd_text(fb, x0 + w - 6, y + 1, 1, knob_dir[enc] > 0 ? ">" : "<", accent);
    }
    zd_dots(fb, x0, 132, w, DIM);

    /* the keyboard as punched holes: the black keys' row over the white keys' */
    {
        static const int WHITE[9] = {K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L};
        static const int BLACK[9] = {K_W, K_E, 0, K_T, K_Y, K_U, 0, K_O, K_P};   /* each before the white key after it */
        int cw = 15;
        for (i = 0; i < 9; i++) {
            int bx = x0 + i * cw;
            zd_fill(fb, bx, 146, cw - 3, 9, held[WHITE[i]] ? accent : HOLE);
            if (i > 0 && BLACK[i - 1])
                zd_fill(fb, bx - 5, 137, 7, 7, held[BLACK[i - 1]] ? accent : HOLE);
        }
    }

    /* the bottom line: the octave, the volume, where the key map is */
    if (card && card->oct[0][0])
        snprintf(buf, sizeof buf, "CTRL %.4s ALT %.4s", card->oct[0], card->oct[1]);
    else if (host_flags() & HB_F_PANEL)
        snprintf(buf, sizeof buf, "CTRL ALT OCT");
    else
        snprintf(buf, sizeof buf, "OCT %+d", oct);
    zd_text(fb, x0, 160, 1, buf, DIM);
    snprintf(buf, sizeof buf, card && card->oct[0][0] ? "FN+H" : "FN+H KEYS");
    zd_text(fb, x0 + w - zd_text_w(1, buf), 160, 1, buf, DIM);
}

/* ---- SYM held: the whole keyboard, what each key does in this synth */
static void paint_map(uint16_t *fb, uint16_t accent)
{
    static const int ROWS[4][11] = {
        {K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0, K_BKSP},
        {K_SYM, K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, K_P},
        {K_SHIFT, K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L, K_ENTER},
        {K_FN, K_CTRL, K_ALT, K_Z, K_X, K_C, K_V, K_B, K_N, K_M, K_SPACE}};
    static const char *const NOTE[16] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B",
                                         "C", "C#", "D", "D#"};
    int r, c, kw = 29, kh = 29, y0 = 36;
    zd_fill(fb, 0, 0, ZW_W, ZW_H, INK);
    zd_text(fb, 4, 4, 1, card ? card->title : "FM-ZERO", accent);
    zd_text(fb, 4, 14, 1, "ESC HOME, HELD: THE DECK. FN+H: CLOSE", DIM);
    zd_text(fb, ZW_W - 4 - zd_text_w(1, "TAB"), 4, 1, "TAB", DIM);
    zd_text(fb, ZW_W - 4 - zd_text_w(1, card && card->sel[0] ? card->sel : "SEL"), 14, 1,
            card && card->sel[0] ? card->sel : "SEL", PAPER);
    for (r = 0; r < 4; r++)
        for (c = 0; c < 11; c++) {
            int key = ROWS[r][c], x = 2 + c * kw, y = y0 + r * kh, semi = note_of(key), enc, dir;
            const char *a = "", *b = "";
            char tmp[8];
            uint16_t bg = RULE, fg = PAPER;
            if (semi >= 0) {
                a = NOTE[semi];
                bg = HOLE;
                fg = accent;
            } else if ((enc = spin_of(key, &dir)) >= 0) {
                a = knob_name(enc);
                b = dir > 0 ? "+" : "-";
            } else if (key >= K_Z && key <= K_M) {
                int i = key - K_Z;
                a = card && i < card->n_pages ? card->page[i] : "";
                bg = i == page ? accent : RULE;
                fg = i == page ? INK : PAPER;
            } else
                switch (key) {
                case K_SPACE: a = card && card->play[0] ? card->play : "PLAY"; break;
                case K_BKSP: a = card && card->rec[0] ? card->rec : "REC"; break;
                case K_ENTER: a = card && card->save[0] ? card->save : "SAVE"; break;
                case K_CTRL: a = card && card->oct[0][0] ? card->oct[0] : "OCT"; b = card && card->oct[0][0] ? "" : "-"; break;
                case K_ALT: a = card && card->oct[0][0] ? card->oct[1] : "OCT"; b = card && card->oct[0][0] ? "" : "+"; break;
                case K_SHIFT: a = "FAST"; break;
                case K_FN: a = "FN"; b = "+H"; bg = accent; fg = INK; break;
                default: bg = INK; break;
                }
            zd_fill(fb, x, y, kw - 2, kh - 2, bg);
            if (*b || strlen(a) <= 4) {         /* a name and its sign, or a short name */
                snprintf(tmp, sizeof tmp, "%.4s", a);
                zd_text(fb, x + 2, y + 5, 1, tmp, fg);
                zd_text(fb, x + 2, y + 16, 1, b, fg == accent ? PAPER : DIM);
            } else {                            /* a longer one in two halves: STO MP, TRE BLE */
                int half = ((int)strlen(a) + 1) / 2;
                snprintf(tmp, sizeof tmp, "%.*s", half < 4 ? half : 4, a);
                zd_text(fb, x + 2, y + 5, 1, tmp, fg);
                snprintf(tmp, sizeof tmp, "%.4s", a + half);
                zd_text(fb, x + 2, y + 16, 1, tmp, fg);
            }
        }
    {                                           /* what FN does to the number keys */
        char line[64];
        snprintf(line, sizeof line, "FN+1 2: %s   FN+3 4: %s", knob_name(HB_ENC_SELECT), knob_name(HB_ENC_ALGORITHM));
        zd_text(fb, 4, 162, 1, line, DIM);
    }
}
