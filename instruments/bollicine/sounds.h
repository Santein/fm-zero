/* SPDX-License-Identifier: GPL-3.0-only */
/* BOLLICINE's six glasses (how each is struck, rubbed and drummed on), its twelve sounds and its beats. */

enum { G_WINE, G_ROCKS, G_FLUTE, G_ARMON, G_BOTTLE, G_CHAND, N_GLASS };
#define NM 5u
typedef struct {
    float ratio[NM], gain[NM], t60[NM];         /* the modes of the glass: times the note, how loud, seconds at A4 */
    float hgain, sgain;                         /* the hit's level, the rubbed rim's */
    float h2, h3, nz, nq;                       /* the rim's 2nd and 3rd harmonics; the finger's (the breath's) noise, its width */
    float click;                                /* the spoon's own tick */
    float kf, kd, sf, sn, hf, hd;               /* its drums: kick Hz and s, snare Hz and noise s, tick Hz and s */
} glass_t;
static const glass_t GLASS[N_GLASS] = {
    /* a wine glass: bell-like, its modes about as n squared */
    {{1.0f, 2.32f, 4.25f, 6.63f, 9.38f}, {1.0f, 0.38f, 0.32f, 0.2f, 0.12f}, {3.4f, 2.0f, 1.2f, 0.7f, 0.4f},
     0.30f, 0.30f, 0.10f, 0.04f, 0.35f, 0.012f, 0.30f, 62.0f, 0.22f, 1900.0f, 0.07f, 6100.0f, 0.03f},
    /* a whisky tumbler: thick, short, a clunk with a low body */
    {{1.0f, 2.71f, 5.15f, 8.10f, 11.6f}, {1.0f, 0.48f, 0.30f, 0.16f, 0.08f}, {0.95f, 0.42f, 0.22f, 0.12f, 0.08f},
     0.42f, 0.26f, 0.30f, 0.16f, 0.5f, 0.02f, 0.40f, 54.0f, 0.26f, 1450.0f, 0.10f, 4300.0f, 0.022f},
    /* a champagne flute: thin and high */
    {{1.0f, 3.0f, 5.40f, 8.93f, 13.3f}, {0.9f, 0.45f, 0.32f, 0.2f, 0.1f}, {2.4f, 1.7f, 0.9f, 0.5f, 0.3f},
     0.28f, 0.24f, 0.05f, 0.10f, 0.6f, 0.03f, 0.25f, 74.0f, 0.18f, 2600.0f, 0.05f, 8200.0f, 0.04f},
    /* Franklin's armonica: wet fingers on turning bowls, hardly any hit */
    {{1.0f, 2.32f, 4.25f, 6.63f, 9.38f}, {1.0f, 0.2f, 0.08f, 0.03f, 0.01f}, {1.8f, 1.0f, 0.6f, 0.4f, 0.3f},
     0.10f, 0.36f, 0.22f, 0.10f, 0.22f, 0.010f, 0.04f, 58.0f, 0.30f, 1700.0f, 0.09f, 5200.0f, 0.05f},
    /* a bottle: a dull knock on the glass, and the air in its neck */
    {{1.0f, 2.05f, 3.9f, 6.2f, 8.7f}, {1.0f, 0.30f, 0.22f, 0.10f, 0.05f}, {0.55f, 0.3f, 0.16f, 0.1f, 0.06f},
     0.42f, 0.27f, 0.16f, 0.14f, 2.4f, 0.10f, 0.35f, 66.0f, 0.20f, 1100.0f, 0.06f, 5000.0f, 0.02f},
    /* a chandelier: small crystals, each with its own high note */
    {{1.0f, 2.0f, 3.01f, 5.43f, 8.2f}, {0.5f, 0.6f, 0.46f, 0.34f, 0.0f}, {2.0f, 2.2f, 1.6f, 0.9f, 0.5f},
     0.24f, 0.20f, 0.08f, 0.14f, 0.3f, 0.02f, 0.15f, 48.0f, 0.34f, 2300.0f, 0.12f, 7300.0f, 0.09f},
};

/* the knobs: eight pages of four */
enum { P_HIT, P_RUB, P_RING, P_TONE, P_SWELL, P_AFTER, P_REL, P_FINGER, P_BEND, P_POUR, P_SLOSH, P_DRIPS,
       P_ICE, P_SIZE, P_SWIRL, P_CLACK, P_ROOM, P_RSIZE, P_ECHO, P_CHOR, P_BEAT, P_BPM, P_BVOL, P_SWING,
       P_ARP, P_RATE, P_OCT, P_GATE, N_PV, P_TUNE = N_PV, P_QUANT, P_VELO, P_LEVEL };
#define N_PAGE 8u
static const char *const PN[N_PAGE][4] = {{"HIT", "RUB", "RING", "TONE"}, {"SWELL", "AFTER", "RELEASE", "FINGER"},
    {"BEND", "POUR", "SLOSH", "DRIPS"}, {"ICE", "SIZE", "SWIRL", "CLACK"}, {"ROOM", "SIZE", "ECHO", "CHORUS"},
    {"BEAT", "TEMPO", "VOLUME", "SWING"}, {"ARP", "RATE", "OCTAVES", "GATE"}, {"TUNE", "QUANT", "VELO", "LEVEL"}};
static const char *const PT[N_PAGE] = {"GLASS", "RIM", "WATER", "ICE", "ROOM", "BEAT", "ARP", "TOUCH"};
#define N_BEAT 9u
#define N_ARP 6u
static const uint8_t PLO[32] = {0,0,0,0, 0,0,0,0, 1,0,0,0, 0,0,0,0, 0,0,0,0, 0,40,0,0, 0,0,0,5, 0,0,0,0};
static const uint8_t PHI[32] = {100,100,100,100, 100,100,100,100, 12,100,100,100, 100,100,100,100, 100,100,100,100,
                                N_BEAT - 1,200,100,100, N_ARP - 1,5,2,100, 100,4,100,100};

typedef struct {                                /* a sound: what SAVE keeps */
    uint8_t glass, look, kit;                   /* kit: the keys are the ice's own drum kit */
    uint8_t v[N_PV];
    char name[13];
} patch_t;
#define N_SND 12u
static const patch_t SND[N_SND] = {
    /*               hit rub ring tone | swell after rel finger | bend pour slosh drips | ice size swirl clack | room size echo cho | beat bpm vol swing | arp rate oct gate */
    {G_WINE, 0, 0,   {60, 70, 60, 55,   45, 30, 45, 40,    5, 40, 50, 45,    0, 50,  0,  0,   40, 50,  0, 15,   1,  92, 65,  0,   0, 2, 0, 60}, "WINE GLASSES"},
    {G_WINE, 1, 0,   {25, 90, 85, 35,   70, 10, 75, 60,    7, 65, 70, 30,    0, 50,  0,  0,   72, 80, 25, 35,   4,  74, 50, 20,   0, 2, 0, 90}, "LAST TOAST"},
    {G_ROCKS, 2, 0,  {65, 55, 55, 50,   40, 25, 35, 35,    5, 35, 40, 20,   45, 45, 55, 90,   25, 35, 12,  0,   2,  88, 70, 35,   0, 3, 0, 60}, "ON THE ROCKS"},
    {G_ROCKS, 3, 1,  {85,  0, 25, 65,   30, 20, 30, 30,    7, 20, 30, 10,  100, 40, 70,100,   18, 30, 10,  0,   2,  96, 80, 20,   0, 3, 0, 50}, "ICE ALONE"},
    {G_FLUTE, 4, 0,  {70, 60, 55, 70,   35, 20, 50, 35,    4, 35, 40, 50,    0, 50,  0,  0,   45, 55, 20, 30,   3, 116, 60,  0,   0, 3, 1, 50}, "CHAMPAGNE"},
    {G_FLUTE, 5, 0,  {80, 25, 45, 80,   30, 35, 40, 30,    7, 30, 40, 40,    0, 50,  0,  0,   50, 60, 35, 20,   6, 124, 65,  0,   2, 3, 1, 35}, "MIDNIGHT"},
    {G_ARMON, 6, 0,  { 5,100, 40, 45,   50,  0, 45, 45,    2, 45, 45,  0,    0, 50,  0,  0,   55, 60,  0, 35,   5,  84, 45,  0,   0, 2, 0, 90}, "FRANKLIN"},
    {G_ARMON, 7, 0,  { 0,100, 60, 20,   85,  0, 90, 85,    3, 80, 85,  0,    0, 50,  0,  0,   95, 95, 40, 80,   4,  66, 40,  0,   0, 1, 0, 95}, "GHOSTS"},
    {G_BOTTLE, 8, 0, {45, 85, 45, 50,   30,  5, 25, 45,    4, 40, 55, 35,    0, 50,  0,  0,   35, 45, 15, 10,   7,  98, 65, 30,   0, 3, 0, 60}, "BLOWN BOTTLE"},
    {G_BOTTLE, 9, 0, {90, 10, 70, 70,   30, 45, 25, 30,    7, 25, 40, 60,    0, 50,  0,  0,   22, 30, 30,  0,   8, 108, 75, 45,   1, 3, 0, 40}, "BOTTLE BAND"},
    {G_CHAND, 10, 0, {55, 45, 60, 60,   60, 20, 60, 50,    5, 60, 60,  0,    0, 50,  0,  0,   65, 70, 20, 40,   4,  80, 50, 10,   0, 2, 0, 80}, "CHANDELIER"},
    {G_CHAND, 11, 0, {75, 20, 90, 85,   55, 40, 70, 50,   12, 75, 80,  0,   25, 25, 30, 40,   85, 88, 45, 25,   2,  70, 60, 25,   4, 2, 2, 70}, "BALLROOM"},
};

/* the beats, all of glass and ice: K the glass put down, S crushed ice, T a tick, O the cube sliding, C a spoon */
typedef struct { const char *name, *k, *s, *t, *o, *c; } beat_t;
static const beat_t BEAT[N_BEAT] = {
    {"OFF",    "................", "................", "................", "................", "................"},
    {"TOAST",  "x.....x.x.......", "....x.......x...", "x.x.x.x.x.x.x.x.", "................", "..........x....."},
    {"ROCKS",  "x..x....x.x.....", "....x.......x..x", "x.xxx.x.x.xxx.x.", "......x.......x.", "...x............"},
    {"PARTY",  "x...x...x...x...", "....x.......x...", "..x...x...x...x.", "..............x.", "x..x..x..x..x..."},
    {"SLOW",   "x.........x.....", "........x.......", "x...x...x...x.x.", "......x.........", "............x..."},
    {"WALTZY", "x.....x.....x...", "...x.....x......", "x..x..x..x..x..x", "................", "......x........."},
    {"HOUSE",  "x...x...x...x...", "....x.......x..x", "x.xxx.xxx.xxx.xx", "..x...x...x...x.", "................"},
    {"BOSSA",  "x..xx..xx..xx..x", "................", "x.x.x.x.x.x.x.x.", "................", "x..x..x...x..x.."},
    {"SHUFFLE","x.....x...x.....", "....x..x....x...", "x..xx..xx..xx..x", "..............x.", "..x.......x....."},
};
