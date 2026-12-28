/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-Zero: fm1-dock's synths as native programs for the M5Stack CardputerZero.
 *
 * A synth is an fm1-dock module (hb_module.h) built as a shared object. host.c is what fm1-dock's firmware is to it:
 * the service table (hb_host_t), a 240 x 240 screen it draws on, its settings and banks, the time. shell.c is
 * FM-Zero's own face around it, on the CardputerZero's 320 x 170: the synth's screen, what the keys do now, the notes
 * held. A platform (plat_sdl.c on a computer, plat_cp0.c on the device) gives the screen, the keys and the sound. */
#ifndef ZW_H_INCLUDED
#define ZW_H_INCLUDED
#include <stdint.h>
#include "hb_module.h"

#define ZW_W 320                                /* the CardputerZero's screen */
#define ZW_H 170
#define ZW_FS 44100u                            /* the FM-1's rate: every module renders at it */
#define ZW_BLOCK 256u                           /* frames a render, as on the FM-1 */

/* ---- host.c: a module, run as fm1-dock runs it */
extern uint16_t hb_fb[240 * 240];               /* the module's screen, RGB565 */
extern uint32_t hb_fb_rev;                      /* bumped by every drawing call */
extern uint8_t hb_leds[48];                     /* what the module lit: 0 off, 1 lit, 2 the glow */
extern char hb_sound[64];                       /* the sound playing, as the module names it */
int  host_open(const char *path, const char *name);   /* dlopen the module; 0: ready */
const hb_module_t *host_mod(void);
const char *host_data_dir(void);                /* where the module's settings and banks are kept */
void host_set_clock(uint32_t (*ms)(void));      /* headless runs give their own time */
void host_render(int16_t *out, uint32_t n);     /* n stereo frames, mixed and clipped; any n (blocks of 256 inside) */
void host_lock(void);                           /* around every call into the module but render and draw */
void host_unlock(void);
void host_draw(int full);
uint32_t host_flags(void);
void host_set_volume(int q12);                  /* FM-Zero's own volume, Q12 (4096 = as the module plays) */
int  host_volume(void);

/* ---- platform */
enum {                                          /* keys as the shell knows them: the CardputerZero's 46, by row */
    K_NONE = 0,
    K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0, K_BKSP,
    K_SYM, K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, K_P,
    K_SHIFT, K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L, K_ENTER,
    K_FN, K_CTRL, K_ALT, K_Z, K_X, K_C, K_V, K_B, K_N, K_M, K_SPACE,
    K_ESC, K_TAB,
    K_UP, K_DOWN, K_LEFT, K_RIGHT,              /* fn + F X Z C, when the keyboard sends them as arrows */
    K_VOLUP, K_VOLDN,                           /* fn + D S */
    K_F1, K_F2, K_F3, K_F4,                     /* fn + 1 2 3 4: the keyboard sends them as F keys */
    K_HELP,                                     /* fn + H (SYM and FN themselves never reach a program: the driver keeps
                                                 * them, as layers) */
    K_COUNT
};
typedef void (*plat_audio_fn)(int16_t *lr, uint32_t frames);
int  plat_init(const char *title);
void plat_quit(void);
int  plat_audio(plat_audio_fn fn);              /* starts pulling sound from fn; 0: running */
void plat_present(const uint16_t *fb);          /* ZW_W x ZW_H, RGB565 */
int  plat_poll(int *key, int *down);            /* one key event; 0: none waiting. key K_COUNT: quit asked */
uint32_t plat_ms(void);
void plat_exec(const char *self, const char *arg);   /* replace this process: the library, or a synth */

/* ---- shell.c: FM-Zero's face */
typedef struct card card_t;
void shell_open(const card_t *c);
void shell_key(int key, int down);              /* returns through shell_wants_library() */
void shell_tick(uint32_t ms);                   /* key repeat */
void shell_paint(uint16_t *fb, uint32_t ms);
int  shell_wants_library(void);

/* ---- library.c: the deck of synths */
void library_open(const char *root);
void library_key(int key, int down);
void library_paint(uint16_t *fb, uint32_t ms);
const char *library_chosen(void);               /* the synth picked, once ENTER is pressed */

/* ---- card.c: what FM-Zero knows of a synth that the module does not say (cards/<name>.card) */
#define CARD_PAGES 7
struct card {
    char id[32], title[40], short_name[24], by[40], kind[24], blurb[200];
    uint16_t accent;
    int n_pages, opens;
    uint8_t page_btn[CARD_PAGES];               /* Z X C V B N M: the module's page buttons (HB_BTN_*) */
    char page[CARD_PAGES][16];                  /* and what it calls those pages */
    char knob[CARD_PAGES][4][16];               /* each page's KNOB1..4 */
    char spin[3][16];                           /* SELECT, ALGORITHM, PRESETS, named */
    char play[16], rec[16], save[16], sel[16];  /* SPACE, BKSP, ENTER, TAB */
    char oct[2][16];                            /* CTRL, ALT, where OCT- and OCT+ are not the octave */
    uint16_t thumb[120 * 120];                  /* its screen at half size (cards/<name>.thumb) */
    int has_thumb;
};
int card_load(const char *root, const char *id, card_t *c);
int card_list(const char *root, char ids[][32], int max);

/* ---- draw.c: FM-Zero's own drawing on the 320 x 170 */
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))
void zd_fill(uint16_t *fb, int x, int y, int w, int h, uint16_t c);
int  zd_text(uint16_t *fb, int x, int y, int scale, const char *s, uint16_t c);   /* 5 x 7 glyphs; returns end x */
int  zd_text_w(int scale, const char *s);
void zd_hline(uint16_t *fb, int x, int y, int w, uint16_t c);
void zd_vline(uint16_t *fb, int x, int y, int h, uint16_t c);
void zd_dots(uint16_t *fb, int x, int y, int w, uint16_t c);   /* a perforation: a dot every 3 px */
void zd_scale240(uint16_t *fb, int x, int y, int size, const uint16_t *src);   /* the 240 x 240 into size x size */
void zd_blit(uint16_t *fb, int x, int y, int w, int h, const uint16_t *src);
uint16_t zd_mix(uint16_t a, uint16_t b, int t256);   /* a to b, t of 256 */
#endif
