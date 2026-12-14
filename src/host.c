/* SPDX-License-Identifier: GPL-3.0-only */
/* What fm1-dock's firmware is to a module (firmware/src/dock.c's service table), on Linux and macOS: the module is a
 * shared object, its screen a 240 x 240 framebuffer here, its settings and banks files. The drawing is fm1-dock's
 * own (gfx.c: its canvas, its 16 px Terminus and the same doubled for 32 px), so a module looks as it does on an FM-1;
 * what Zerowave makes of that screen is shell.c's. */
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "zw.h"

typedef struct {                                /* gfx.c's, for its font */
    uint8_t h, pad, first, last;
    const uint8_t *adv, *bw;
    const uint16_t *off;
    const uint8_t *data;
    uint8_t x2;
} felucca_font_t;
#include "felucca_font.h"
static const felucca_font_t FONT_L = {32, 4, 32, 95, FONT_S_ADV, FONT_S_BW, FONT_S_OFF, FONT_S_DATA, 1};

uint16_t hb_fb[240 * 240];
uint32_t hb_fb_rev;
uint8_t hb_leds[48];
char hb_sound[64];

static const hb_module_t *mod;
static char mod_name[32];
static char data_dir[512];
static pthread_mutex_t mod_mx = PTHREAD_MUTEX_INITIALIZER;
static int volume_q12 = 4096;

/* ---- time */
static uint32_t clock_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}
static uint32_t (*now_ms)(void) = clock_ms;
static uint32_t t0;
void host_set_clock(uint32_t (*ms)(void)) { now_ms = ms; t0 = ms(); }
static uint32_t h_ms(void) { return now_ms() - t0; }
static uint32_t h_ticks(void)                   /* the FM-1's 24 MHz counter */
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 24000000u + (uint64_t)t.tv_nsec * 24u / 1000u);
}

/* ---- the log */
static void h_log(const char *s) { fprintf(stderr, "[%s] %s\n", mod_name, s); }
static void h_log_u32(const char *s, uint32_t v) { fprintf(stderr, "[%s] %s%08x\n", mod_name, s, v); }

/* ---- the screen: fm1-dock's gfx.c on a framebuffer */
static void px_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 240) w = 240 - x;
    if (y + h > 240) h = 240 - y;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            hb_fb[(y + j) * 240 + x + i] = c;
    hb_fb_rev++;
}
static void h_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { px_fill(x, y, w, h, c); }

#define CV_MAX (240u * 124u)
static uint16_t cv_px[CV_MAX];                  /* native order here (gfx.c keeps it swapped for the panel) */
static uint32_t cv_w = 1, cv_h = 1;
static void cv_pset(int32_t x, int32_t y, uint16_t c)
{
    if ((uint32_t)x < cv_w && (uint32_t)y < cv_h)
        cv_px[(uint32_t)y * cv_w + (uint32_t)x] = c;
}
static uint32_t glyph(const felucca_font_t *f, uint32_t ch)
{
    if (ch >= 'a' && ch <= 'z' && f->last < 'a')
        ch -= 32u;
    if (ch < f->first || ch > f->last || (ch >= 127u && ch < 160u))
        ch = '?';
    return ch - f->first;
}
static int32_t cv_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s), gx, gy, w, bpr, k = f->x2, u;
        const uint8_t *gd;
        w = f->bw[gi];
        bpr = (w + 7u) / 8u;
        gd = f->data + f->off[gi];
        for (gy = 0; gy < f->h; gy++)
            for (gx = 0; gx < w << k; gx++)
                if (u = gx >> k, gd[(gy >> k) * bpr + u / 8u] >> (7u - (u & 7u)) & 1u)
                    cv_pset(x - f->pad + (int32_t)gx, y + (int32_t)gy, c);
        x += f->adv[gi] << k;
    }
    return x;
}
static int32_t text_w(const felucca_font_t *f, const char *s)
{
    int32_t w = 0;
    for (; *s; s++)
        w += f->adv[glyph(f, (uint8_t)*s)] << f->x2;
    return w;
}
static void cv_begin(uint32_t w, uint32_t h, uint16_t bg)
{
    uint32_t i;
    if (w < 1) w = 1;
    if (w > 240) w = 240;
    if (h < 1) h = 1;
    if (w * h > CV_MAX) h = CV_MAX / w;
    cv_w = w;
    cv_h = h;
    for (i = 0; i < w * h; i++)
        cv_px[i] = bg;
}
static void cv_put(int32_t x, int32_t y)
{
    uint32_t r;
    if (x < 0 || y < 0 || x + (int32_t)cv_w > 240 || y + (int32_t)cv_h > 240)
        return;
    for (r = 0; r < cv_h; r++)
        memcpy(&hb_fb[(y + (int32_t)r) * 240 + x], &cv_px[r * cv_w], cv_w * 2u);
    hb_fb_rev++;
}
static void h_text(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t center)
{
    const felucca_font_t *f = big ? &FONT_L : &FONT_S;
    int32_t tw;
    if (x < 0 || y < 0 || w <= 0 || x + w > 240 || y + (int32_t)f->h > 240)
        return;
    tw = text_w(f, s);
    cv_begin((uint32_t)w, f->h, 0);             /* a text box is cleared to black, as fm1-dock's */
    cv_text(center ? (w - tw) / 2 : 0, 0, f, s, fg);
    cv_put(x, y);
}
static void h_cv_begin(int32_t w, int32_t h, uint16_t bg) { cv_begin((uint32_t)w, (uint32_t)h, bg); }
static void h_cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t i, j;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            cv_pset(i, j, c);
}
static void h_cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy, guard = 2000;
    while (guard--) {
        int32_t e2 = 2 * err;
        cv_pset(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
static void h_cv_pixel(int32_t x, int32_t y, uint16_t c) { cv_pset(x, y, c); }
static void h_cv_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg) { cv_text(x, y, big ? &FONT_L : &FONT_S, s, fg); }
static void h_cv_blit(int32_t x, int32_t y) { cv_put(x, y); }
static void h_blit(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *px)
{
    int32_t i, j;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 240 || y + h > 240)
        return;
    for (j = 0; j < h; j++)                     /* the panel's order: high byte first */
        for (i = 0; i < w; i++) {
            uint16_t p = px[j * w + i];
            hb_fb[(y + j) * 240 + x + i] = (uint16_t)(p >> 8 | p << 8);
        }
    hb_fb_rev++;
}
static int32_t h_text_w(uint32_t big, const char *s) { return text_w(big ? &FONT_L : &FONT_S, s); }

/* ---- the rest of the panel */
static void h_led(uint32_t id, uint32_t on)
{
    if (id < sizeof hb_leds)
        hb_leds[id] = (uint8_t)on;
}
static uint32_t rng_s = 0x9E3779B9u;
static uint32_t h_rand(void)
{
    rng_s ^= rng_s << 13;
    rng_s ^= rng_s >> 17;
    rng_s ^= rng_s << 5;
    return rng_s;
}
static void h_midi_send(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; }
static uint32_t h_master(void) { return 4096u; }

/* ---- what a module keeps: files under data_dir (its settings record, and its banks 0..255) */
static int file_read(const char *leaf, void *p, uint32_t n)   /* the length read, -1 none */
{
    char path[640];
    FILE *f;
    size_t got;
    snprintf(path, sizeof path, "%s/%s", data_dir, leaf);
    if (!(f = fopen(path, "rb")))
        return -1;
    got = fread(p, 1, n, f);
    fclose(f);
    return (int)got;
}
static int file_len(const char *leaf)
{
    char path[640];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", data_dir, leaf);
    return stat(path, &st) ? -1 : (int)st.st_size;
}
static int file_write(const char *leaf, const void *p, uint32_t n)
{
    char path[640], tmp[660];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", data_dir, leaf);
    snprintf(tmp, sizeof tmp, "%s.new", path);
    if (!(f = fopen(tmp, "wb")))
        return -1;
    if (fwrite(p, 1, n, f) != n) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return rename(tmp, path) ? -1 : 0;
}
static int h_load(void *p, uint32_t n) { return file_read("settings.bin", p, n) == (int)n ? 0 : -1; }
static void h_save(const void *p, uint32_t n)
{
    if (n <= 240u)
        file_write("settings.bin", p, n);
}
static int h_bank_load(void *p, uint32_t n) { return file_read("bank000.bin", p, n) > 0 ? 0 : -1; }
static int h_bank_save(const void *p, uint32_t n) { return n <= HB_BANK_MAX ? file_write("bank000.bin", p, n) : -1; }
static int h_bank_load_n(uint32_t idx, void *p, uint32_t n)
{
    char leaf[16];
    snprintf(leaf, sizeof leaf, "bank%03u.bin", idx);
    if (idx > HB_BANK_IDX_MAX)
        return -1;
    return n ? file_read(leaf, p, n) : file_len(leaf);
}
static int h_bank_save_n(uint32_t idx, const void *p, uint32_t n)
{
    char leaf[16], path[640];
    snprintf(leaf, sizeof leaf, "bank%03u.bin", idx);
    if (idx > HB_BANK_IDX_MAX || n > HB_BANK_MAX)
        return -1;
    if (!n) {
        snprintf(path, sizeof path, "%s/%s", data_dir, leaf);
        remove(path);
        return 0;
    }
    return file_write(leaf, p, n);
}
static uint32_t h_bank_free(void) { return 9u; }

/* ---- the rest: one core (a module renders its own share), keys as they are, no packs */
static uint32_t h_sense_keys(void) { return 0; }
static int h_key_sense(uint32_t k, hb_key_sense_t *o) { (void)k; (void)o; return -1; }
static void h_sense_set(uint32_t on, uint32_t d, uint32_t c, uint32_t e) { (void)on; (void)d; (void)c; (void)e; }
static int h_c1_run(void (*fn)(uint32_t), uint32_t arg) { (void)fn; (void)arg; return 0; }
static int h_c1_wait(void) { return 0; }
static void h_key_base(uint32_t n) { (void)n; }
static const void *h_pack_find(const char *name, uint32_t *size) { (void)name; (void)size; return 0; }
static uint32_t h_key_note(uint32_t note, uint32_t k, uint32_t vel) { (void)k; (void)vel; return note < 128u ? note : HB_NO_NOTE; }
static void h_play_entry(void (*play)(uint32_t, uint32_t)) { (void)play; }
static void h_key_ch(uint32_t ch) { (void)ch; }
static void h_sound_name(const char *s) { snprintf(hb_sound, sizeof hb_sound, "%s", s ? s : ""); }

static const hb_host_t host = {
    HB_ABI, sizeof(hb_host_t), h_ms, h_ticks, h_log, h_log_u32, h_fill, h_text,
    h_cv_begin, h_cv_rect, h_cv_line, h_cv_pixel, h_cv_text, h_cv_blit, h_led, h_rand, h_load, h_save,
    h_midi_send, h_master, h_blit, h_text_w, h_bank_load, h_bank_save, h_sense_keys, h_key_sense, h_sense_set,
    h_bank_load_n, h_bank_save_n, h_bank_free, h_c1_run, h_c1_wait, HB_BOARD_FM1, h_key_base, h_pack_find,
    h_key_note, h_play_entry, h_key_ch, h_sound_name,
};

static void mkdirs(const char *path)
{
    char p[512];
    size_t i;
    snprintf(p, sizeof p, "%s", path);
    for (i = 1; p[i]; i++)
        if (p[i] == '/') {
            p[i] = 0;
            mkdir(p, 0755);
            p[i] = '/';
        }
    mkdir(p, 0755);
}

int host_open(const char *path, const char *name)
{
    void *so = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    const char *base = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    if (!so) {
        fprintf(stderr, "zerowave: %s\n", dlerror());
        return -1;
    }
    mod = (const hb_module_t *)dlsym(so, "hb_module");
    if (!mod || mod->abi != HB_ABI) {
        fprintf(stderr, "zerowave: %s: not an fm1-dock module (abi %u)\n", path, mod ? mod->abi : 0u);
        return -1;
    }
    snprintf(mod_name, sizeof mod_name, "%s", name);
    if (base && *base)
        snprintf(data_dir, sizeof data_dir, "%s/zerowave/%s", base, name);
    else
        snprintf(data_dir, sizeof data_dir, "%s/.local/share/zerowave/%s", home ? home : ".", name);
    mkdirs(data_dir);
    rng_s ^= clock_ms();
    memset(hb_fb, 0, sizeof hb_fb);
    t0 = now_ms();
    if (mod->init(&host)) {
        fprintf(stderr, "zerowave: %s did not start\n", name);
        return -1;
    }
    return 0;
}

const hb_module_t *host_mod(void) { return mod; }
const char *host_data_dir(void) { return data_dir; }
uint32_t host_flags(void) { return mod ? mod->flags : 0; }
void host_lock(void) { pthread_mutex_lock(&mod_mx); }
void host_unlock(void) { pthread_mutex_unlock(&mod_mx); }
void host_draw(int full) { if (mod && mod->draw) mod->draw(full ? 1u : 0u); }
void host_set_volume(int q12) { volume_q12 = q12 < 0 ? 0 : q12 > 8192 ? 8192 : q12; }
int host_volume(void) { return volume_q12; }

void host_render(int16_t *out, uint32_t n)
{
    static int32_t acc[ZW_BLOCK * 2];
    while (n) {
        uint32_t k = n < ZW_BLOCK ? n : ZW_BLOCK, i;
        memset(acc, 0, k * 2u * sizeof acc[0]);
        pthread_mutex_lock(&mod_mx);            /* as the audio interrupt: nothing else of the module runs meanwhile */
        if (mod && mod->render)
            mod->render(acc, k);
        pthread_mutex_unlock(&mod_mx);
        for (i = 0; i < k * 2u; i++) {
            int64_t v = ((int64_t)acc[i] * volume_q12) >> 12;
            out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
        out += k * 2u;
        n -= k;
    }
}
