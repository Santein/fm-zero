/* SPDX-License-Identifier: GPL-3.0-only */
/* The deck: Zerowave's synths one card at a time, the synth's screen on the left of each, its name and its words on
 * the right, a row of holes at the bottom for the cards in the deck. Left / right (or Z C, A D, 9 0) deal the next
 * card, sliding; ENTER or SPACE plays it; ESC leaves Zerowave. */
#include <stdio.h>
#include <string.h>
#include "zw.h"

#define INK   RGB565(14, 12, 11)
#define PAPER RGB565(237, 228, 208)
#define DIM   RGB565(112, 102, 90)
#define RULE  RGB565(46, 41, 36)
#define HOLE  RGB565(30, 27, 24)
#define MAXC  64

static char ids[MAXC][32];
static card_t cards[MAXC];
static int n, at;
static float shown;                             /* where the deck is drawn: slides to at */
static uint32_t last_ms;
static const char *chosen;
static int quit;

void library_open(const char *root)
{
    int i;
    n = card_list(root, ids, MAXC);
    for (i = 0; i < n; i++)
        card_load(root, ids[i], &cards[i]);
}

const char *library_chosen(void) { return quit ? "" : chosen; }

void library_key(int key, int down)
{
    if (!down || !n)
        return;
    switch (key) {
    case K_LEFT: case K_Z: case K_A: case K_9: at = (at + n - 1) % n; break;
    case K_RIGHT: case K_C: case K_D: case K_0: at = (at + 1) % n; break;
    case K_ENTER: case K_SPACE: chosen = ids[at]; break;
    case K_ESC: quit = 1; break;
    default: break;
    }
}

/* words into lines of at most cols characters, at most rows of them */
static void wrap(uint16_t *fb, int x, int y, int cols, int rows, const char *s, uint16_t c)
{
    char line[64];
    while (*s && rows-- > 0) {
        int len = (int)strlen(s), cut = len;
        if (len > cols) {
            for (cut = cols; cut > 0 && s[cut] != ' '; cut--)
                ;
            if (!cut)
                cut = cols;
        }
        if (rows == 0 && len > cut) {           /* the last line that fits: an ellipsis */
            snprintf(line, sizeof line, "%.*s..", cut > cols - 2 ? cols - 2 : cut, s);
        } else
            snprintf(line, sizeof line, "%.*s", cut, s);
        zd_text(fb, x, y, 1, line, c);
        y += 10;
        s += cut;
        while (*s == ' ')
            s++;
    }
}

static void paint_card(uint16_t *fb, const card_t *c, int dx)
{
    int x = 12 + dx, tx = x + 132;
    char buf[48];
    if (c->has_thumb)
        zd_blit(fb, x, 22, 120, 120, c->thumb);
    else
        zd_fill(fb, x, 22, 120, 120, HOLE);
    zd_fill(fb, x, 143, 120, 3, c->accent);
    /* the title, big if it fits, two lines if it must */
    if (zd_text_w(2, c->title) <= ZW_W - tx - 8)
        zd_text(fb, tx, 24, 2, c->title, c->accent);
    else {
        const char *sp = strrchr(c->title, ' ');
        if (sp && zd_text_w(2, sp + 1) <= ZW_W - tx - 8 && (sp - c->title) * 12 <= ZW_W - tx - 8) {
            snprintf(buf, sizeof buf, "%.*s", (int)(sp - c->title), c->title);
            zd_text(fb, tx, 22, 2, buf, c->accent);
            zd_text(fb, tx, 39, 2, sp + 1, c->accent);
        } else
            wrap(fb, tx, 24, (ZW_W - tx - 8) / 6, 2, c->title, c->accent);
    }
    snprintf(buf, sizeof buf, "BY %s", c->by[0] ? c->by : "?");
    zd_text(fb, tx, 60, 1, buf, DIM);
    wrap(fb, tx, 76, (ZW_W - tx - 6) / 6, 6, c->blurb, PAPER);
}

void library_paint(uint16_t *fb, uint32_t ms)
{
    float dt = last_ms ? (float)(ms - last_ms) : 16.0f, target = (float)at;
    int i, base;
    last_ms = ms;
    /* the slide: the short way round the deck */
    if (target - shown > n / 2.0f) shown += (float)n;
    if (shown - target > n / 2.0f) shown -= (float)n;
    shown += (target - shown) * (dt > 100 ? 1.0f : 1.0f - 1.0f / (1.0f + dt * 0.018f));
    if (shown - target < 0.002f && target - shown < 0.002f)
        shown = target;

    zd_fill(fb, 0, 0, ZW_W, ZW_H, INK);
    zd_text(fb, 12, 6, 1, "ZEROWAVE", PAPER);
    zd_text(fb, 66, 6, 1, "FM-1 SYNTHS, IN YOUR POCKET", DIM);
    if (!n) {
        zd_text(fb, 12, 60, 1, "NO SYNTHS BUILT YET:", PAPER);
        zd_text(fb, 12, 72, 1, "MAKE, THEN RUN ZEROWAVE AGAIN", DIM);
        return;
    }
    base = (int)(shown < 0 ? shown - 1 : shown);
    for (i = base - 1; i <= base + 1; i++) {    /* the card shown and its neighbours, sliding by */
        int dx = (int)((i - shown) * ZW_W);
        if (dx > -ZW_W && dx < ZW_W)
            paint_card(fb, &cards[((i % n) + n) % n], dx);
    }
    /* the deck: a hole a card, this one punched */
    {
        int w = n * 8, x = (ZW_W - w) / 2;
        for (i = 0; i < n; i++)
            zd_fill(fb, x + i * 8, 156, 5, 5, i == at ? cards[at].accent : RULE);
        zd_text(fb, 12, 156, 1, "< >", DIM);
        zd_text(fb, ZW_W - 12 - zd_text_w(1, "ENTER PLAY"), 156, 1, "ENTER PLAY", DIM);
    }
}
