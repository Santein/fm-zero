/* SPDX-License-Identifier: GPL-3.0-only */
/* Zerowave on a computer (SDL3): the card in a window three times its size, the computer's keyboard as the
 * CardputerZero's, by position (the keys where they are on a US keyboard, whatever the layout): the letters, the
 * digits, BACKSPACE ENTER TAB ESC SPACE as they are; SHIFT CTRL as they are; ALT is Option, FN is Command, and the key
 * left of 1 (` or <) is fn + H, the key map; the arrows and F1-F4 as fn + F X Z C and fn + 1-4 send them on the device. */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "zw.h"

#define SCALE 3
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static SDL_AudioStream *stream;
static plat_audio_fn pull;

int plat_init(const char *title)
{
    char t[96];
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fprintf(stderr, "zerowave: %s\n", SDL_GetError());
        return -1;
    }
    snprintf(t, sizeof t, "Zerowave · %s", title);
    if (!SDL_CreateWindowAndRenderer(t, ZW_W * SCALE, ZW_H * SCALE, 0, &win, &ren))
        return -1;
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, ZW_W, ZW_H);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    return 0;
}

void plat_quit(void)
{
    if (stream)
        SDL_DestroyAudioStream(stream);
    stream = 0;
    SDL_Quit();
}

static void SDLCALL feed(void *u, SDL_AudioStream *s, int want, int total)
{
    static int16_t buf[1024 * 2];
    (void)u;
    (void)total;
    while (want > 0) {
        int frames = want / 4 > 1024 ? 1024 : want / 4;
        if (frames <= 0)
            frames = 1;
        pull(buf, (uint32_t)frames);
        SDL_PutAudioStreamData(s, buf, frames * 4);
        want -= frames * 4;
    }
}

int plat_audio(plat_audio_fn fn)
{
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, ZW_FS};
    pull = fn;
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "256");
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, 0);
    if (!stream)
        return -1;
    return SDL_ResumeAudioStreamDevice(stream) ? 0 : -1;
}

void plat_present(const uint16_t *fb)
{
    SDL_UpdateTexture(tex, 0, fb, ZW_W * 2);
    SDL_RenderTexture(ren, tex, 0, 0);
    SDL_RenderPresent(ren);
}

static int key_of(SDL_Scancode sc)
{
    static const struct { SDL_Scancode sc; int k; } M[] = {
        {SDL_SCANCODE_1, K_1}, {SDL_SCANCODE_2, K_2}, {SDL_SCANCODE_3, K_3}, {SDL_SCANCODE_4, K_4},
        {SDL_SCANCODE_5, K_5}, {SDL_SCANCODE_6, K_6}, {SDL_SCANCODE_7, K_7}, {SDL_SCANCODE_8, K_8},
        {SDL_SCANCODE_9, K_9}, {SDL_SCANCODE_0, K_0}, {SDL_SCANCODE_BACKSPACE, K_BKSP},
        {SDL_SCANCODE_GRAVE, K_HELP}, {SDL_SCANCODE_NONUSBACKSLASH, K_HELP},
        {SDL_SCANCODE_Q, K_Q}, {SDL_SCANCODE_W, K_W}, {SDL_SCANCODE_E, K_E}, {SDL_SCANCODE_R, K_R},
        {SDL_SCANCODE_T, K_T}, {SDL_SCANCODE_Y, K_Y}, {SDL_SCANCODE_U, K_U}, {SDL_SCANCODE_I, K_I},
        {SDL_SCANCODE_O, K_O}, {SDL_SCANCODE_P, K_P},
        {SDL_SCANCODE_LSHIFT, K_SHIFT}, {SDL_SCANCODE_RSHIFT, K_SHIFT},
        {SDL_SCANCODE_A, K_A}, {SDL_SCANCODE_S, K_S}, {SDL_SCANCODE_D, K_D}, {SDL_SCANCODE_F, K_F},
        {SDL_SCANCODE_G, K_G}, {SDL_SCANCODE_H, K_H}, {SDL_SCANCODE_J, K_J}, {SDL_SCANCODE_K, K_K},
        {SDL_SCANCODE_L, K_L}, {SDL_SCANCODE_RETURN, K_ENTER},
        {SDL_SCANCODE_LGUI, K_FN}, {SDL_SCANCODE_RGUI, K_FN}, {SDL_SCANCODE_LCTRL, K_CTRL},
        {SDL_SCANCODE_RCTRL, K_CTRL}, {SDL_SCANCODE_LALT, K_ALT}, {SDL_SCANCODE_RALT, K_ALT},
        {SDL_SCANCODE_Z, K_Z}, {SDL_SCANCODE_X, K_X}, {SDL_SCANCODE_C, K_C}, {SDL_SCANCODE_V, K_V},
        {SDL_SCANCODE_B, K_B}, {SDL_SCANCODE_N, K_N}, {SDL_SCANCODE_M, K_M}, {SDL_SCANCODE_SPACE, K_SPACE},
        {SDL_SCANCODE_ESCAPE, K_ESC}, {SDL_SCANCODE_TAB, K_TAB},
        {SDL_SCANCODE_UP, K_UP}, {SDL_SCANCODE_DOWN, K_DOWN}, {SDL_SCANCODE_LEFT, K_LEFT},
        {SDL_SCANCODE_RIGHT, K_RIGHT}, {SDL_SCANCODE_F1, K_F1}, {SDL_SCANCODE_F2, K_F2}, {SDL_SCANCODE_F3, K_F3},
        {SDL_SCANCODE_F4, K_F4}};
    unsigned i;
    for (i = 0; i < sizeof M / sizeof M[0]; i++)
        if (M[i].sc == sc)
            return M[i].k;
    return K_NONE;
}

int plat_poll(int *key, int *down)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) {
            *key = K_COUNT;
            *down = 1;
            return 1;
        }
        if ((e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_KEY_UP) && !e.key.repeat) {
            int k = key_of(e.key.scancode);
            if (k == K_NONE)
                continue;
            if (k == K_Q && e.type == SDL_EVENT_KEY_DOWN && (e.key.mod & SDL_KMOD_GUI)) {   /* Cmd-Q: as a Mac quits */
                *key = K_COUNT;
                *down = 1;
                return 1;
            }
            *key = k;
            *down = e.type == SDL_EVENT_KEY_DOWN;
            return 1;
        }
    }
    return 0;
}

uint32_t plat_ms(void) { return (uint32_t)SDL_GetTicks(); }

void plat_exec(const char *self, const char *arg)
{
    char *argv[3] = {(char *)self, (char *)arg, 0};
    execv(self, argv);
    perror("zerowave");
}
