/* SPDX-License-Identifier: GPL-3.0-only */
/* BOLLICINE: a table of glasses for fm1-dock, made for Emuwave, after an idea left in a comment: a row of wine glasses
 * (a tap is the clink of a spoon, a key held makes the rim sing, bending the pitch down pours water in) and a heavy
 * whisky tumbler with one ice cube (let the bend go and the cube slides back with a clack; a whole beat on the ice).
 *
 * Six glasses, each its own model and its own picture: WINE, ROCKS, FLUTE, ARMONICA, BOTTLE, CHANDELIER. A voice is a
 * struck body (five decaying modes) and a rubbed one (a sine with its harmonics, the finger's beating and its noise).
 * Ice, bubbles, crystals, drips and the drums are "pings", single decaying modes, from one pool.
 *
 * The panel (HB_F_PANEL: all of it ours; HOME held 1.5 s opens fm1-dock's list):
 *   keys          tap: the clink; held: the rim sings
 *   SCL (SEL)     held: the pitch bends down, the water pours in; let go: it comes back, and the ice cube slides
 *   PRESETS       the sound          ALGORITHM  RUB        SELECT  WATER, poured in to stay, a semitone a click
 *   KNOB1..4      the page's: HOME GLASS, EDIT RIM, LFO WATER, ENV ICE, FX ROOM, SEQ BEAT, ARP ARP, GLO TOUCH
 *   PLAY          the beat and the loop, on / off
 *   REC           a loop: the first note starts it, REC closes it on the bar and goes on overdubbing; held: empty it
 *   OCT- OCT+     the octave         SAVE       the sound, into a USER slot
 * MIDI in: notes, ch 10 the drums, the pitch wheel (the water), CC 1 the rub, CC 7, CC 64, PC, start / stop, clock.
 * MIDI out: what is played on ch 1, the drums on ch 4.
 *
 * All the music's state lives in render(): the main loop only sends it events. Floats, no double, no libm. */
#include <stdint.h>
#include "hb_module.h"
#include "sounds.h"

#define SR 44100.0f
#define BLK 16u
#define FI static inline __attribute__((always_inline))
#define FLUSH(x) do { if ((x) < 1e-15f && (x) > -1e-15f) (x) = 0.0f; } while (0)
#define PPQ 96u
#define BAR (4u * PPQ)

/* ------------------------------------------------------------------------------------------------ the settings */
#define N_USER 8u
#define N_PRE (N_SND + N_USER)
#define SET_MAGIC 0x31434E43u                   /* "CNC1" */
#define BANK_MAGIC 0x31424E43u
static struct {
    uint32_t magic;
    uint8_t preset, water, next, page, g[4];          /* water: semitones poured to stay; g: page TOUCH, for every sound */
    int8_t oct;
    patch_t p;
} set;
static struct { uint32_t magic; uint8_t has[N_USER]; patch_t p[N_USER]; } bank;
#define P set.p

/* ------------------------------------------------------------------------------------------------ small maths */
typedef union { float f; int32_t i; } fu_t;
FI float fexp2(float x)
{
    int32_t ip;
    float fr, p;
    fu_t u;
    if (x < -30.0f) return 0.0f;
    if (x > 30.0f) x = 30.0f;
    ip = (int32_t)x;
    if ((float)ip > x) ip--;
    fr = x - (float)ip;
    p = 1.0f + fr * (0.6931472f + fr * (0.2402265f + fr * (0.0555041f + fr * 0.0096181f)));
    u.f = p;
    u.i += (int32_t)((uint32_t)ip << 23);
    return u.f;
}
FI float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
FI int32_t clampi(int32_t x, int32_t lo, int32_t hi) { return x < lo ? lo : x > hi ? hi : x; }
FI float fabsf_(float x) { return x < 0.0f ? -x : x; }
FI float softc(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
FI float wrap1(float t) { return t >= 1.0f ? t - 1.0f : t; }
static float sin1(float t)                      /* sin(2 pi t), t in [0, 1) */
{
    float x, x2, s = 1.0f;
    if (t >= 0.5f) { t -= 0.5f; s = -1.0f; }
    if (t > 0.25f) t = 0.5f - t;
    x = t * 6.2831853f; x2 = x * x;
    return s * x * (1.0f - x2 * (0.16666667f - x2 * (0.0083333333f - x2 * (0.00019841270f - x2 * 2.7557319e-6f))));
}
FI float cos1(float t) { return sin1(wrap1(t + 0.25f)); }
FI float em1(float x)                           /* 1 - e^-x, by its series when x is small */
{
    if (x < 0.1f) return x * (1.0f - x * (0.5f - x * 0.1666667f));
    return 1.0f - fexp2(-1.442695f * x);
}
FI float kblk(float sec) { return sec < 0.0004f ? 1.0f : em1((float)BLK / (sec * SR)); }
FI float kdec(float t60) { return 1.0f - em1(6.9078f / (t60 * SR)); }      /* a sample's factor, -60 dB in t60 s */
static uint32_t rseed = 20261227u;
FI uint32_t rnd(void) { rseed = rseed * 1664525u + 1013904223u; return rseed >> 8; }
FI float rndf(void) { return (float)rnd() * (1.0f / 16777216.0f); }
FI float vnoise(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return (float)(int32_t)*s * (1.0f / 2147483648.0f); }
FI float note_hz(float n) { return 440.0f * fexp2((n - 69.0f) * (1.0f / 12.0f)); }

/* ------------------------------------------------------------------------------------------------ state */
static const hb_host_t *H;
static volatile uint32_t rev_ctr, rev_seen = ~0u;
static struct {                                 /* what render() works with: derived from the settings, once a change */
    const glass_t *g;
    uint32_t gl, kit, beat, arp, div, oct;
    float bpm, gm[NM], t60[NM], rub, ksw, krel, after, fam, fvib, h2, h3, nz, click;
    float bend, pour, slosh, drips, ice, isz, swirl, clack, room, fb, damp, echo, chor, bvol, swing, gate, tune, velo, lev;
} D;

enum { EV_ON = 1, EV_OFF, EV_ALLOFF, EV_PLAY, EV_REC, EV_ERASE, EV_PED, EV_DRUM, EV_SOUND, EV_ARP, EV_TOAST };
static struct { uint8_t k, a, b, pad; } evq[64];
static volatile uint32_t evw, evr;
static void push(uint32_t k, uint32_t a, uint32_t b)
{
    uint32_t w = evw;
    if (w - evr >= 64u) return;
    evq[w & 63u].k = (uint8_t)k; evq[w & 63u].a = (uint8_t)a; evq[w & 63u].b = (uint8_t)b;
    evw = w + 1u;
}
static struct { uint8_t s, a, b, pad; } moq[128];              /* MIDI out, sent from the main loop */
static volatile uint32_t mow, mor;
static void mout(uint32_t s, uint32_t a, uint32_t b)
{
    uint32_t w = mow;
    if (w - mor >= 128u) return;
    moq[w & 127u].s = (uint8_t)s; moq[w & 127u].a = (uint8_t)a; moq[w & 127u].b = (uint8_t)b;
    mow = w + 1u;
}

/* the glasses sounding */
#define NV 10u
#define NOEV 0xFFFFu
typedef struct {
    float x[NM], y[NM], c[NM], s[NM];           /* each mode a turning, shrinking arrow */
    float sx, sy, sc, ss, env, ph, n1, n2, nf;  /* the rubbed rim: an arrow that keeps its length; the noise's filter */
    float vel, note, pit, gl, gr, on, el;          /* on: seconds since the hit */
    int32_t gate;                               /* samples to its own end; -1: until its key lets go */
    uint32_t age, rev;
    uint16_t ev;
    uint8_t stage, key, loop, tick;             /* stage 0 off, 1 held, 2 let go */
} voice_t;
static voice_t vo[NV];
static uint32_t age_ctr, vseed = 77u;
static volatile float wheel_bend, wheel_rub, chvol = 1.0f;
static volatile uint32_t pour_btn;

/* the keys held (128 of them, so that none is ever forgotten), and those the pedal keeps */
static uint32_t held_b[4], ped_b[4], ped, n_held;
static uint8_t held_v[128];
#define BIT(m, n) (((m)[(n) >> 5] >> ((n) & 31u)) & 1u)

/* the pings: ice, bubbles, crystals, drips, drums */
#define NP 20u
typedef struct { float x, y, c, s, k, f, df; int32_t wait; uint8_t on, side; } ping_t;
static ping_t pg[NP];

/* the noises of the drums and of the table: a burst through a filter */
enum { NZ_SN, NZ_HT, NZ_ICE, N_NZ };
static struct { float env, k, f, q, s1, s2, gl, gr; } nz[N_NZ];

/* the water and the cube */
static float bend_pos, bend_vel, sl_x, sl_v, water_cur, cube_q = -1.0f, cube_v, drip_t, swirl_t, fizz_t, wind_t;

/* the clock: ticks of a 96th of a beat */
static float tph, tick_s = 230.0f;
static volatile uint32_t run, drums_on;
static uint32_t bt = ~0u, sample_ctr, clk_seen, clk_last, now_t;
static int32_t beat_wait;                       /* samples to a swung step */
static uint32_t beat_next;
static volatile uint32_t clk_pend, clk_first;
/* the loop: notes and drums, with their lengths */
enum { L_EMPTY, L_ARM, L_REC, L_DUB, L_PLAY };
typedef struct { uint16_t t, dur; uint8_t kind, note, vel, pad; } lev_t;       /* kind 0 a note, 1 a drum; +128 skip once */
#define NLE 512u
#define MAXBAR 8u
static lev_t le[NLE];
static volatile uint32_t lst, lpos, llen, ln;
static uint32_t rec_t0[NV];
/* the arpeggio */
static uint32_t arp_t, arp_i;

/* what the screen shows: by pitch class */
static volatile float vis_hit[12], vis_sing[12], vis_peak, vis_fill, vis_tilt, vis_cube, vis_cubev, vis_swirl;
static volatile uint32_t vis_n[12], vis_drum, vis_clack, vis_beat;

/* ------------------------------------------------------------------------------------------------ derived */
static void derive(void)
{
    static const uint8_t DIV[6] = {96, 48, 32, 24, 16, 12};
    const uint8_t *v = P.v;
    const glass_t *g = &GLASS[P.glass];
    float hit = (float)v[P_HIT] * 0.01f, tone = (float)v[P_TONE] * 0.01f, ring = (float)v[P_RING] * 0.01f;
    uint32_t k;
    D.g = g; D.gl = P.glass; D.kit = P.kit;
    for (k = 0; k < NM; k++) {                  /* a felt spoon wakes the low modes, a steel one all of them */
        D.gm[k] = g->gain[k] * g->hgain * (0.35f + 0.75f * hit) * fexp2(-(float)k * ((1.0f - hit) * 1.7f + (0.5f - tone) * 1.6f));
        D.t60[k] = g->t60[k] * (0.12f + 2.2f * ring * ring + 0.4f * ring) * (1.0f - 0.10f * (1.0f - tone) * (float)k);
    }
    D.click = g->click * hit * hit * 1.6f;
    D.rub = (float)v[P_RUB] * 0.01f * g->sgain;
    D.ksw = kblk(0.02f + 1.6f * (float)v[P_SWELL] * (float)v[P_SWELL] * 0.0001f);
    D.after = (float)v[P_AFTER] * 0.01f * 0.9f;
    D.krel = kblk(0.03f + 1.8f * (float)v[P_REL] * (float)v[P_REL] * 0.0001f);
    D.fam = (float)v[P_FINGER] * 0.006f;
    D.fvib = (float)v[P_FINGER] * 0.0016f;
    D.h2 = g->h2 * (0.3f + 1.5f * tone); D.h3 = g->h3 * (0.1f + 2.0f * tone); D.nz = g->nz * (0.5f + tone);
    D.bend = (float)v[P_BEND];
    D.pour = kblk(0.012f + 0.5f * (float)v[P_POUR] * (float)v[P_POUR] * 0.0001f);
    D.slosh = (float)v[P_SLOSH] * 0.01f;
    D.drips = (float)v[P_DRIPS] * 0.01f;
    D.ice = (float)v[P_ICE] * 0.01f;
    D.isz = fexp2(0.9f - (float)v[P_SIZE] * 0.018f);
    D.swirl = v[P_SWIRL] ? 3.0f + 0.15f * (float)v[P_SWIRL] : 0.0f;
    D.clack = (float)v[P_CLACK] * 0.01f;
    D.room = (float)v[P_ROOM] * 0.01f; D.room *= D.room;
    D.fb = 0.52f + 0.42f * (float)v[P_RSIZE] * 0.01f;
    D.damp = 0.35f + 0.35f * tone;
    D.echo = (float)v[P_ECHO] * 0.01f;
    D.chor = (float)v[P_CHOR] * 0.01f;
    D.beat = v[P_BEAT];
    D.bpm = (float)v[P_BPM];
    D.bvol = (float)v[P_BVOL] * 0.01f;
    D.swing = (float)v[P_SWING] * 0.01f * 0.34f;            /* of a sixteenth's 24 ticks */
    D.arp = v[P_ARP];
    D.div = DIV[v[P_RATE]];
    D.oct = v[P_OCT] + 1u;
    D.gate = (float)v[P_GATE] * 0.01f;
    D.tune = ((float)set.g[0] - 50.0f) * 0.02f;
    D.velo = (float)set.g[2] * 0.01f;
    D.lev = (float)set.g[3] * 0.0125f;
}

/* ------------------------------------------------------------------------------------------------ the pings */
static ping_t *ping(float hz, float amp, float t60, float pan, int32_t wait)
{
    uint32_t i, pick = 0;
    float best = 1e9f, w;
    ping_t *p;
    if (hz > 17500.0f || hz < 20.0f || amp < 0.0003f) return 0;
    for (i = 0; i < NP; i++) {
        float a;
        if (!pg[i].on) { pick = i; break; }
        a = pg[i].wait > 0 ? 10.0f : (pg[i].x * pg[i].x + pg[i].y * pg[i].y);
        if (a < best) { best = a; pick = i; }
    }
    p = &pg[pick];
    w = hz * (1.0f / SR);
    p->k = kdec(t60); p->f = hz; p->df = 0.0f;
    p->c = cos1(w) * p->k; p->s = sin1(w) * p->k;
    p->x = amp; p->y = 0.0f;
    p->side = pan < -0.2f ? 0u : pan > 0.2f ? 2u : 1u;
    p->wait = wait; p->on = 1;
    return p;
}
static void ice(float v, float pitch, float pan)               /* the cube against the glass: a clack, two smaller after it */
{
    static const float R[5] = {1.0f, 1.52f, 2.17f, 2.94f, 4.11f}, A[5] = {0.8f, 1.0f, 0.7f, 0.45f, 0.25f},
                       T[5] = {0.10f, 0.075f, 0.05f, 0.035f, 0.025f};
    float f = 1050.0f * D.isz * pitch * (0.97f + 0.06f * rndf()), a = 0.26f * v;
    uint32_t i, n = v > 0.45f ? 5u : 3u;
    int32_t d = 700 + (int32_t)(rnd() % 700u);
    for (i = 0; i < n; i++) ping(f * R[i] * (0.985f + 0.03f * rndf()), a * A[i], T[i] * (0.7f + 0.6f * v), pan, 0);
    if (v > 0.3f) {
        ping(f * 1.55f, a * 0.36f, 0.05f, -pan, d);
        ping(f * 2.6f, a * 0.22f, 0.03f, -pan, d + 30);
        ping(f * 1.62f, a * 0.17f, 0.04f, pan, d + d * 3 / 5);
    }
    if (nz[NZ_ICE].env < v * 0.10f) { nz[NZ_ICE].env = v * 0.10f; nz[NZ_ICE].k = kdec(0.02f); nz[NZ_ICE].f = 0.55f; nz[NZ_ICE].q = 0.9f; nz[NZ_ICE].gl = nz[NZ_ICE].gr = 0.7f; }
    vis_clack++;
}

/* ------------------------------------------------------------------------------------------------ the drums */
enum { DR_K, DR_C, DR_S, DR_SS, DR_T, DR_O, DR_T2, DR_L, DR_X, DR_M, DR_XX, DR_H, N_DR };      /* a semitone each, from C */
static const uint8_t GM[N_DR] = {36, 37, 38, 40, 42, 46, 44, 43, 56, 47, 49, 50};
static uint32_t rec_add(uint32_t kind, uint32_t note, uint32_t vel);
static void drum(uint32_t d, float v, uint32_t live)
{
    const glass_t *g = D.g;
    float a = v * (0.25f + 0.75f * D.bvol) * 1.15f;
    ping_t *p;
    if (live) { rec_add(1u, d, (uint32_t)(v * 127.0f)); a = v; }
    switch (d) {
    case DR_K:                                  /* the glass put down on the table */
        p = ping(g->kf * 2.6f, 0.95f * a, g->kd, 0.0f, 0); if (p) p->df = -0.030f;
        ping(g->kf * 7.0f, 0.22f * a, 0.05f, 0.0f, 0);
        ping(g->sf, 0.10f * a, 0.03f, 0.1f, 0);
        break;
    case DR_S: case DR_SS:                      /* a glass of crushed ice, shaken once */
        if (d == DR_SS) a *= 0.5f;
        nz[NZ_SN].env = 0.42f * a; nz[NZ_SN].k = kdec(g->sn * 2.6f); nz[NZ_SN].f = 0.42f; nz[NZ_SN].q = 0.9f; nz[NZ_SN].gl = 0.75f; nz[NZ_SN].gr = 0.65f;
        ping(g->sf, 0.24f * a, 0.09f, -0.1f, 0); ping(g->sf * 1.47f, 0.18f * a, 0.07f, 0.2f, 60);
        ping(g->sf * 2.3f, 0.12f * a, 0.05f, -0.3f, 240 + (int32_t)(rnd() % 200u)); ping(g->sf * 1.9f, 0.10f * a, 0.05f, 0.4f, 620 + (int32_t)(rnd() % 300u));
        ping(210.0f, 0.22f * a, 0.09f, 0.0f, 0);
        break;
    case DR_T: case DR_T2:
        if (d == DR_T2) a *= 0.6f;
        ping(g->hf, 0.14f * a, g->hd, 0.35f, 0); ping(g->hf * 1.37f, 0.12f * a, g->hd * 0.8f, 0.35f, 0);
        if (nz[NZ_HT].env < 0.07f * a) { nz[NZ_HT].env = 0.07f * a; nz[NZ_HT].k = kdec(0.03f); nz[NZ_HT].f = 1.1f; nz[NZ_HT].q = 0.8f; nz[NZ_HT].gl = 0.5f; nz[NZ_HT].gr = 0.9f; }
        break;
    case DR_O:                                  /* the cube sliding along the glass, to the wall */
        nz[NZ_HT].env = 0.14f * a; nz[NZ_HT].k = kdec(0.30f); nz[NZ_HT].f = 0.9f; nz[NZ_HT].q = 0.35f; nz[NZ_HT].gl = 0.5f; nz[NZ_HT].gr = 0.9f;
        ping(g->hf * 0.72f, 0.12f * a, 0.12f, 0.3f, 3800);
        break;
    case DR_C: ping(1870.0f, 0.20f * a, 0.22f, -0.4f, 0); ping(4340.0f, 0.13f * a, 0.12f, -0.4f, 0); ping(8100.0f, 0.06f * a, 0.05f, -0.4f, 0); break;
    case DR_L: ice(a, 0.62f, -0.4f); ping(196.0f, 0.4f * a, 0.16f, -0.3f, 0); break;
    case DR_M: ice(a, 0.95f, 0.0f); ping(294.0f, 0.3f * a, 0.13f, 0.0f, 0); break;
    case DR_H: ice(a, 1.42f, 0.4f); ping(440.0f, 0.22f * a, 0.10f, 0.3f, 0); break;
    case DR_X: ice(a * 0.9f, 2.1f, 0.5f); break;
    default: {                                  /* a handful of ice into the glass */
        uint32_t i;
        for (i = 0; i < 9u; i++) ping((1300.0f + 3600.0f * rndf()) * D.isz, 0.20f * a, 0.10f, rndf() * 1.4f - 0.7f, (int32_t)(rnd() % 9000u));
        nz[NZ_SN].env = 0.20f * a; nz[NZ_SN].k = kdec(0.35f); nz[NZ_SN].f = 0.7f; nz[NZ_SN].q = 0.6f; nz[NZ_SN].gl = nz[NZ_SN].gr = 0.7f;
        break; }
    }
    vis_drum |= 1u << d;
    mout(0x93u, GM[d], (uint32_t)(v * 126.0f) + 1u);
    mout(0x83u, GM[d], 0);
}
static void beat_step(uint32_t s)
{
    const beat_t *b = &BEAT[D.beat];
    float ac = (s & 3u) == 0u ? 1.0f : 0.76f;
    if (!D.beat) return;
    if (b->k[s] == 'x') { drum(DR_K, ac, 0); vis_beat++; }
    if (b->s[s] == 'x') drum(DR_S, (s & 7u) == 4u ? 0.95f : 0.5f, 0);
    if (b->o[s] == 'x') drum(DR_O, 0.6f, 0);
    else if (b->t[s] == 'x') drum(DR_T, (s & 3u) == 0u ? 0.85f : (s & 1u) ? 0.38f : 0.62f, 0);
    if (b->c[s] == 'x') drum(DR_C, 0.7f, 0);
}

/* ------------------------------------------------------------------------------------------------ the loop's notes */
static uint32_t rec_add(uint32_t kind, uint32_t note, uint32_t vel)
{
    static const uint8_t Q[5] = {0, 96, 48, 24, 12};
    uint32_t t, q, u;
    lev_t *e;
    if (lst == L_ARM) {                         /* the first note is the loop's first beat, or falls where the beat is */
        lst = L_REC; ln = 0; llen = 0;
        if (!run) { run = 1; drums_on = 0; bt = 0; tph = 0.0f; lpos = 0; }
        else lpos = bt % BAR;
    }
    if ((lst != L_REC && lst != L_DUB) || ln >= NLE) return NOEV;
    t = lpos;
    u = Q[set.g[1]];
    q = u ? (t + u / 2u) / u * u : t;
    e = &le[ln];
    e->kind = (uint8_t)(kind | (q > t && lst == L_DUB ? 128u : 0u));     /* pulled later: it has sounded already, once it is skipped */
    if (llen && q >= llen) { q -= llen; e->kind = (uint8_t)(kind | 128u); }
    e->t = (uint16_t)q; e->dur = kind ? 1u : 0u; e->note = (uint8_t)note; e->vel = (uint8_t)(vel ? vel : 1u);
    return ln++;
}

/* ------------------------------------------------------------------------------------------------ the voices */
static float gh_l, gh_r;                        /* where a taken voice stood: it fades, instead of a jump */
static void v_tune(voice_t *v)                  /* its modes' turns, from its note, the water and the slosh */
{
    float n = v->note + D.tune + bend_pos - water_cur, f, w, sc, vb;
    uint32_t k;
    n += sl_x * D.slosh * 0.55f;
    f = note_hz(n);
    sc = fexp2((69.0f - v->note) * (1.0f / 26.0f));        /* the big ones ring longer */
    if (v->rev != rev_seen || fabsf_(n - v->pit) > 0.0004f) for (v->rev = rev_seen, v->pit = n, k = 0; k < NM; k++) {      /* only when it has moved */
        float fk = f * D.g->ratio[k], r;
        if (fk > 16500.0f) { v->c[k] = v->s[k] = v->x[k] = v->y[k] = 0.0f; continue; }
        r = kdec(D.t60[k] * sc);
        w = fk * (1.0f / SR);
        v->c[k] = r * cos1(w); v->s[k] = r * sin1(w);
    }
    vb = D.fvib * sin1(v->ph) * 0.6f;           /* the finger going round */
    w = f * fexp2(vb * (1.0f / 12.0f)) * (1.0f / SR);
    if (w > 0.4f) w = 0.4f;
    v->sc = cos1(w); v->ss = sin1(w);
    v->nf = 2.0f * sin1(w * 0.5f > 0.24f ? 0.24f : w * 0.5f);
}
static void v_release(uint32_t j)
{
    voice_t *v = &vo[j];
    if (v->stage != 1u) return;
    v->stage = 2;
    if (v->ev != NOEV && v->ev < ln) {
        uint32_t d = now_t - rec_t0[j];
        if (d < 2u) d = 2;
        if (llen && d > llen - 1u) d = llen - 1u;
        le[v->ev].dur = (uint16_t)(d > 60000u ? 60000u : d);
    }
    v->ev = NOEV;
    mout(0x80u, v->key, 0);
}
static void crystals(float note, float v, uint32_t n)
{
    static const uint8_t ST[8] = {12, 19, 24, 24, 31, 36, 36, 43};
    while (n--) {
        float f = note_hz(note + (float)ST[rnd() & 7u] + 0.12f * rndf());
        while (f > 9500.0f) f *= 0.5f;
        ping(f, v * (0.05f + 0.07f * rndf()), 0.4f + 0.7f * rndf(), rndf() * 1.5f - 0.75f, (int32_t)(rnd() % 12000u) + 400);
    }
}
static void v_start(uint32_t note, float vel, int32_t gate, uint32_t loop)
{
    uint32_t j, k, pick = 0;
    float best = 1e9f, hv, pan = clampf(((float)note - 66.0f) * 0.035f, -0.7f, 0.7f);
    voice_t *v;
    for (j = 0; j < NV; j++) {                  /* the same glass again, else a free one, else the quietest */
        float a = 0.0f;
        if (vo[j].stage && vo[j].key == note && vo[j].stage == 2u) { pick = j; break; }
        if (vo[j].stage) {
            for (k = 0; k < NM; k++) a += vo[j].x[k] * vo[j].x[k] + vo[j].y[k] * vo[j].y[k];
            a += vo[j].env * vo[j].env * 0.3f + (vo[j].stage == 1u ? 1.0f : 0.001f) + 0.0001f * (float)(vo[j].age - age_ctr + 4096u);
        }
        if (a < best) { best = a; pick = j; }
    }
    v = &vo[pick];
    vel = 1.0f - D.velo * (1.0f - vel);
    if (v->stage && v->key == note && v->stage == 2u) {        /* struck while it rings: the ringing stays under the new hit */
        for (k = 0; k < NM; k++) { v->x[k] *= 0.7f; v->y[k] *= 0.7f; }
    } else {
        if (v->stage) {
            float o = 0.0f;
            v_release(pick);
            for (k = 0; k < NM; k++) o += v->y[k];
            o += v->sy * v->el;
            gh_l += o * v->gl; gh_r += o * v->gr;
        }
        for (k = 0; k < NM; k++) v->x[k] = v->y[k] = 0.0f;
        v->pit = -99.0f;
        v->env = v->el = 0.0f; v->sx = 1.0f; v->sy = v->n1 = v->n2 = 0.0f; v->ph = rndf() * 0.5f;
    }
    v->note = (float)note; v->key = (uint8_t)note; v->vel = vel; v->gate = gate; v->loop = (uint8_t)loop; v->tick = 0;
    v->on = 0.0f; v->stage = 1; v->age = ++age_ctr;
    v->gl = 0.7f - 0.5f * pan; v->gr = 0.7f + 0.5f * pan;
    v_tune(v);
    hv = vel * vel * 0.8f + 0.2f * vel;
    for (k = 0; k < NM; k++) if (v->c[k] != 0.0f) { v->x[k] += D.gm[k] * hv; hv *= 0.55f + 0.45f * vel; }
    if (D.click > 0.01f) {
        ping(5200.0f + 900.0f * rndf(), D.click * vel * 0.30f, 0.006f, pan, 0);
        ping(3100.0f + 500.0f * rndf(), D.click * vel * 0.24f, 0.009f, pan, 0);
    }
    if (D.ice > 0.0f) ice(D.ice * vel, fexp2((v->note - 60.0f) * (1.0f / 24.0f)), pan);
    if (D.gl == G_CHAND) crystals(v->note, vel * (0.4f + (float)P.v[P_HIT] * 0.01f), 4);
    if (D.gl == G_FLUTE) for (k = 0; k < 3u; k++) ping(2600.0f + 4200.0f * rndf(), 0.035f * vel, 0.02f, rndf() - 0.5f, (int32_t)(rnd() % 5000u) + 500);
    rec_t0[pick] = now_t;
    v->ev = loop ? NOEV : (uint16_t)rec_add(0, note, (uint32_t)(vel * 127.0f));
    vis_n[note % 12u]++;
    mout(0x90u, note, (uint32_t)(vel * 126.0f) + 1u);
}
static uint32_t arp_on(void) { return D.arp && !D.kit; }
static void arp_off(void) { uint32_t j; for (j = 0; j < NV; j++) if (vo[j].stage == 1u && !vo[j].loop && vo[j].gate < 0) v_release(j); }
static void key_on(uint32_t n, uint32_t vel)
{
    if (!BIT(held_b, n) && !BIT(ped_b, n)) { if (!n_held) { arp_i = 0; arp_t = 0; } n_held++; }
    held_b[n >> 5] |= 1u << (n & 31u); ped_b[n >> 5] &= ~(1u << (n & 31u));
    held_v[n] = (uint8_t)vel;
    if (D.kit) { drum(n % 12u, (float)vel * (1.0f / 127.0f), 1); vis_n[n % 12u]++; return; }
    if (arp_on()) return;
    v_start(n, (float)vel * (1.0f / 127.0f), -1, 0);
}
static void note_drop(uint32_t n)
{
    uint32_t j;
    if (n_held) n_held--;
    if (!arp_on()) for (j = 0; j < NV; j++) if (vo[j].stage == 1u && vo[j].key == n && !vo[j].loop && vo[j].gate < 0) v_release(j);
}
static void key_off(uint32_t n)
{
    if (!BIT(held_b, n)) return;
    held_b[n >> 5] &= ~(1u << (n & 31u));
    if (ped) { ped_b[n >> 5] |= 1u << (n & 31u); return; }
    note_drop(n);
}
static void pedal(uint32_t on)
{
    uint32_t n;
    ped = on;
    if (on) return;
    for (n = 0; n < 128u; n++) if (BIT(ped_b, n)) { ped_b[n >> 5] &= ~(1u << (n & 31u)); note_drop(n); }
}

/* ------------------------------------------------------------------------------------------------ the arpeggio */
static void arp_tick(uint32_t sync)
{
    uint32_t t = sync ? bt : arp_t, n = 0, i, s, m;
    uint8_t p[32];
    int32_t g;
    arp_t++;
    if (!arp_on() || !n_held || t % D.div) return;
    for (i = 0; i < 128u && n < 32u; i++) if (BIT(held_b, i) || BIT(ped_b, i)) p[n++] = (uint8_t)i;
    if (!n) return;
    g = (int32_t)((float)D.div * tick_s * (0.1f + 0.88f * D.gate));
#define FIRE(ix) do { uint32_t q_ = (ix), k_ = p[q_ % n] + 12u * (q_ / n); if (k_ < 116u) v_start(k_, (float)held_v[p[q_ % n]] * (1.0f / 127.0f), g, 0); } while (0)
    m = n * D.oct; s = arp_i++;
    switch (D.arp) {
    case 1: FIRE(s % m); break;
    case 2: if (m > 1u) { s %= 2u * m - 2u; if (s >= m) s = 2u * m - 2u - s; } else s = 0; FIRE(s); break;
    case 3: FIRE(m - 1u - s % m); break;
    case 4: FIRE(rnd() % m); break;
    default: for (i = 0; i < n; i++) FIRE(i + n * (s % D.oct)); break;     /* TOAST: every glass at once */
    }
}

/* ------------------------------------------------------------------------------------------------ the clock and the loop */
static void loop_quiet(void) { uint32_t j; for (j = 0; j < NV; j++) if (vo[j].loop) v_release(j); }
static void rec_btn(void)
{
    switch (lst) {
    case L_EMPTY: lst = L_ARM; break;
    case L_ARM: lst = L_EMPTY; break;
    case L_REC: {                               /* closed on the nearest bar */
        uint32_t b = (lpos + BAR / 2u) / BAR, i;
        if (b < 1u) b = 1;
        if (b > MAXBAR) b = MAXBAR;
        llen = b * BAR;
        for (i = 0; i < ln; i++) { if (le[i].t >= llen) le[i].t = (uint16_t)(le[i].t % llen); if (le[i].dur >= llen) le[i].dur = (uint16_t)(llen - 1u); }
        if (lpos >= llen) lpos -= llen;
        lst = L_DUB;
        break; }
    case L_DUB: lst = L_PLAY; break;
    default: if (!run) { run = 1; drums_on = 0; bt = ~0u; tph = 0.999f; lpos = ~0u; } lst = L_DUB; break;
    }
}
static void play(uint32_t on, uint32_t drums)
{
    run = on;
    if (on) { drums_on = drums; bt = ~0u; tph = 0.999f; lpos = ~0u; beat_wait = -1; }
    else { drums_on = 0; beat_wait = -1; loop_quiet(); if (lst == L_REC) rec_btn(); if (lst == L_DUB) lst = L_PLAY; }
}
static void tick(void)
{
    uint32_t i;
    now_t++;
    if (run) {
        bt++;
        if (drums_on && bt % 24u == 0u) {
            if ((bt / 24u) & 1u) { beat_wait = (int32_t)(D.swing * 24.0f * tick_s); beat_next = (bt / 24u) & 15u; }
            else beat_step((bt / 24u) & 15u);
        }
        if (lst == L_REC) { lpos++; if (lpos >= MAXBAR * BAR) rec_btn(); }
        else if (lst == L_DUB || lst == L_PLAY) {
            lpos = lpos + 1u >= llen ? 0u : lpos + 1u;
            for (i = 0; i < ln; i++) {
                lev_t *e = &le[i];
                if (e->t != lpos) continue;
                if (e->kind & 128u) { e->kind &= 127u; continue; }
                if (e->kind == 1u) { drum(e->note % N_DR, (float)e->vel * (1.0f / 127.0f), 0); vis_n[e->note % 12u]++; }
                else if (e->dur) v_start(e->note, (float)e->vel * (1.0f / 127.0f), (int32_t)((float)e->dur * tick_s), 1);
            }
        }
    }
    arp_tick(run);
}
static void clock_run(uint32_t n)
{
    int ext = clk_seen && sample_ctr - clk_seen < 22050u;
    if (clk_pend) {
        uint32_t k = clk_pend;
        clk_pend = 0;
        if (clk_last && sample_ctr - clk_last < 9000u && k == 1u) tick_s += ((float)(sample_ctr - clk_last) * 0.25f - tick_s) * 0.2f;
        clk_last = sample_ctr;
        while (k--) {
            if (clk_first) { clk_first = 0; tick(); }       /* the first clock after a start is step 0 itself */
            else { tick(); tick(); tick(); tick(); }
        }
        clk_seen = sample_ctr ? sample_ctr : 1u;
        tph = 0.0f;
        return;
    }
    if (ext) return;
    tick_s = SR * 60.0f / (D.bpm * (float)PPQ);
    tph += (float)n / tick_s;
    while (tph >= 1.0f) { tph -= 1.0f; tick(); }
}

/* ------------------------------------------------------------------------------------------------ events */
static void all_off(void)
{
    uint32_t j;
    for (j = 0; j < 4u; j++) held_b[j] = ped_b[j] = 0;
    n_held = ped = 0;
    for (j = 0; j < NV; j++) v_release(j);
}
static void events(void)
{
    while (evr != evw) {
        uint32_t k = evq[evr & 63u].k, a = evq[evr & 63u].a, b = evq[evr & 63u].b, i;
        evr++;
        switch (k) {
        case EV_ON: key_on(a & 127u, b ? b : 1u); break;
        case EV_OFF: key_off(a & 127u); break;
        case EV_ALLOFF: all_off(); break;
        case EV_PLAY: play(!run, 1); break;
        case EV_REC: rec_btn(); break;
        case EV_ERASE: loop_quiet(); lst = L_EMPTY; ln = 0; llen = 0; for (i = 0; i < NV; i++) vo[i].ev = NOEV; if (!drums_on) run = 0; break;
        case EV_PED: pedal(a); break;
        case EV_DRUM: drum(a % N_DR, (float)b * (1.0f / 127.0f), 1); break;
        case EV_SOUND: for (i = 0; i < NV; i++) if (!vo[i].loop) v_release(i); break;
        case EV_ARP:                            /* turned on or off with keys down: they go on in the other way */
            arp_off();
            if (!arp_on() && !D.kit) for (i = 0; i < 128u; i++) if (BIT(held_b, i) || BIT(ped_b, i)) v_start(i, (float)held_v[i] * (1.0f / 127.0f), -1, 0);
            break;
        case EV_TOAST:                          /* the opening: two glasses meet */
            ping(1244.5f, 0.20f, 2.2f, -0.3f, 0); ping(1661.2f, 0.18f, 2.0f, 0.3f, 90); ping(2890.0f, 0.10f, 1.2f, -0.3f, 0);
            ping(3860.0f, 0.08f, 1.0f, 0.3f, 90); ping(5300.0f, 0.05f, 0.6f, -0.2f, 0); ping(7100.0f, 0.04f, 0.4f, 0.2f, 90);
            break;
        default: break;
        }
    }
}

/* ------------------------------------------------------------------------------------------------ render */
static float vm[BLK], bl_[BLK], br_[BLK];
/* two modes turned at once into b (or one: xb 0): the sums stay in the registers */
FI void turn2(float *xa, float *ya, float ca, float sa, float *xb, float *yb, float cb, float sb, float *b, uint32_t n)
{
    float x = *xa, y = *ya, t;
    uint32_t i;
    if (xb) {
        float u = *xb, w = *yb, q;
        for (i = 0; i < n; i++) {
            t = x * ca - y * sa; y = x * sa + y * ca; x = t;
            q = u * cb - w * sb; w = u * sb + w * cb; u = q;
            b[i] += y + w;
        }
        *xb = u; *yb = w;
    } else for (i = 0; i < n; i++) { t = x * ca - y * sa; y = x * sa + y * ca; x = t; b[i] += y; }
    *xa = x; *ya = y;
}
static void voice_run(voice_t *v, uint32_t n)
{
    uint32_t i, k;
    float e0, e1, de, am, g, gl = v->gl, gr = v->gr, amp = 0.0f, press;
    for (i = 0; i < n; i++) vm[i] = 0.0f;
    {
        uint32_t live[NM], m = 0;
        for (k = 0; k < NM; k++) {
            float t = v->x[k] * v->x[k] + v->y[k] * v->y[k];
            if (t < 1e-9f) { v->x[k] = v->y[k] = 0.0f; continue; }
            amp += t; live[m++] = k;
        }
        for (k = 0; k < m; k += 2u) turn2(&v->x[live[k]], &v->y[live[k]], v->c[live[k]], v->s[live[k]],
            k + 1u < m ? &v->x[live[k + 1u]] : 0, k + 1u < m ? &v->y[live[k + 1u]] : 0, k + 1u < m ? v->c[live[k + 1u]] : 0.0f, k + 1u < m ? v->s[live[k + 1u]] : 0.0f, vm, n);
    }
    v->on += (float)n * (1.0f / SR);
    /* the rim: once the key has been down for AFTER, the finger starts round it */
    e0 = v->env;
    press = v->stage == 1u && v->on >= D.after ? clampf(D.rub * (0.45f + 0.55f * v->vel) + wheel_rub * 0.3f, 0.0f, 0.42f) : 0.0f;
    v->env += (press - v->env) * (v->stage == 1u ? D.ksw : D.krel);
    if (v->env < 1e-5f && press == 0.0f) v->env = 0.0f;
    if (v->env > 0.0f || e0 > 0.0f) {
        float x = v->sx, y = v->sy, c = v->sc, s = v->ss, h2 = D.h2, h3 = D.h3, z = D.nz, f = v->nf, q = D.g->nq, n1 = v->n1, n2 = v->n2;
        v->ph += (1.1f + 0.8f * D.fvib + 0.35f * v->vel) * (float)n * (1.0f / SR);
        if (v->ph >= 1.0f) v->ph -= 1.0f;
        am = 1.0f - D.fam * (0.5f + 0.5f * sin1(wrap1(v->ph * 2.0f)));          /* it beats twice a turn, as the nodes go by */
        e1 = v->env * am;
        e0 = v->el; de = (e1 - e0) * (1.0f / (float)n);
        v->el = e1;
        z *= 1.0f + 2.0f * q;
        for (i = 0; i < n; i++) {
            float t = x * c - y * s, hp, w;
            y = x * s + y * c; x = t;
            hp = vnoise(&vseed) * f - n2 * f - q * n1 * f;
            n1 += hp; n2 += f * n1;
            w = y * (1.0f + 2.0f * h2 * x + h3 * (3.0f - 4.0f * y * y)) + n1 * z;
            e0 += de;
            vm[i] += w * e0;
        }
        g = 1.5f - 0.5f * (x * x + y * y);
        v->sx = x * g; v->sy = y * g;
        FLUSH(n1); FLUSH(n2);
        v->n1 = n1; v->n2 = n2;
    } else v->el = 0.0f;
    for (i = 0; i < n; i++) { bl_[i] += vm[i] * gl; br_[i] += vm[i] * gr; }
    if (v->stage == 2u && v->env == 0.0f && amp < 4e-8f) v->stage = 0;
}
static float pb[3][BLK];                        /* the pings, by where they are: left, middle, right */
static void pings(uint32_t n)
{
    uint32_t i, j, b, m[3] = {0, 0, 0};
    ping_t *wt[3] = {0, 0, 0};
    for (i = 0; i < n; i++) pb[0][i] = pb[1][i] = pb[2][i] = 0.0f;
    for (j = 0; j < NP; j++) {
        ping_t *p = &pg[j];
        if (!p->on) continue;
        if (p->wait > 0) { p->wait -= (int32_t)n; continue; }
        if (p->x * p->x + p->y * p->y < 6e-8f) { p->on = 0; p->x = p->y = 0.0f; continue; }
        if (p->df != 0.0f) {                    /* a drip rises, a kick falls */
            float w;
            p->f *= 1.0f + p->df;
            if (p->df < 0.0f && p->f < D.g->kf) { p->f = D.g->kf; p->df = 0.0f; }
            if (p->f > 6000.0f) p->df = 0.0f;
            w = p->f * (1.0f / SR);
            p->c = cos1(w) * p->k; p->s = sin1(w) * p->k;
        }
        b = p->side; m[b] = 1;
        if (!wt[b]) { wt[b] = p; continue; }     /* they go two by two */
        turn2(&wt[b]->x, &wt[b]->y, wt[b]->c, wt[b]->s, &p->x, &p->y, p->c, p->s, pb[b], n);
        wt[b] = 0;
    }
    for (b = 0; b < 3u; b++) if (wt[b]) turn2(&wt[b]->x, &wt[b]->y, wt[b]->c, wt[b]->s, 0, 0, 0.0f, 0.0f, pb[b], n);
    if (m[0] | m[1] | m[2]) for (i = 0; i < n; i++) {
        bl_[i] += pb[0][i] * 0.95f + pb[1][i] * 0.7f + pb[2][i] * 0.45f;
        br_[i] += pb[0][i] * 0.45f + pb[1][i] * 0.7f + pb[2][i] * 0.95f;
    }
}
static void noises(uint32_t n)
{
    uint32_t i, j;
    for (j = 0; j < N_NZ; j++) {
        float e = nz[j].env, k = nz[j].k, f = nz[j].f, q = nz[j].q, s1 = nz[j].s1, s2 = nz[j].s2, gl = nz[j].gl, gr = nz[j].gr;
        if (e < 1e-5f) { nz[j].env = nz[j].s1 = nz[j].s2 = 0.0f; continue; }
        for (i = 0; i < n; i++) {
            float hp = vnoise(&vseed) - s2 - q * s1;
            s1 += f * hp; s2 += f * s1;
            bl_[i] += s1 * e * gl; br_[i] += s1 * e * gr;
            e *= k;
        }
        nz[j].env = e; nz[j].s1 = s1; nz[j].s2 = s2;
    }
}
/* the water, the cube, the bubbles, the wind: once a block */
static void table(uint32_t n)
{
    float dt = (float)n * (1.0f / SR), tgt = clampf(wheel_bend + (pour_btn ? -1.0f : 0.0f), -1.0f, 1.0f) * D.bend, ov = bend_vel, a, f, w;
    uint32_t j, sing = 0, last = 60, age = 0;
    float o = bend_pos;
    bend_pos += (tgt - bend_pos) * D.pour;
    if (fabsf_(tgt - bend_pos) < 0.0005f) bend_pos = tgt;
    w = (float)set.water - water_cur;
    water_cur += clampf(w, -14.0f * dt, 14.0f * dt);
    bend_vel += ((bend_pos - o - clampf(w, -14.0f * dt, 14.0f * dt)) / dt - bend_vel) * 0.2f;
    FLUSH(bend_vel);
    /* the slosh: the water's own slow swing, set going by every change of speed */
    sl_v += (-190.0f * sl_x - 2.6f * sl_v) * dt + (bend_vel - ov) * 0.16f;
    sl_x = clampf(sl_x + sl_v * dt, -1.5f, 1.5f);
    if (fabsf_(sl_x) < 1e-5f && fabsf_(sl_v) < 1e-4f) sl_x = sl_v = 0.0f;
    /* the cube: tipped over by the bend, back when it goes; what it meets at the end is the glass */
    f = D.bend > 0.0f ? fabsf_(bend_pos) / D.bend : 0.0f;
    a = f > 0.45f ? 52.0f : -52.0f;
    cube_v += a * dt;
    cube_q += cube_v * dt;
    if (cube_q > 1.0f || cube_q < -1.0f) {
        float v = fabsf_(cube_v);
        cube_q = cube_q > 0.0f ? 1.0f : -1.0f;
        if (v > 1.6f && D.clack > 0.0f) ice(clampf(v * 0.07f, 0.0f, 1.0f) * D.clack * 1.6f, 0.8f, cube_q * 0.5f);
        cube_v = v > 1.0f ? -0.34f * cube_v : 0.0f;
    }
    if (D.clack > 0.0f && fabsf_(cube_v) > 1.5f) {             /* the slide itself */
        a = 0.014f * D.clack * clampf(fabsf_(cube_v) * 0.12f, 0.0f, 1.0f);
        if (nz[NZ_ICE].env < a) { nz[NZ_ICE].env = a; nz[NZ_ICE].k = kdec(0.03f); nz[NZ_ICE].f = 0.75f; nz[NZ_ICE].q = 0.3f; nz[NZ_ICE].gl = nz[NZ_ICE].gr = 0.7f; }
    }
    if (D.drips > 0.0f && fabsf_(bend_vel) > 1.2f && (drip_t -= dt) <= 0.0f) {
        ping_t *p = ping(420.0f + 700.0f * rndf() - 14.0f * bend_pos, 0.13f * D.drips * (0.4f + 0.6f * rndf()), 0.07f, rndf() - 0.5f, 0);
        if (p) p->df = 0.010f + 0.010f * rndf();
        drip_t = 0.02f + 0.07f * rndf();
    }
    for (j = 0; j < NV; j++) if (vo[j].stage == 1u && vo[j].on > D.after) { sing++; if (vo[j].age >= age) { age = vo[j].age; last = vo[j].key; } }
    if (sing && D.ice > 0.0f && D.swirl > 0.0f) {              /* a key held: the cube goes round */
        vis_swirl = wrap1(vis_swirl + D.swirl * 0.25f * dt);
        if ((swirl_t -= dt) <= 0.0f) {
            float f0 = 1500.0f * D.isz * fexp2(((float)last - 60.0f) * (1.0f / 24.0f)) * (0.9f + 0.2f * rndf()), v = D.ice * (0.35f + 0.5f * rndf());
            ping(f0, 0.10f * v, 0.09f, sin1(vis_swirl) * 0.7f, 0); ping(f0 * 1.52f, 0.12f * v, 0.06f, sin1(vis_swirl) * 0.7f, 0); ping(f0 * 2.94f, 0.05f * v, 0.03f, sin1(vis_swirl) * 0.7f, 20);
            swirl_t = (0.75f + 0.5f * rndf()) / D.swirl;
        }
    }
    if (sing && D.gl == G_FLUTE && (fizz_t -= dt) <= 0.0f) {
        ping(2200.0f + 5200.0f * rndf(), (0.012f + 0.022f * rndf()) * (0.3f + (float)P.v[P_RUB] * 0.01f), 0.014f + 0.02f * rndf(), rndf() * 1.4f - 0.7f, 0);
        fizz_t = (0.008f + 0.05f * rndf()) / (float)(sing > 4u ? 4u : sing);
    }
    if (sing && D.gl == G_CHAND && (wind_t -= dt) <= 0.0f) { crystals((float)last, 0.2f + (float)P.v[P_RUB] * 0.007f, 1); wind_t = 0.05f + 0.22f * rndf(); }
    vis_fill = water_cur - bend_pos; vis_tilt = sl_x; vis_cube = cube_q; vis_cubev = cube_v;
}

/* the effects: a chorus, then at half rate an echo and the room (four long lines that feed one another) */
#define MD_N 2048u
static float md[MD_N], mph1;
static uint32_t mdw;
#define EC_N 16384u
static int16_t ec[EC_N];
static uint32_t ecw, half;
static float r0[1433], r1[1637], r2[1949], r3[2269], a0[142], a1[379];
static float *const RL[4] = {r0, r1, r2, r3};
static const uint16_t RN[4] = {1433, 1637, 1949, 2269};
static uint32_t ri[4], ai0, ai1;
static float rlp[4], hl, hr, wl, wr, wl1, wr1, elp, inlp;
/* the limiter: it hears 64 samples ahead, holds its gain 25 ms and lets it up slowly, so the gain never follows the wave
 * itself (that is distortion). Under its ceiling the output is straight. */
#define LIM_LA 64u
#define LIM_TOP 0.86f
static float la_l[LIM_LA], la_r[LIM_LA], lim_env, lim_g = 1.0f, lim_d, lim_t = 1.0f;
static uint32_t la_w, lim_hold;
FI float mdr(float d)
{
    uint32_t i = (uint32_t)(int32_t)d;
    float f = d - (float)i, a = md[(mdw - i) & (MD_N - 1u)];
    return a + f * (md[(mdw - i - 1u) & (MD_N - 1u)] - a);
}
static void block(int32_t *out, uint32_t n)
{
    static uint32_t round_;
    static float pd[2] = {600.0f, 760.0f};
    uint32_t i, j, c, ed;
    float peak = 0.0f, z, dl, dr, ddl, ddr, in = 1.0f / (float)n, pre;
    sample_ctr += n;
    clock_run(n);
    if (beat_wait >= 0 && (beat_wait -= (int32_t)n) < 0) { beat_wait = -1; if (run && drums_on) beat_step(beat_next); }
    table(n);
    round_++;
    for (i = 0; i < n; i++) bl_[i] = br_[i] = 0.0f;
    for (j = 0; j < NV; j++) {
        voice_t *v = &vo[j];
        if (!v->stage) continue;
        if (v->stage == 1u && v->gate >= 0 && (v->gate -= (int32_t)n) < 0) { v->gate = -1; v_release(j); }
        if (((round_ + j) & 3u) == 0u) v_tune(v);
        voice_run(v, n);
    }
    pings(n);
    noises(n);
    mph1 = wrap1(mph1 + 0.43f * (float)n * (1.0f / SR));
    ddl = 600.0f + 230.0f * sin1(mph1); ddr = 760.0f + 230.0f * sin1(wrap1(mph1 + 0.31f));
    dl = pd[0]; dr = pd[1]; pd[0] = ddl; pd[1] = ddr;
    ddl = (ddl - dl) * in; ddr = (ddr - dr) * in;
    ed = (uint32_t)(tick_s * (float)PPQ * 0.375f);             /* a dotted eighth, at half rate */
    while (ed > EC_N - 4u) ed >>= 1;
    pre = D.lev * 1.25f;
    for (i = 0; i < n; i++) {
        float l = bl_[i] + gh_l, r = br_[i] + gh_r, x, y;
        gh_l *= 0.9925f; gh_r *= 0.9925f;
        md[mdw & (MD_N - 1u)] = (l + r) * 0.5f;
        if (D.chor > 0.0f) { x = mdr(dl); y = mdr(dr); l += (x - 0.3f * l) * D.chor * 0.9f; r += (y - 0.3f * r) * D.chor * 0.9f; }
        mdw++; dl += ddl; dr += ddr;
        hl += l * 0.5f; hr += r * 0.5f;
        if (half ^= 1u) {
            float e = (float)ec[(ecw - ed) & (EC_N - 1u)] * (1.0f / 16000.0f), t, u, o[4], h;
            elp += 0.5f * (e - elp);
            ec[ecw & (EC_N - 1u)] = (int16_t)(softc(((hl + hr) * 0.5f + elp * 0.45f) * 0.7f) * 1.42f * 16000.0f);
            ecw++;
            wl1 = elp * D.echo * 0.8f; wr1 = (float)ec[(ecw - ed / 2u) & (EC_N - 1u)] * (1.0f / 16000.0f) * D.echo * 0.35f + elp * D.echo * 0.45f;
            inlp += 0.6f * ((hl + hr) * 0.5f + wl1 * 0.5f - inlp);
            hl = hr = 0.0f;
            t = inlp * 0.45f;
            u = a0[ai0]; h = t - 0.6f * u; FLUSH(h); a0[ai0] = h; if (++ai0 >= 142u) ai0 = 0; t = u + 0.6f * h;
            u = a1[ai1]; h = t - 0.6f * u; FLUSH(h); a1[ai1] = h; if (++ai1 >= 379u) ai1 = 0; t = u + 0.6f * h;
            for (c = 0; c < 4u; c++) { o[c] = RL[c][ri[c]]; rlp[c] += D.damp * (o[c] - rlp[c]); }
            u = 0.5f * (rlp[0] + rlp[1] + rlp[2] + rlp[3]);
            for (c = 0; c < 4u; c++) {
                h = (rlp[c] - u) * D.fb + ((c & 1u) ? -t : t);
                FLUSH(h);
                RL[c][ri[c]] = h;
                if (++ri[c] >= RN[c]) ri[c] = 0;
            }
            wl1 += (o[0] + o[2]) * D.room * 0.9f; wr1 += (o[1] - o[3]) * D.room * 0.9f;
        }
        wl += (wl1 - wl) * 0.5f; wr += (wr1 - wr) * 0.5f;
        l = (l + wl) * pre; r = (r + wr) * pre;
        z = fabsf_(l) > fabsf_(r) ? fabsf_(l) : fabsf_(r);
        if (z > peak) peak = z;
        x = la_l[la_w]; y = la_r[la_w];
        la_l[la_w] = l; la_r[la_w] = r;
        la_w = (la_w + 1u) & (LIM_LA - 1u);
        lim_g += lim_d;
        if (lim_d < 0.0f ? lim_g < lim_t : lim_g > lim_t) { lim_g = lim_t; lim_d = 0.0f; }
        z = lim_g * chvol;
        out[2u * i] += (int32_t)(clampf(x * z, -1.0f, 1.0f) * 30000.0f);
        out[2u * i + 1u] += (int32_t)(clampf(y * z, -1.0f, 1.0f) * 30000.0f);
    }
    if (peak >= lim_env) { lim_env = peak; lim_hold = 69u; }
    else if (lim_hold) lim_hold--;
    else lim_env += (peak - lim_env) * 0.0024f;
    lim_t = lim_env > LIM_TOP ? LIM_TOP / lim_env : 1.0f;
    z = (lim_t - lim_g) * (1.0f / (float)(LIM_LA - BLK));       /* there before the peak comes out */
    lim_d = z < 0.0f && lim_d < z ? lim_d : z;
    vis_peak = peak;
    for (c = 0; c < 4u; c++) FLUSH(rlp[c]);
    FLUSH(elp); FLUSH(inlp); FLUSH(wl); FLUSH(wr); FLUSH(gh_l); FLUSH(gh_r); FLUSH(lim_env);
}
static void render(int32_t *out, uint32_t n)
{
    uint32_t o, j, k;
    float h[12], s[12];
    if (rev_seen != rev_ctr) { rev_seen = rev_ctr; derive(); }
    events();
    for (o = 0; o < n; o += BLK) block(out + 2u * o, n - o < BLK ? n - o : BLK);
    for (k = 0; k < 12u; k++) h[k] = s[k] = 0.0f;
    for (j = 0; j < NV; j++) if (vo[j].stage) {
        k = vo[j].key % 12u;
        h[k] += fabsf_(vo[j].x[0]) + fabsf_(vo[j].y[0]) + fabsf_(vo[j].x[1]);
        s[k] += vo[j].env * 3.2f;
    }
    for (k = 0; k < 12u; k++) { vis_hit[k] = h[k]; vis_sing[k] = s[k] > 1.0f ? 1.0f : s[k]; }
}

#include "screen.h"
#include "panel.h"
