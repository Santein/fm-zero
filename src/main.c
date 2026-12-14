/* SPDX-License-Identifier: GPL-3.0-only */
/* Zerowave.
 *   zerowave              the deck: pick a synth
 *   zerowave <synth>      play it (ESC held a second: back to the deck)
 *   zerowave --deck-shot <out.ppm>   the deck's first card, into a picture
 *   zerowave --render <synth> <script> <out.wav> [shots dir]
 *                         play a script without a screen or a sound card, as fast as it renders: the sound into a WAV,
 *                         the card (320 x 170) into PPMs where the script says `shot NAME`. A script's lines:
 *                         `<ms> down|up <KEY>`, `<ms> tap <KEY>`, `<ms> midi 90 3c 64`, `<ms> shot <name>`, `<ms> end`;
 *                         KEY as below (A, 1, SPACE, ESC ...). With ZEROWAVE_FILM=<dir>, every frame too, 30 a
 *                         second, into <dir>/f00000.ppm ... (the README's film is made of them: tools/film.py)
 *   zerowave --deck-film <script> <dir>
 *                         the deck, played from a script of `<ms> tap <KEY>` lines, filmed the same way
 * The synths are in <root>/mods/<synth>.so, their cards in <root>/cards; root is ZEROWAVE_ROOT, or where this program is. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include "zw.h"

static const char *const KEY_NAMES[K_COUNT] = {
    "", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "BKSP",
    "SYM", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P",
    "SHIFT", "A", "S", "D", "F", "G", "H", "J", "K", "L", "ENTER",
    "FN", "CTRL", "ALT", "Z", "X", "C", "V", "B", "N", "M", "SPACE",
    "ESC", "TAB", "UP", "DOWN", "LEFT", "RIGHT", "VOLUP", "VOLDN", "F1", "F2", "F3", "F4", "HELP"};

static char root[PATH_MAX], self[PATH_MAX];
static uint16_t screen[ZW_W * ZW_H];

static void find_root(const char *argv0)
{
    char exe[PATH_MAX], *slash;
    const char *env = getenv("ZEROWAVE_ROOT");
    if (env && *env) {
        snprintf(root, sizeof root, "%s", env);
    }
#ifdef __APPLE__
    {
        uint32_t size = sizeof exe;
        if (_NSGetExecutablePath(exe, &size) || !realpath(exe, self))
            snprintf(self, sizeof self, "%s", argv0);
    }
#else
    if (!realpath("/proc/self/exe", self))
        snprintf(self, sizeof self, "%s", argv0);
#endif
    if (!root[0]) {
        snprintf(exe, sizeof exe, "%s", self);
        slash = strrchr(exe, '/');
        if (slash)
            *slash = 0;
        snprintf(root, sizeof root, "%s", slash ? exe : ".");
    }
}

static int open_synth(const char *id, card_t *c)
{
    char path[PATH_MAX + 64];
    card_load(root, id, c);
    snprintf(path, sizeof path, "%s/mods/%s.so", root, id);
    return host_open(path, id);
}

/* ---- headless: time is the sound's */
static uint64_t frames_done;
static uint32_t render_ms(void) { return (uint32_t)(frames_done * 1000u / ZW_FS); }

static void write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    int i;
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", ZW_W, ZW_H);
    for (i = 0; i < ZW_W * ZW_H; i++) {
        uint16_t p = screen[i];
        uint8_t rgb[3] = {(uint8_t)((p >> 11) * 255 / 31), (uint8_t)((p >> 5 & 63) * 255 / 63),
                          (uint8_t)((p & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void wav_header(FILE *f, uint32_t frames)
{
    uint32_t data = frames * 4u, v;
    uint16_t s;
    fwrite("RIFF", 1, 4, f); v = 36u + data; fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
    s = 1; fwrite(&s, 2, 1, f); s = 2; fwrite(&s, 2, 1, f);
    v = ZW_FS; fwrite(&v, 4, 1, f); v = ZW_FS * 4u; fwrite(&v, 4, 1, f);
    s = 4; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
}

static int key_named(const char *s)
{
    int k;
    for (k = 1; k < K_COUNT; k++)
        if (!strcmp(KEY_NAMES[k], s))
            return k;
    return K_NONE;
}

/* ZEROWAVE_FILM: the screen as it is shown, 30 frames a second of the sound's time */
static const char *film_dir;
static unsigned film_n;
static void film_frame(void)
{
    char path[PATH_MAX + 32];
    snprintf(path, sizeof path, "%s/f%05u.ppm", film_dir, film_n++);
    write_ppm(path);
}

static void render_block(FILE *out, int16_t *buf, uint32_t *next_draw)
{
    host_render(buf, ZW_BLOCK);
    fwrite(buf, 2, ZW_BLOCK * 2, out);
    frames_done += ZW_BLOCK;
    shell_tick(render_ms());
    if (render_ms() >= *next_draw) {
        host_draw(0);
        *next_draw = render_ms() + 16u;
    }
    while (film_dir && (uint64_t)film_n * 1000u < (uint64_t)render_ms() * 30u) {
        shell_paint(screen, render_ms());
        film_frame();
    }
}

static int render(const char *id, const char *script, const char *wav, const char *shots)
{
    card_t *c = calloc(1, sizeof *c);
    FILE *in = fopen(script, "r"), *out = fopen(wav, "wb");
    char line[256];
    uint32_t next_draw = 0;
    int16_t buf[ZW_BLOCK * 2];
    if (!in || !out) {
        fprintf(stderr, "zerowave: cannot open %s or %s\n", script, wav);
        return 1;
    }
    host_set_clock(render_ms);
    film_dir = getenv("ZEROWAVE_FILM");
    if (film_dir && !*film_dir)
        film_dir = 0;
    if (open_synth(id, c))
        return 1;
    shell_open(c);
    host_draw(1);
    wav_header(out, 0);
    while (fgets(line, sizeof line, in)) {
        unsigned at;
        char what[16] = "", arg[64] = "";
        if (line[0] == '#' || sscanf(line, "%u %15s %63s", &at, what, arg) < 2)
            continue;
        while (render_ms() < at)                /* the sound up to the event, the screen drawn as the main loop would */
            render_block(out, buf, &next_draw);
        if (!strcmp(what, "down") || !strcmp(what, "tap"))
            shell_key(key_named(arg), 1);
        if (!strcmp(what, "up"))
            shell_key(key_named(arg), 0);
        if (!strcmp(what, "tap")) {             /* held as long as a finger does, the sound going on meanwhile */
            uint32_t until = render_ms() + 120u;
            while (render_ms() < until)
                render_block(out, buf, &next_draw);
            shell_key(key_named(arg), 0);
        }
        if (!strcmp(what, "shot") && shots) {
            char path[PATH_MAX + 80];
            host_draw(0);
            shell_paint(screen, render_ms());
            snprintf(path, sizeof path, "%s/%s.ppm", shots, arg);
            write_ppm(path);
        }
        if (!strcmp(what, "midi")) {            /* `<ms> midi 90 3c 64`: a channel message, as from a MIDI keyboard */
            unsigned st = 0, d1 = 0, d2 = 0;
            const hb_module_t *m = host_mod();
            sscanf(line, "%*u %*s %x %x %x", &st, &d1, &d2);
            host_lock();
            if (m->midi)
                m->midi(st, d1, d2);
            else if ((st & 0xE0u) == 0x80u && m->note)
                m->note(st & 15u, d1, (st & 0xF0u) == 0x90u ? d2 : 0u);
            else if ((st & 0xF0u) == 0xB0u && m->cc)
                m->cc(st & 15u, d1, d2);
            host_unlock();
        }
        if (!strcmp(what, "end"))
            break;
    }
    fseek(out, 0, SEEK_SET);
    wav_header(out, (uint32_t)frames_done);
    fclose(out);
    fclose(in);
    printf("%s: %.1f s rendered\n", id, (double)frames_done / ZW_FS);
    return 0;
}

/* ---- on a screen */
static void audio(int16_t *lr, uint32_t frames) { host_render(lr, frames); }

static int play(const char *id)
{
    card_t *c = calloc(1, sizeof *c);
    uint32_t last_draw = 0;
    int key, down, first = 1;
    if (plat_init(c ? id : "zerowave") || open_synth(id, c))
        return 1;
    shell_open(c);
    if (plat_audio(audio))
        fprintf(stderr, "zerowave: no sound\n");
    for (;;) {
        uint32_t ms = plat_ms();
        while (plat_poll(&key, &down)) {
            if (key == K_COUNT) {
                plat_quit();
                return 0;
            }
            shell_key(key, down);
        }
        shell_tick(ms);
        if (shell_wants_library()) {
            const hb_module_t *m = host_mod();
            host_lock();
            if (m->release)                     /* its notes cut, its settings kept, as when fm1-dock switches */
                m->release();
            host_unlock();
            plat_quit();
            plat_exec(self, 0);
            return 1;
        }
        if (first || ms - last_draw >= 16u) {
            host_draw(first);
            first = 0;
            shell_paint(screen, ms);
            plat_present(screen);
            last_draw = ms;
        }
        usleep(2000);
    }
}

static int deck(void)
{
    int key, down;
    if (plat_init("zerowave"))
        return 1;
    library_open(root);
    for (;;) {
        const char *pick;
        while (plat_poll(&key, &down)) {
            if (key == K_COUNT) {
                plat_quit();
                return 0;
            }
            library_key(key, down);
        }
        if ((pick = library_chosen())) {
            plat_quit();
            if (!*pick)
                return 0;
            plat_exec(self, pick);
            return 1;
        }
        library_paint(screen, plat_ms());
        plat_present(screen);
        usleep(16000);
    }
}

static int deck_film(const char *script, const char *dir)
{
    FILE *in = fopen(script, "r");
    char line[128];
    uint32_t t = 0;
    if (!in)
        return 1;
    film_dir = dir;
    library_open(root);
    while (fgets(line, sizeof line, in)) {
        unsigned at;
        char what[16] = "", arg[32] = "";
        if (line[0] == '#' || sscanf(line, "%u %15s %31s", &at, what, arg) < 2)
            continue;
        for (; t < at; t += 1000u / 30u) {
            library_paint(screen, t + 1000u);
            film_frame();
        }
        if (!strcmp(what, "tap")) {
            library_key(key_named(arg), 1);
            library_key(key_named(arg), 0);
        }
        if (!strcmp(what, "end"))
            break;
    }
    fclose(in);
    return 0;
}

int main(int argc, char **argv)
{
    find_root(argv[0]);
    if (argc >= 5 && !strcmp(argv[1], "--render"))
        return render(argv[2], argv[3], argv[4], argc > 5 ? argv[5] : 0);
    if (argc >= 4 && !strcmp(argv[1], "--deck-film"))
        return deck_film(argv[2], argv[3]);
    if (argc >= 3 && !strcmp(argv[1], "--deck-shot")) {   /* the deck as it opens, into a PPM */
        library_open(root);
        library_paint(screen, 1000);
        write_ppm(argv[2]);
        return 0;
    }
    if (argc >= 2 && argv[1][0] != '-')
        return play(argv[1]);
    if (argc >= 2) {
        fprintf(stderr, "usage: zerowave [synth] | --render synth script out.wav [shots]\n");
        return 2;
    }
    return deck();
}
