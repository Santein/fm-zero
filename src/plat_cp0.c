/* SPDX-License-Identifier: GPL-3.0-only */
/* Zerowave on the CardputerZero (Linux on its Raspberry Pi CM0): the screen through fbdev (/dev/fb0, the ST7789's
 * 320 x 170; 16 or 32 bits a pixel, either way round), the keyboard through evdev (every input device with letter
 * keys), the sound through ALSA from a thread of its own, 256 frames a period as the FM-1 renders them.
 *
 * Zerowave is meant to be started by the launcher (APPLaunch), which shares the keyboard with the program it starts
 * and pauses itself meanwhile: then the keyboard is not grabbed. Started any other way (over ssh), the launcher would
 * go on behind it, taking the keys too and, seeing none, turning the screen off: ZEROWAVE_GRAB=1 grabs the keyboard,
 * and either way the backlight is kept on while Zerowave runs and put back as it was when it ends.
 *   ZEROWAVE_FB=/dev/fbN       another framebuffer        ZEROWAVE_PCM=hw:0,0   another ALSA device
 *   ZEROWAVE_KEYS=1            print every key code read (to learn a keyboard)    ZEROWAVE_GRAB=1   grab it */
#include <alsa/asoundlib.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "zw.h"

static int fb_fd = -1, fb_rot;
static uint8_t *fb_mem;
static size_t fb_size;
static struct fb_var_screeninfo vi;
static struct fb_fix_screeninfo fi;
static int kbd[8], n_kbd;
static int show_keys, grab;
#define BACKLIGHT "/sys/class/backlight/backlight/brightness"
static int light_was = -1;                      /* the backlight as Zerowave found it */
static uint32_t light_checked;

static int light_read(void)
{
    FILE *f = fopen(BACKLIGHT, "r");
    int v = -1;
    if (f) {
        if (fscanf(f, "%d", &v) != 1)
            v = -1;
        fclose(f);
    }
    return v;
}
static void light_write(int v)
{
    FILE *f = fopen(BACKLIGHT, "w");
    if (f) {
        fprintf(f, "%d", v);
        fclose(f);
    }
}
/* the screen stays lit while Zerowave runs: whatever turns it off (an idle timer) is undone within a second */
static void light_keep(void)
{
    uint32_t now = plat_ms();
    if (now - light_checked < 1000u)
        return;
    light_checked = now;
    if (light_read() == 0)
        light_write(light_was > 0 ? light_was : 100);
}

static int open_fb(void)
{
    const char *path = getenv("ZEROWAVE_FB") ? getenv("ZEROWAVE_FB") : "/dev/fb0";
    if ((fb_fd = open(path, O_RDWR)) < 0 || ioctl(fb_fd, FBIOGET_VSCREENINFO, &vi) ||
        ioctl(fb_fd, FBIOGET_FSCREENINFO, &fi)) {
        fprintf(stderr, "zerowave: %s: %s\n", path, strerror(errno));
        return -1;
    }
    fb_rot = vi.xres < vi.yres;                 /* a panel set up portrait: we turn the card */
    fb_size = (size_t)fi.line_length * vi.yres_virtual;
    fb_mem = mmap(0, fb_size, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == MAP_FAILED) {
        fprintf(stderr, "zerowave: mmap %s: %s\n", path, strerror(errno));
        return -1;
    }
    fprintf(stderr, "zerowave: %s %ux%u, %u bits%s\n", path, vi.xres, vi.yres, vi.bits_per_pixel,
            fb_rot ? ", turned" : "");
    return 0;
}

static int has_key(int fd, int code)
{
    uint8_t bits[KEY_MAX / 8 + 1];
    memset(bits, 0, sizeof bits);
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof bits), bits) < 0)
        return 0;
    return bits[code / 8] >> (code % 8) & 1;
}

static void open_keys(void)
{
    DIR *d = opendir("/dev/input");
    struct dirent *e;
    if (!d)
        return;
    while ((e = readdir(d)) && n_kbd < 8) {
        char path[300];
        int fd;
        if (strncmp(e->d_name, "event", 5))
            continue;
        snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
        if ((fd = open(path, O_RDONLY | O_NONBLOCK)) < 0)
            continue;
        if (has_key(fd, KEY_A) && has_key(fd, KEY_Z)) {
            char name[128] = "";
            ioctl(fd, EVIOCGNAME(sizeof name), name);
            if (grab && ioctl(fd, EVIOCGRAB, 1))
                fprintf(stderr, "zerowave: %s is grabbed by another program\n", path);
            fprintf(stderr, "zerowave: keys from %s (%s)%s\n", path, name, grab ? ", grabbed" : "");
            kbd[n_kbd++] = fd;
        } else
            close(fd);
    }
    closedir(d);
}

int plat_init(const char *title)
{
    (void)title;
    show_keys = getenv("ZEROWAVE_KEYS") != 0;
    grab = getenv("ZEROWAVE_GRAB") != 0;
    light_was = light_read();
    if (light_was == 0)
        light_write(100);
    open_keys();
    if (!n_kbd)
        fprintf(stderr, "zerowave: no keyboard found in /dev/input (is this user in the input group?)\n");
    return open_fb();
}

void plat_quit(void)
{
    int i;
    if (light_was >= 0)
        light_write(light_was > 0 ? light_was : 100);
    for (i = 0; i < n_kbd; i++) {
        if (grab)
            ioctl(kbd[i], EVIOCGRAB, 0);
        close(kbd[i]);
    }
    n_kbd = 0;
    if (fb_mem && fb_mem != MAP_FAILED)
        munmap(fb_mem, fb_size);
    fb_mem = 0;
    if (fb_fd >= 0)
        close(fb_fd);
    fb_fd = -1;
}

void plat_present(const uint16_t *src)
{
    int x, y;
    unsigned bpp = vi.bits_per_pixel;
    if (!fb_mem)
        return;
    for (y = 0; y < ZW_H; y++)
        for (x = 0; x < ZW_W; x++) {
            uint16_t p = src[y * ZW_W + x];
            unsigned dx = fb_rot ? (unsigned)(ZW_H - 1 - y) : (unsigned)x, dy = fb_rot ? (unsigned)x : (unsigned)y;
            uint8_t *d;
            if (dx >= vi.xres || dy >= vi.yres)
                continue;
            d = fb_mem + (size_t)(dy + vi.yoffset) * fi.line_length + (size_t)(dx + vi.xoffset) * (bpp / 8u);
            if (bpp == 16)
                *(uint16_t *)d = p;
            else if (bpp == 32) {
                uint32_t r = (p >> 11) * 255u / 31u, g = (p >> 5 & 63u) * 255u / 63u, b = (p & 31u) * 255u / 31u;
                *(uint32_t *)d = r << vi.red.offset | g << vi.green.offset | b << vi.blue.offset |
                                 (vi.transp.length ? 0xFFu << vi.transp.offset : 0u);
            }
        }
}

static int key_of(int code)
{
    switch (code) {
    case KEY_1: return K_1; case KEY_2: return K_2; case KEY_3: return K_3; case KEY_4: return K_4;
    case KEY_5: return K_5; case KEY_6: return K_6; case KEY_7: return K_7; case KEY_8: return K_8;
    case KEY_9: return K_9; case KEY_0: return K_0; case KEY_BACKSPACE: return K_BKSP;
    case KEY_Q: return K_Q; case KEY_W: return K_W; case KEY_E: return K_E; case KEY_R: return K_R;
    case KEY_T: return K_T; case KEY_Y: return K_Y; case KEY_U: return K_U; case KEY_I: return K_I;
    case KEY_O: return K_O; case KEY_P: return K_P;
    case KEY_LEFTSHIFT: case KEY_RIGHTSHIFT: return K_SHIFT;
    case KEY_A: return K_A; case KEY_S: return K_S; case KEY_D: return K_D; case KEY_F: return K_F;
    case KEY_G: return K_G; case KEY_H: return K_H; case KEY_J: return K_J; case KEY_K: return K_K;
    case KEY_L: return K_L; case KEY_ENTER: case KEY_KPENTER: return K_ENTER;
    case KEY_DVD: case KEY_FN: return K_FN;
    case KEY_LEFTCTRL: case KEY_RIGHTCTRL: return K_CTRL;
    case KEY_LEFTALT: return K_ALT;
    case KEY_CD: return K_SYM;                  /* (the driver keeps SYM and FN as layers: in case one comes through) */
    case KEY_Z: return K_Z; case KEY_X: return K_X; case KEY_C: return K_C; case KEY_V: return K_V;
    case KEY_B: return K_B; case KEY_N: return K_N; case KEY_M: return K_M; case KEY_SPACE: return K_SPACE;
    case KEY_ESC: return K_ESC; case KEY_TAB: return K_TAB;
    case KEY_UP: return K_UP; case KEY_DOWN: return K_DOWN; case KEY_LEFT: return K_LEFT; case KEY_RIGHT: return K_RIGHT;
    case KEY_VOLUMEUP: return K_VOLUP; case KEY_VOLUMEDOWN: return K_VOLDN;
    case KEY_F1: return K_F1; case KEY_F2: return K_F2; case KEY_F3: return K_F3; case KEY_F4: return K_F4;
    case KEY_HELP: return K_HELP;
    default: return K_NONE;
    }
}

int plat_poll(int *key, int *down)
{
    int i;
    light_keep();
    for (i = 0; i < n_kbd; i++) {
        struct input_event ev;
        while (read(kbd[i], &ev, sizeof ev) == (ssize_t)sizeof ev) {
            int k;
            if (ev.type != EV_KEY || ev.value == 2)      /* (2: the keyboard's own repeat) */
                continue;
            k = key_of(ev.code);
            if (show_keys)
                fprintf(stderr, "zerowave: key code %d %s -> %d\n", ev.code, ev.value ? "down" : "up", k);
            if (k == K_NONE)
                continue;
            *key = k;
            *down = ev.value != 0;
            return 1;
        }
    }
    return 0;
}

/* ---- the sound */
static plat_audio_fn pull;
static snd_pcm_t *pcm;

static void *audio_thread(void *arg)
{
    static int16_t buf[ZW_BLOCK * 2];
    struct sched_param sp = {.sched_priority = 50};
    (void)arg;
    pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);   /* (if this user may: else as it is) */
    for (;;) {
        snd_pcm_sframes_t r;
        pull(buf, ZW_BLOCK);
        r = snd_pcm_writei(pcm, buf, ZW_BLOCK);
        if (r < 0)
            snd_pcm_recover(pcm, (int)r, 1);
    }
    return 0;
}

int plat_audio(plat_audio_fn fn)
{
    const char *dev = getenv("ZEROWAVE_PCM") ? getenv("ZEROWAVE_PCM") : "default";
    snd_pcm_hw_params_t *hw;
    snd_pcm_uframes_t period = ZW_BLOCK, buffer = ZW_BLOCK * 4;
    unsigned rate = ZW_FS;
    pthread_t t;
    int err;
    pull = fn;
    if ((err = snd_pcm_open(&pcm, dev, SND_PCM_STREAM_PLAYBACK, 0)) < 0) {
        fprintf(stderr, "zerowave: ALSA %s: %s\n", dev, snd_strerror(err));
        return -1;
    }
    snd_pcm_hw_params_alloca(&hw);
    snd_pcm_hw_params_any(pcm, hw);
    snd_pcm_hw_params_set_access(pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED);
    snd_pcm_hw_params_set_format(pcm, hw, SND_PCM_FORMAT_S16_LE);
    snd_pcm_hw_params_set_channels(pcm, hw, 2);
    snd_pcm_hw_params_set_rate_near(pcm, hw, &rate, 0);
    snd_pcm_hw_params_set_period_size_near(pcm, hw, &period, 0);
    snd_pcm_hw_params_set_buffer_size_near(pcm, hw, &buffer);
    if ((err = snd_pcm_hw_params(pcm, hw)) < 0) {
        fprintf(stderr, "zerowave: ALSA %s: %s\n", dev, snd_strerror(err));
        return -1;
    }
    fprintf(stderr, "zerowave: sound on %s, %u Hz, %lu frames a period, %lu buffered\n", dev, rate,
            (unsigned long)period, (unsigned long)buffer);
    return pthread_create(&t, 0, audio_thread, 0);
}

uint32_t plat_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u);
}

void plat_exec(const char *self, const char *arg)
{
    char *argv[3] = {(char *)self, (char *)arg, 0};
    execv(self, argv);
    perror("zerowave");
}
