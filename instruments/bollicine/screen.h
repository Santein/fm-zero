/* SPDX-License-Identifier: GPL-3.0-only */
/* BOLLICINE's screen: the table the sound is on. Six pictures, one a glass, all of them drawn here in code: each glass is
 * the turned outline of a real one, filled a row at a time, with its water, its rim and what the light does to it. The
 * keys are where the notes are (a glass a note), the water stands where the bend has it, the cube is the one that clacks. */
#define FW 240
#define FH 180
#define FY 20                                   /* the picture's first row on the screen */
static uint16_t fb[FW * FH] __attribute__((aligned(4)));
static uint16_t bgs[120 * 90];                  /* what is behind, half size: it is out of focus anyway */
static uint32_t page, bg_for = ~0u;
static char toast[24];
static uint32_t toast_until, splash_t0;
static uint32_t frame_n;

static char *put_s(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_u(char *p, uint32_t v)
{
    char t[12];
    int32_t n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 11);
    while (n) *p++ = t[--n];
    *p = 0;
    return p;
}
static void say(const char *a)
{
    uint32_t i;
    for (i = 0; i < 23u && a[i]; i++) toast[i] = a[i];
    toast[i] = 0;
    toast_until = H->ms() + 1300u;
}

/* ------------------------------------------------------------------------------------------------ painting */
/* a colour spread over 32 bits, so that three channels blend in one multiply */
#define C3(r, g, b) ((((uint32_t)(r) >> 3) << 11) | ((uint32_t)(b) >> 3) | (((uint32_t)(g) >> 2) << 21))
#define CX(h) C3(((h) >> 16) & 255u, ((h) >> 8) & 255u, (h) & 255u)
#define WHITE CX(0xFFFFFFu)
FI uint16_t bl(uint16_t d, uint32_t s, uint32_t a)             /* a of 32 */
{
    uint32_t x = ((uint32_t)d | (uint32_t)d << 16) & 0x07E0F81Fu;
    x = (x + (((s - x) * a) >> 5)) & 0x07E0F81Fu;
    return (uint16_t)(x | x >> 16);
}
FI uint32_t mix3(uint32_t a, uint32_t b, uint32_t t) { return (a + (((b - a) * t) >> 5)) & 0x07E0F81Fu; }
FI void px(int32_t x, int32_t y, uint32_t c, int32_t a)
{
    if ((uint32_t)x < FW && (uint32_t)y < FH && a > 0) fb[y * FW + x] = bl(fb[y * FW + x], c, a > 32 ? 32u : (uint32_t)a);
}
static void dot(float x, float y, uint32_t c, float a)         /* a pixel between pixels; a of 32 */
{
    int32_t ix, iy;
    float fx, fy;
    if (x < 0.0f || y < 0.0f) return;
    ix = (int32_t)x; iy = (int32_t)y;
    fx = x - (float)ix; fy = y - (float)iy;
    px(ix, iy, c, (int32_t)(a * (1.0f - fx) * (1.0f - fy) + 0.5f)); px(ix + 1, iy, c, (int32_t)(a * fx * (1.0f - fy) + 0.5f));
    px(ix, iy + 1, c, (int32_t)(a * (1.0f - fx) * fy + 0.5f)); px(ix + 1, iy + 1, c, (int32_t)(a * fx * fy + 0.5f));
}
static float fsqrt_(float x)
{
    fu_t u;
    float r;
    if (x <= 0.0f) return 0.0f;
    u.f = x; u.i = (u.i >> 1) + 0x1FBD1DF5; r = u.f;
    r = 0.5f * (r + x / r);
    return 0.5f * (r + x / r);
}
static void seg(float x0, float y0, float x1, float y1, float w, uint32_t c, int32_t al)       /* a round-ended line, w its half width */
{
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy, il = l2 > 0.0f ? 1.0f / l2 : 0.0f;
    int32_t xa = (int32_t)((x0 < x1 ? x0 : x1) - w - 1.0f), xb = (int32_t)((x0 > x1 ? x0 : x1) + w + 2.0f),
            ya = (int32_t)((y0 < y1 ? y0 : y1) - w - 1.0f), yb = (int32_t)((y0 > y1 ? y0 : y1) + w + 2.0f), x, y;
    if (xa < 0) xa = 0;
    if (ya < 0) ya = 0;
    if (xb > FW) xb = FW;
    if (yb > FH) yb = FH;
    for (y = ya; y < yb; y++) for (x = xa; x < xb; x++) {
        float px_ = (float)x - x0, py = (float)y - y0, t = clampf((px_ * dx + py * dy) * il, 0.0f, 1.0f), d;
        px_ -= t * dx; py -= t * dy;
        d = px_ * px_ + py * py;
        if (d > (w + 0.5f) * (w + 0.5f)) continue;
        d = w + 0.5f - fsqrt_(d);
        px(x, y, c, (int32_t)((float)al * (d > 1.0f ? 1.0f : d)));
    }
}
static void glow(float cx, float cy, float rx, float ry, uint32_t c, float al)                 /* a soft light */
{
    int32_t xa = clampi((int32_t)(cx - rx), 0, FW), xb = clampi((int32_t)(cx + rx) + 1, 0, FW), ya = clampi((int32_t)(cy - ry), 0, FH), yb = clampi((int32_t)(cy + ry) + 1, 0, FH), x, y;
    float ix = 1.0f / rx, iy = 1.0f / ry;
    if (al < 0.6f) return;
    for (y = ya; y < yb; y++) {
        float v = ((float)y - cy) * iy, r = 1.0f - v * v;
        for (x = xa; x < xb; x++) {
            float u = ((float)x - cx) * ix, d = r - u * u;
            if (d > 0.0f) {                     /* dithered, or its edge would show */
                int32_t a = (int32_t)(al * d * d * 4.0f) + (int32_t)(((x & 1) << 1) ^ ((y & 1) * 3));
                if (a > 3) fb[y * FW + x] = bl(fb[y * FW + x], c, a > 128 ? 32u : (uint32_t)a >> 2);
            }
        }
    }
}
static void ring(float cx, float cy, float rx, float ry, uint32_t c, float back, float front)  /* an ellipse's line */
{
    uint32_t i, n = (uint32_t)(int32_t)((rx > ry ? rx : ry) * 5.0f) + 10u;
    float d = 1.0f / (float)n, cc = cos1(d), ss = sin1(d), x = 1.0f, y = 0.0f;
    for (i = 0; i < n; i++) {
        float t = x * cc - y * ss;
        y = x * ss + y * cc; x = t;
        dot(cx + x * rx, cy + y * ry, c, y < 0.0f ? back : front);
    }
}
static void star(float x, float y, float r, uint32_t c, float a)                               /* a glint, four rays */
{
    int32_t i, n = (int32_t)r;
    for (i = 0; i <= n; i++) {
        float k = a * (1.0f - (float)i / (r + 1.0f)), f = (float)i;
        dot(x + f, y, c, k); dot(x - f, y, c, k); dot(x, y + f, c, k); dot(x, y - f, c, k);
        if (i * 5 < n * 2) { dot(x + f, y + f, c, k * 0.6f); dot(x - f, y - f, c, k * 0.6f); dot(x + f, y - f, c, k * 0.6f); dot(x - f, y + f, c, k * 0.6f); }
    }
}

/* ------------------------------------------------------------------------------------------------ the looks, one a sound */
typedef struct { uint32_t top, mid, table, light, liq_d, liq_l, acc; } look_t;                 /* 0xRRGGBB */
#define N_LOOK 12u
static const look_t LOOK[N_LOOK] = {
    {0x140A1E, 0x4A1C38, 0x2A1014, 0xFFB060, 0x4A0418, 0xC8203C, 0xFF9AA8},     /* red wine, a restaurant */
    {0x060A22, 0x16305C, 0x0A1428, 0x8CB8FF, 0x5C7C98, 0xD8F0FF, 0xA8D8FF},     /* water, at night */
    {0x120A06, 0x4A2810, 0x32180A, 0xFFA040, 0x7A3004, 0xF09020, 0xFFC060},     /* a bourbon, a wooden bar */
    {0x04141C, 0x0E4658, 0x08222C, 0x60F0FF, 0x1C5870, 0xA0ECF8, 0x80F0FF},     /* ice and nothing else */
    {0x1A1204, 0x5C4418, 0x30220C, 0xFFE090, 0xB07C18, 0xFFE27C, 0xFFE890},     /* champagne, gold */
    {0x0A0424, 0x3C1468, 0x140830, 0xFF60D0, 0xB04878, 0xFFB0C8, 0xFF90D8},     /* rose, New Year */
    {0x0E1210, 0x384030, 0x28180C, 0xFFD890, 0x6C8890, 0xE0F4F0, 0xFFD070},     /* Franklin's parlour */
    {0x04060E, 0x14283C, 0x080E16, 0x70B0C8, 0x305868, 0xB0F0F0, 0x90F0E8},     /* the same, haunted */
    {0x0C1820, 0x3C6870, 0x3A2818, 0xFFE8B0, 0x204838, 0x70C890, 0xC0F0B0},     /* a window sill */
    {0x200A08, 0x7C2C14, 0x34140A, 0xFFC850, 0x5C2008, 0xE88030, 0xFFD060},     /* the back of a bar */
    {0x160C10, 0x54303C, 0x241218, 0xFFD8A0, 0xC8D8F0, 0xFFFFFF, 0xFFE0B0},     /* candles */
    {0x08081C, 0x2C2C70, 0x10103A, 0xC0C8FF, 0xA0B0FF, 0xFFFFFF, 0xC8D0FF},     /* the ballroom */
};
static const look_t *LK;
static uint32_t c_liqd, c_liql, c_acc, c_light;
FI void unhex(uint32_t h, float *o) { o[0] = (float)((h >> 16) & 255u); o[1] = (float)((h >> 8) & 255u); o[2] = (float)(h & 255u); }
#define HORIZON 66                              /* where the table begins, in half rows */
static void backdrop(uint32_t li)
{
    static const uint8_t BAY[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    float t[3], m[3], b[3], l[3], bx[16], by[16], br[16], ba[16];
    uint32_t i, s = li * 7919u + 13u, nb = 13u;
    int32_t x, y;
    LK = &LOOK[li];
    c_liqd = CX(LK->liq_d); c_liql = CX(LK->liq_l); c_acc = CX(LK->acc); c_light = CX(LK->light);
    unhex(LK->top, t); unhex(LK->mid, m); unhex(LK->table, b); unhex(LK->light, l);
    for (i = 0; i < nb; i++) {                  /* lamps, far out of focus */
        s = s * 1664525u + 1013904223u; bx[i] = (float)((s >> 9) % 130u) - 5.0f;
        s = s * 1664525u + 1013904223u; by[i] = 4.0f + (float)((s >> 9) % 54u);
        s = s * 1664525u + 1013904223u; br[i] = 4.0f + (float)((s >> 9) % 8u);
        s = s * 1664525u + 1013904223u; ba[i] = 0.07f + 0.012f * (float)((s >> 9) % 12u);
    }
    for (y = 0; y < 90; y++) for (x = 0; x < 120; x++) {
        float q, c[3], vx = ((float)x - 60.0f) * (1.0f / 60.0f), d, g = 0.0f, vig = 1.0f - 0.38f * vx * vx, dz = ((float)BAY[(y & 3) * 4 + (x & 3)] - 7.5f) * 0.5f;
        uint32_t k;
        if (y < HORIZON) {
            q = (float)y * (1.0f / (float)HORIZON); q *= q;
            for (k = 0; k < 3u; k++) c[k] = t[k] + (m[k] - t[k]) * q;
            for (i = 0; i < nb; i++) {
                float dx = (float)x - bx[i], dy = (float)y - by[i], r2 = br[i] * br[i];
                d = dx * dx + dy * dy;
                if (d < r2) { d /= r2; g += ba[i] * (d > 0.8f ? (1.0f - d) * 5.0f : 0.75f + 0.31f * d); }
            }
        } else {                                /* the table, with the room's light lying on it */
            q = (float)(y - HORIZON) * (1.0f / (90.0f - (float)HORIZON));
            for (k = 0; k < 3u; k++) c[k] = b[k] * (1.5f - 0.9f * q) + m[k] * 0.35f * (1.0f - q);
            g = 0.16f * (1.0f - q) * (1.0f - vx * vx);
            if (y == HORIZON) g += 0.10f;
        }
        for (k = 0; k < 3u; k++) c[k] = clampf((c[k] + (l[k] - c[k]) * g) * vig + dz, 0.0f, 255.0f);
        bgs[y * 120 + x] = HB_RGB((uint32_t)(int32_t)c[0], (uint32_t)(int32_t)clampf(c[1] - dz * 0.5f, 0.0f, 255.0f), (uint32_t)(int32_t)c[2]);
    }
    }
static void paint_bg(void)
{
    int32_t x, y;
    for (y = 0; y < 90; y++) {
        uint16_t *a = &fb[y * 2 * FW], *b = a + FW;
        const uint16_t *s = &bgs[y * 120];
        for (x = 0; x < 120; x++) { a[2 * x] = a[2 * x + 1] = b[2 * x] = b[2 * x + 1] = s[x]; }
    }
}

/* ------------------------------------------------------------------------------------------------ a glass */
typedef struct { uint8_t w[17]; uint8_t bowl, open; } prof_t;  /* its half width down its height, of 100; where the inside ends, of 100 */
static const prof_t PF_WINE = {{76, 84, 91, 96, 99, 100, 97, 88, 70, 40, 10, 6, 5, 5, 6, 14, 64}, 59, 1},
    PF_FLUTE = {{74, 82, 89, 95, 99, 100, 99, 96, 90, 80, 64, 38, 12, 9, 9, 16, 98}, 70, 1},
    PF_TUMB = {{100, 99, 98, 97, 96, 95, 94, 93, 92, 91, 90, 89, 88, 87, 86, 85, 82}, 84, 1},
    PF_BOTL = {{36, 37, 31, 30, 31, 33, 40, 62, 88, 98, 100, 100, 100, 100, 100, 99, 94}, 97, 1};
typedef struct {
    float x, y, h, w, fill, tilt, lean, sing, hit, ph, wa;     /* wa: where the window in it ends */ /* x, y: the foot's middle; w: its half width; fill 0..1 */
    uint32_t cd, cl, body, ba;                  /* the drink, dark and light; the glass' own colour and how much of it */
} gl_t;
static void glass(const prof_t *p, const gl_t *g, uint32_t dim)
{
    int32_t h = (int32_t)g->h, y, x, bowl = h * p->bowl / 100;
    float top = g->y - g->h, ih = 16.0f / g->h, lvl = (float)bowl * (1.0f - g->fill * 0.93f), lx, rx0, sq = 0.17f;
    uint32_t e1 = dim ? 11u : 19u, e2 = dim ? 6u : 10u;
    lx = g->lean / g->h;
    for (y = 0; y < h; y++) {
        float t = (float)y * ih, f, hw, cx = g->x + lx * (float)(h - y), xl, xr, iw;
        int32_t i = (int32_t)t, sy = (int32_t)top + y, x0, x1, in = y < bowl;
        uint16_t *d;
        if ((uint32_t)sy >= FH) continue;
        f = t - (float)i;
        hw = ((float)p->w[i] + f * (float)((int32_t)p->w[i + 1] - (int32_t)p->w[i])) * 0.01f * g->w;
        if (hw < 1.1f) hw = 1.1f;
        xl = cx - hw; xr = cx + hw; iw = 1.0f / hw;
        x0 = (int32_t)xl; x1 = (int32_t)xr;
        if (x0 < 1) x0 = 1;
        if (x1 > FW - 2) x1 = FW - 2;
        d = &fb[sy * FW];
        if (hw < 4.0f || !in) {                 /* the stem, the foot, a thick base */
            for (x = x0; x <= x1; x++) {
                float u = ((float)x - cx) * iw;
                uint32_t a = (uint32_t)(int32_t)(5.0f + 9.0f * u * u + (u < -0.25f && u > (p == &PF_TUMB ? -0.4f : -0.7f) ? 9.0f : 0.0f));
                if (y > h - 3) a += 5u;
                if (a > 28u) a = 28u;
                if (p == &PF_TUMB) { a = a * 2u / 3u; d[x] = bl(d[x], g->cl, (uint32_t)(int32_t)(6.0f * (1.0f - u * u))); }
                d[x] = bl(d[x], WHITE, dim ? a / 2u : a);
            }
            continue;
        }
        for (x = x0; x <= x1; x++) {
            float u = ((float)x - cx) * iw, u2 = u * u, sf;
            uint16_t c = d[x];
            uint32_t a;
            c = bl(c, g->body, g->ba + (uint32_t)(int32_t)(u2 * u2 * 5.0f));
            sf = (float)y - (lvl + g->tilt * ((float)x - cx) * 0.32f);
            if (sf > 0.0f && g->fill > 0.004f) {
                uint32_t k = (uint32_t)(int32_t)(clampf(0.62f + 0.42f * u - 0.5f * u2 - sf * 0.0042f, 0.0f, 1.0f) * 32.0f);
                c = bl(c, mix3(g->cd, g->cl, k), sf < 1.0f ? 14u : dim ? 17u : 24u);
                if (sf < 2.0f) c = bl(c, WHITE, dim ? 5u : 9u);
            }
            a = u > -0.80f && u < g->wa ? 9u : u >= g->wa && u < g->wa + 0.07f ? 4u : u > 0.72f && u < 0.79f ? 4u : 0u;       /* the window in it */
            if (a) c = bl(c, WHITE, dim ? a / 2u : a);
            d[x] = c;
        }
        dot(xl, (float)sy, WHITE, (float)e1); dot(xr, (float)sy, WHITE, (float)e1);
        dot(xl + 1.0f, (float)sy, WHITE, (float)e2); dot(xr - 1.0f, (float)sy, WHITE, (float)e2);
    }
    /* the water's face, then the rim over it */
    {
        float t = lvl * ih, hw;
        int32_t i = clampi((int32_t)t, 0, 15);
        hw = ((float)p->w[i] + (t - (float)i) * (float)((int32_t)p->w[i + 1] - (int32_t)p->w[i])) * 0.01f * g->w - 1.0f;
        if (g->fill > 0.03f && hw > 3.0f) {
            float cx = g->x + lx * (g->h - lvl);
            uint32_t n = (uint32_t)(int32_t)(hw * 3.0f) + 8u, k;
            for (k = 0; k < n; k++) {
                float a = (float)k / (float)n, c = cos1(a), s = sin1(a);
                dot(cx + c * hw, top + lvl + g->tilt * c * hw * 0.32f + s * hw * 0.10f, mix3(g->cl, WHITE, 16), dim ? 7.0f : 14.0f);
            }
        }
        rx0 = (float)p->w[0] * 0.01f * g->w;
        ring(g->x + g->lean, top, rx0, rx0 * sq, WHITE, dim ? 7.0f : 13.0f, dim ? 12.0f : 22.0f);
        if (g->sing > 0.02f) {                  /* the rim that sings: it shines, it shivers, and the finger goes round it */
            float s = g->sing, w = sin1(wrap1(g->ph * 9.0f - (float)(int32_t)(g->ph * 9.0f))) * s * 0.9f;
            uint32_t k;
            ring(g->x + g->lean, top, rx0 + w, rx0 * sq - w * 0.6f, c_acc, 24.0f * s, 32.0f * s);
            glow(g->x + g->lean, top, rx0 + 12.0f, 11.0f, c_acc, 13.0f * s);
            for (k = 0; k < 7u; k++) {
                float a = g->ph - (float)k * 0.022f, b = 1.0f - (float)k * 0.13f;
                a = wrap1(a < 0.0f ? a + 1.0f : a);
                dot(g->x + g->lean + cos1(a) * rx0, top + sin1(a) * rx0 * sq, WHITE, 32.0f * b * s);
                if (!k) glow(g->x + g->lean + cos1(a) * rx0, top + sin1(a) * rx0 * sq, 5.0f, 5.0f, WHITE, 30.0f * s);
            }
            for (k = 0; k < 2u; k++) {          /* what it sends up */
                float a = g->ph * 1.4f + (float)k * 0.5f, r;
                a -= (float)(int32_t)a;
                r = 1.0f + a * 0.9f;
                ring(g->x + g->lean, top - 5.0f - a * 24.0f, rx0 * r, rx0 * sq * r, c_acc, 0.0f, 13.0f * s * (1.0f - a));
            }
        }
        if (g->hit > 0.05f) { glow(g->x + g->lean, top + g->h * 0.2f, g->w * 1.4f, g->h * 0.34f, c_acc, 9.0f * g->hit); }
    }
}

/* ------------------------------------------------------------------------------------------------ what moves */
static float an_hit[12], an_sing[12], an_ph[12], an_strike[12], an_fill, an_tilt, an_beat, an_clack, an_wind;
static uint32_t seen_n[12], seen_clack, seen_beat;
static struct { float x, y, vx, vy, life; } sp[24];             /* sparks, bubbles, drops */
static uint32_t spw;
static const int8_t W_AT[12] = {0, -1, 1, -2, 2, 3, -4, 4, -5, 5, -6, 6};      /* a pitch class' place: a front glass, or -(the gap it stands behind) */
static float place(uint32_t pc, uint32_t *back)
{
    int32_t a = W_AT[pc];
    *back = a < 0;
    return a < 0 ? 18.0f + 34.0f * ((float)(-a) - 0.5f) : 18.0f + 34.0f * (float)a;
}
static void spark(float x, float y, float vx, float vy, float life)
{
    uint32_t i = spw++ % 24u;
    sp[i].x = x; sp[i].y = y; sp[i].vx = vx; sp[i].vy = vy; sp[i].life = life;
}
static void sparks(float dt, float grav, uint32_t c, float r)
{
    uint32_t i;
    for (i = 0; i < 24u; i++) if (sp[i].life > 0.0f) {
        sp[i].life -= dt; sp[i].vy += grav * dt;
        sp[i].x += sp[i].vx * dt; sp[i].y += sp[i].vy * dt;
        if (r > 1.5f) star(sp[i].x, sp[i].y, r * clampf(sp[i].life * 2.0f, 0.3f, 1.0f), c, clampf(sp[i].life * 60.0f, 0.0f, 30.0f));
        else dot(sp[i].x, sp[i].y, c, clampf(sp[i].life * 60.0f, 0.0f, 28.0f));
    }
}
static float scr_rnd(void) { static uint32_t s = 99u; s = s * 1664525u + 1013904223u; return (float)(s >> 12) * (1.0f / 1048576.0f); }
static void spoon(float x, float y, float t)    /* a teaspoon come to the rim; t 1 (now) to 0 */
{
    float o = (1.0f - t) * (1.0f - t) * 26.0f, a = clampf(t * 60.0f, 0.0f, 28.0f);
    uint32_t c = CX(0xE8E4DCu);
    x += o; y -= o * 0.35f;
    seg(x + 5.0f, y - 5.0f, x + 26.0f, y - 30.0f, 1.1f, c, (int32_t)a);
    seg(x + 1.5f, y - 1.0f, x + 5.0f, y - 5.5f, 3.1f, c, (int32_t)a);
    seg(x + 1.0f, y - 1.6f, x + 3.6f, y - 5.0f, 0.8f, WHITE, (int32_t)a);
}
static void row(const prof_t *pf, float w, float h, float hb, uint32_t bottles)       /* wine glasses or bottles: laid out as the keys are */
{
    static const uint32_t TINT[7] = {0x2C8C54, 0x9C5C1C, 0x3C78B0, 0xB8D0C8, 0x3C8C44, 0xB06C20, 0x58A0B8};
    static const uint8_t ORD[12] = {1, 3, 6, 8, 10, 0, 2, 4, 5, 7, 9, 11};
    uint32_t i, back;
    for (i = 0; i < 12u; i++) {
        uint32_t pc = ORD[i];
        gl_t g;
        float sh = an_hit[pc] * sin1(wrap1((float)(frame_n % 4u) * 0.27f)) * 1.3f;
        g.x = place(pc, &back) + sh;
        g.y = back ? 134.0f : 170.0f; g.wa = -0.62f;
        g.h = back ? hb : h; g.w = back ? w * 0.80f : w;
        g.fill = clampf(0.62f - 0.034f * (float)pc + an_fill * 0.055f, 0.0f, 0.97f);
        g.tilt = an_tilt; g.lean = 0.0f;
        g.sing = an_sing[pc]; g.hit = an_hit[pc]; g.ph = an_ph[pc];
        g.cd = c_liqd; g.cl = c_liql; g.body = CX(0xC8DCF0u); g.ba = 2u;
        if (bottles) { uint32_t t = TINT[(pc * 5u) % 7u]; g.body = CX(t); g.ba = 13u; g.cd = mix3(CX(t), 0, 14); g.cl = mix3(CX(t), c_liql, 14); }
        if (!back) glow(g.x, 171.0f, w * 1.25f, 5.0f, bottles ? g.body : c_liql, 9.0f + 12.0f * an_hit[pc]);
        glass(pf, &g, back);
        if (bottles && an_sing[pc] > 0.03f) {   /* the breath across the neck */
            uint32_t k;
            for (k = 0; k < 9u; k++) {
                float a = an_ph[pc] * 1.7f + (float)k * 0.37f;
                a -= (float)(int32_t)a;
                seg(g.x - 17.0f + a * 24.0f, g.y - g.h - 3.0f - (float)(k % 3u) * 3.0f - a * a * 7.0f, g.x - 10.0f + a * 24.0f, g.y - g.h - 3.0f - (float)(k % 3u) * 3.0f - a * a * 11.0f, 0.5f, WHITE, (int32_t)(17.0f * an_sing[pc] * (1.0f - a)));
            }
        }
        if (an_strike[pc] > 0.0f) {
            float rx = (float)pf->w[0] * 0.01f * g.w;
            spoon(g.x + rx, g.y - g.h + (bottles ? 30.0f : 9.0f), an_strike[pc]);
            star(g.x + rx, g.y - g.h + (bottles ? 30.0f : 9.0f), 9.0f * an_strike[pc] + 2.0f, WHITE, 32.0f * an_strike[pc]);
        }
    }
}
/* the ice cube: a turned box, its three faces */
static void quad(float cx, float cy, float ax, float ay, float bx, float by, uint32_t c, int32_t a, float shade)
{
    float det = ax * by - ay * bx, ex = fabsf_(ax) + fabsf_(bx), ey = fabsf_(ay) + fabsf_(by), id;
    int32_t x, y;
    if (fabsf_(det) < 0.5f) return;
    id = 1.0f / det;
    for (y = clampi((int32_t)(cy - ey), 0, FH); y < clampi((int32_t)(cy + ey) + 2, 0, FH); y++)
        for (x = clampi((int32_t)(cx - ex), 0, FW); x < clampi((int32_t)(cx + ex) + 2, 0, FW); x++) {
            float dx = (float)x - cx, dy = (float)y - cy, u = fabsf_((dx * by - dy * bx) * id), v = fabsf_((ax * dy - ay * dx) * id), m = u > v ? u : v;
            if (m > 1.0f) continue;
            fb[y * FW + x] = bl(fb[y * FW + x], c, (uint32_t)(int32_t)((float)a * (m > 0.93f ? 1.5f : 0.55f + shade * (0.5f + 0.5f * (u * v)))));
        }
}
static void cube(float x, float y, float r, float ang, uint32_t c)
{
    float cs, sn;
    ang -= (float)(int32_t)ang;
    if (ang < 0.0f) ang += 1.0f;
    cs = cos1(ang) * r; sn = sin1(ang) * r;
    quad(x, y + r * 0.16f, cs, sn, -sn, cs, c, 14, 0.6f);
    quad(x - r * 0.10f, y - r * 0.10f, cs * 0.84f, sn * 0.84f, -sn * 0.84f, cs * 0.84f, WHITE, 9, 0.9f);
    seg(x - (cs - sn) * 0.6f - r * 0.1f, y - (sn + cs) * 0.6f, x - (cs - sn) * 0.6f + cs * 0.8f, y - (sn + cs) * 0.6f + sn * 0.8f, 1.2f, WHITE, 24);
    dot(x + r * 0.2f, y + r * 0.1f, WHITE, 26.0f); dot(x - r * 0.2f, y + r * 0.3f, WHITE, 20.0f); dot(x + r * 0.05f, y - r * 0.25f, WHITE, 16.0f);
}
static void scene_rocks(uint32_t alone, float dt)
{
    gl_t g;
    float sing = 0.0f, hit = 0.0f, q = vis_cube, lean, y, cy, cx, rot, wob;
    uint32_t i;
    static float bob, rota;
    for (i = 0; i < 12u; i++) { if (an_sing[i] > sing) sing = an_sing[i]; if (an_hit[i] > hit) hit = an_hit[i]; }
    lean = (q + 1.0f) * 11.0f;                  /* it is tipped, and the cube goes down the slope */
    g.x = 118.0f; g.y = 166.0f; g.h = 128.0f; g.w = 66.0f; g.wa = -0.72f;
    g.fill = clampf((alone ? 0.10f : 0.50f) + an_fill * 0.04f, 0.0f, 0.94f);
    g.tilt = an_tilt * 0.6f + (q + 1.0f) * 0.09f; g.lean = lean; g.sing = sing; g.hit = hit; g.ph = an_ph[0];
    g.cd = c_liqd; g.cl = c_liql; g.body = CX(0xC8DCF0u); g.ba = 3u;
    glow(120.0f, 167.0f, 100.0f, 13.0f, c_liql, 15.0f + 9.0f * an_beat);
    glow(120.0f, 110.0f, 90.0f, 78.0f, c_liql, 6.0f + 8.0f * hit);
    /* the cube, half out of the drink (or on the floor of the glass) */
    y = g.y - g.h + 107.0f * (1.0f - g.fill * 0.93f) + (alone ? -13.0f : 6.0f);
    if (y > 146.0f - 26.0f) y = 120.0f;
    bob += (an_clack - bob) * 0.5f;
    cx = 118.0f + q * (q > 0.0f ? 14.0f : 20.0f) - 1.0f + lean * (166.0f - y) * (1.0f / 128.0f); wob = 0.0f;
    if (sing > 0.05f && vis_swirl > 0.0f && P.v[P_SWIRL]) {
        cx += (sin1(vis_swirl) * 26.0f + 24.0f - q * 3.0f) * clampf(sing * 1.6f, 0.0f, 1.0f); wob = cos1(vis_swirl) * 5.0f;
        rota += dt * 0.5f;
    }
    rota += clampf(vis_cubev, -14.0f, 14.0f) * dt * 0.06f;
    cy = y + wob - bob * 9.0f; rot = 0.04f + rota + bob * 0.03f;
    cube(cx, cy, alone ? 27.0f : 23.0f, rot, CX(0xB8E4FFu));
    glass(&PF_TUMB, &g, 0);
    for (i = 0; i < 6u; i++) {                  /* the cuts round its base */
        float x = 66.0f + (float)i * 17.4f;
        seg(x + 2.0f, 164.0f, x + 9.0f + lean * 0.1f, 142.0f, 0.6f, WHITE, 10); seg(x + 16.0f, 164.0f, x + 9.0f + lean * 0.1f, 142.0f, 0.6f, WHITE, 6);
    }
    if (an_clack > 0.1f) star(cx + (q > 0.0f ? 24.0f : -24.0f), cy, 20.0f * an_clack, WHITE, 32.0f * an_clack);
    for (i = 0; i < 12u; i++) if (an_strike[i] > 0.0f) {       /* where on the wall the note is: low at the left */
        float x = 120.0f + ((float)i - 5.5f) * 10.0f, t = an_strike[i];
        star(x + lean, 40.0f + 8.0f * (1.0f - fabsf_((float)i - 5.5f) * 0.12f), 14.0f * t, WHITE, 30.0f * t);
        ring(x + lean, 46.0f, 26.0f * (1.0f - t) + 4.0f, 10.0f * (1.0f - t) + 2.0f, c_acc, 20.0f * t, 20.0f * t);
    }
    sparks(dt, 160.0f, WHITE, 1.0f);
}
static void scene_flute(float dt)               /* twelve flutes in a fan, one a semitone, and their bubbles */
{
    uint32_t i, k;
    for (i = 0; i < 12u; i++) {
        gl_t g;
        float u = ((float)i - 5.5f), bx, top, bot;
        g.x = 120.0f + u * 19.4f + an_hit[i] * sin1(wrap1((float)(frame_n % 4u) * 0.27f)) * 1.2f; g.h = 144.0f - 1.35f * u * u; g.y = 172.0f - 0.35f * u * u; g.w = 9.6f; g.wa = -0.55f;
        g.fill = clampf(0.80f - 0.02f * (float)i + an_fill * 0.022f, 0.0f, 0.99f); g.tilt = an_tilt * 1.6f; g.lean = 0.0f;
        g.sing = an_sing[i]; g.hit = an_hit[i]; g.ph = an_ph[i];
        g.cd = c_liqd; g.cl = c_liql; g.body = CX(0xE0ECF4u); g.ba = 2u;
        glow(g.x, g.y, 14.0f, 4.0f, c_liql, 13.0f + 12.0f * an_hit[i]);
        glass(&PF_FLUTE, &g, 0);
        bot = g.y - g.h * 0.36f; top = g.y - g.h + g.h * 0.7f * (1.0f - g.fill * 0.93f) + 2.0f;
        for (k = 0; k < 7u; k++) {              /* the beads, faster when it sounds */
            float a = an_wind * (0.35f + 0.09f * (float)(k & 3u)) + (float)((k * 37u + i * 53u) % 100u) * 0.01f;
            a -= (float)(int32_t)a;
            bx = g.x + sin1(wrap1(a * 0.9f + (float)k * 0.13f)) * 1.8f + ((float)(k % 3u) - 1.0f) * 2.6f * a;
            dot(bx, bot + (top - bot) * a, WHITE, 15.0f + 13.0f * clampf(an_hit[i] + an_sing[i], 0.0f, 1.0f));
        }
        if (an_sing[i] > 0.1f && scr_rnd() < 0.4f) spark(g.x + scr_rnd() * 10.0f - 5.0f, top - 3.0f, scr_rnd() * 16.0f - 8.0f, -36.0f - 40.0f * scr_rnd(), 0.5f);
        if (an_strike[i] > 0.95f) for (k = 0; k < 3u; k++) spark(g.x, top - 4.0f, scr_rnd() * 40.0f - 20.0f, -50.0f - 40.0f * scr_rnd(), 0.6f);
        if (an_strike[i] > 0.0f) star(g.x, g.y - g.h, 11.0f * an_strike[i] + 1.0f, WHITE, 32.0f * an_strike[i]);
    }
    sparks(dt, 70.0f, c_acc, 1.0f);
}
static void scene_armonica(float dt)            /* Franklin's: the bowls nested on a spindle, turning; the finger stays, the glass goes by */
{
    int32_t i;
    float turn = an_wind * 0.9f, lift = 0.0f;
    uint32_t wood = CX(LK->table), k;
    turn -= (float)(int32_t)turn;
    /* the case behind, and the iron spindle */
    for (i = 0; i < 26; i++) { uint32_t x; for (x = 8; x < 232u; x++) px((int32_t)x, 146 + i, mix3(mix3(wood, c_light, i < 2 ? 14 : 5), 0, (uint32_t)(i * 2 / 3)), 30); }
    seg(4.0f, 92.0f, 236.0f, 92.0f, 1.6f, CX(0x907858u), 28); seg(4.0f, 91.0f, 236.0f, 91.0f, 0.4f, WHITE, 18);
    for (i = 23; i >= 0; i--) {                 /* right to left: each bowl in front of the smaller one after it */
        uint32_t pc = (uint32_t)i % 12u, blk = (0x54Au >> pc) & 1u, low = i < 12;
        float s = an_sing[pc], h = an_hit[pc], x = 26.0f + (float)i * 8.3f, ry = 66.0f - (float)i * 1.75f, rx = 7.5f + ry * 0.16f, a, w = sin1(an_ph[pc]) * s * 1.2f;
        uint32_t rim = blk ? CX(0xF4F0E4u) : c_acc;            /* he had them painted by the note */
        int32_t y, y0 = (int32_t)(92.0f - ry), y1 = (int32_t)(92.0f + ry);
        for (y = y0; y <= y1; y++) if ((uint32_t)y < FH) {     /* the glass of it, seen through */
            float v = ((float)y - 92.0f) / ry, q = 1.0f - v * v, hw;
            int32_t xx;
            if (q <= 0.0f) continue;
            hw = fsqrt_(q) * rx;
            for (xx = (int32_t)(x - hw); xx <= (int32_t)(x + hw); xx++) if ((uint32_t)xx < FW) {
                uint32_t al = 3u + (uint32_t)(int32_t)(8.0f * clampf(s + h * 0.4f, 0.0f, 1.0f));
                fb[y * FW + xx] = bl(fb[y * FW + xx], s > 0.03f ? c_liql : CX(0xA8C4CCu), al);
            }
        }
        ring(x, 92.0f, rx + w, ry + w, rim, 12.0f + 18.0f * s, 14.0f + 18.0f * s);
        a = turn + (float)i * 0.077f; a = wrap1(a - (float)(int32_t)a);
        for (k = 0; k < 6u; k++) {              /* its shine, going round with it */
            float b = wrap1(a + (float)k * 0.012f);
            dot(x + cos1(b) * rx, 92.0f + sin1(b) * ry, WHITE, 30.0f - (float)k * 3.0f);
            b = wrap1(b + 0.5f); dot(x + cos1(b) * rx, 92.0f + sin1(b) * ry, WHITE, 14.0f);
        }
        if (s > 0.03f && low) {                 /* the finger on it, wet */
            glow(x, 92.0f - ry, 15.0f, 13.0f, c_acc, 24.0f * s);
            seg(x + 1.0f, 92.0f - ry - 2.0f, x + 7.0f, 92.0f - ry - 17.0f, 2.8f, CX(0xF0C8A8u), (int32_t)(28.0f * clampf(s * 3.0f, 0.0f, 1.0f)));
            star(x, 92.0f - ry, 8.0f, WHITE, 30.0f * s);
            if (scr_rnd() < 0.35f * s) spark(x, 88.0f - ry, scr_rnd() * 14.0f - 7.0f, -22.0f - 20.0f * scr_rnd(), 0.8f);
        }
        if (s > lift) lift = s;
    }
    glow(120.0f, 40.0f, 116.0f, 38.0f, c_acc, 5.0f * lift);
    sparks(dt, -12.0f, c_acc, 1.0f);
}
static void drop(float x, float y, float r, uint32_t c, float lit, float tw)   /* a cut crystal, hanging */
{
    int32_t i, h = (int32_t)(r * 2.6f);
    for (i = 0; i <= h; i++) {
        float t = (float)i / (float)h, hw = (t < 0.62f ? t * 1.62f : (1.0f - t) * 2.63f) * r;
        int32_t xx;
        for (xx = (int32_t)(x - hw + 0.5f); xx <= (int32_t)(x + hw); xx++) {
            uint32_t face = ((float)xx < x - hw * 0.3f) ? 0u : ((float)xx < x + hw * 0.35f) ? 1u : 2u;
            px(xx, (int32_t)y + i, face == 1u ? WHITE : c, (int32_t)((face == 0u ? 13.0f : face == 1u ? 17.0f : 8.0f) + 15.0f * lit));
        }
    }
    if (lit > 0.04f) { glow(x, y + r, r * 3.4f, r * 3.4f, c_acc, 22.0f * lit); star(x, y + r * 1.3f, 5.0f + 9.0f * lit, WHITE, 32.0f * clampf(lit * 1.5f, 0.0f, 1.0f)); }
    else if (tw > 0.93f) star(x - r * 0.3f, y + r, 4.0f, WHITE, (tw - 0.93f) * 330.0f);
}
static void scene_chand(float dt)
{
    static float sw[12];
    static const uint8_t TN[3] = {3, 4, 5};     /* three tiers: 3 + 4 + 5 strands, the twelve notes, low ones below */
    static const float TY[3] = {52.0f, 82.0f, 112.0f}, TR[3] = {42.0f, 74.0f, 104.0f};
    uint32_t t, i, k, pc = 12;
    float sway = (an_tilt * 9.0f + an_fill * 1.6f), cx = 120.0f;
    uint32_t brass = mix3(c_light, CX(0x805020u), 14);
    glow(120.0f, 92.0f, 150.0f, 104.0f, c_light, 9.0f + 5.0f * an_beat);
    seg(cx, 0.0f, cx + sway * 0.4f, 30.0f, 1.3f, brass, 28);
    seg(cx + sway * 0.4f, 30.0f, cx + sway, 124.0f, 2.4f, brass, 28); seg(cx + sway * 0.4f - 1.0f, 30.0f, cx + sway - 1.0f, 124.0f, 0.6f, WHITE, 14);
    glow(cx + sway * 0.4f, 28.0f, 12.0f, 9.0f, WHITE, 16.0f);
    for (t = 0; t < 3u; t++) {
        float tx = cx + sway * (0.5f + 0.25f * (float)t), y = TY[t], r = TR[t];
        ring(tx, y, r, r * 0.15f, brass, 16.0f, 30.0f); ring(tx, y + 1.0f, r, r * 0.15f, brass, 8.0f, 24.0f);
        for (i = 0; i < 9u; i++) {              /* the swags of beads */
            float a = 0.02f + (float)i * 0.0575f, x = tx + cos1(a) * r, y1 = y + sin1(a) * r * 0.15f;
            float x2 = tx + cos1(a + 0.0575f) * r, y2 = y + sin1(a + 0.0575f) * r * 0.15f;
            if (i < 8u) for (k = 1; k < 6u; k++) { float q = (float)k * (1.0f / 6.0f); dot(x + (x2 - x) * q, y1 + (y2 - y1) * q + 22.0f * q * (1.0f - q), k & 1u ? WHITE : c_acc, 20.0f); }
        }
        for (i = 0; i < TN[t] + 1u; i++) {      /* the candles */
            float a = 0.5f + 0.5f * ((float)i + 0.0f) / (float)TN[t], x = tx + cos1(wrap1(a)) * r * 0.985f, fl = 1.0f + 0.16f * sin1(wrap1((float)((frame_n * 7u + i * 31u + t * 17u) % 64u) * (1.0f / 64.0f)));
            y = TY[t] + sin1(wrap1(a)) * r * 0.15f;
            seg(x, y, x, y - 9.0f, 1.5f, CX(0xFFF4E0u), 28);
            glow(x, y - 14.0f, 11.0f * fl, 13.0f * fl, c_light, 22.0f);
            seg(x, y - 12.0f, x, y - 15.0f * fl, 1.2f, WHITE, 32);
        }
    }
    for (t = 0; t < 3u; t++) for (i = 0; i < TN[t]; i++) {      /* the strands: a note each, highest at the top */
        float tx = cx + sway * (0.5f + 0.25f * (float)t), a, x, y, l, s;
        pc--;
        a = 0.5f - 0.5f * ((float)i + 0.5f) / (float)TN[t];
        s = clampf(an_hit[pc] * 0.8f + an_sing[pc], 0.0f, 1.0f);
        sw[pc] += dt * (2.0f + 3.0f * s); if (sw[pc] >= 1.0f) sw[pc] -= 1.0f;
        x = tx + cos1(a) * TR[t] * 0.97f; y = TY[t] + sin1(a) * TR[t] * 0.15f + 2.0f; l = 11.0f + 2.5f * (float)t;
        {
            float dx = sin1(sw[pc]) * (0.4f + 5.0f * s) + an_tilt * 4.0f + sway * 0.15f;
            seg(x, y, x + dx * 0.6f, y + l, 0.5f, WHITE, 15);
            dot(x + dx * 0.3f, y + l * 0.45f, WHITE, 28.0f);
            drop(x + dx, y + l, 5.2f + 1.3f * (float)t, c_liql, s, sin1(wrap1(sw[pc] + (float)pc * 0.083f)));
        }
        if (an_strike[pc] > 0.95f) for (k = 0; k < 4u; k++) spark(x, y + l + 8.0f, scr_rnd() * 50.0f - 25.0f, 6.0f + scr_rnd() * 20.0f, 0.9f);
    }
    glow(120.0f + sway, 178.0f, 118.0f, 16.0f, c_light, 7.0f);
    sparks(dt, 60.0f, c_acc, 3.0f);
}

/* the opening: two glasses come together, and the name */
static void arc(float cx, float cy, float r, float a0, float a1, float w, uint32_t c, int32_t al)
{
    uint32_t i;
    float x = cx + cos1(wrap1(a0)) * r, y = cy + sin1(wrap1(a0)) * r;
    for (i = 1; i <= 14u; i++) {
        float a = a0 + (a1 - a0) * (float)i * (1.0f / 14.0f), nx = cx + cos1(wrap1(a)) * r, ny = cy + sin1(wrap1(a)) * r;
        seg(x, y, nx, ny, w, c, al);
        x = nx; y = ny;
    }
}
static void word(float y, float h, float k)     /* BOLLICINE, k of it lit; h its height */
{
    static const char W[] = "BOLLICINE";
    static const uint8_t ADV[9] = {20, 29, 15, 15, 8, 26, 9, 21, 12};  /* each letter's room, of 26 a height */
    uint32_t i, p;
    int32_t al = (int32_t)(k * 31.0f);
    float u = h * (1.0f / 26.0f), t = y - h * 0.5f, b = y + h * 0.5f, r = h * 0.5f;
    if (al < 1) return;
    for (p = 0; p < 2u; p++) {
        float w = p ? 1.2f : 3.4f, x = 120.0f - 77.0f * u;
        uint32_t c = p ? WHITE : c_acc;
        int32_t a = p ? al : al / 4;
        for (i = 0; i < 9u; i++) {
            float x0 = x, x1 = x + 12.0f * u;
            switch (W[i]) {
            case 'O': arc(x + r * 0.85f, y, r, 0.0f, 0.999f, w, c, a); break;
            case 'C': arc(x + r * 0.85f, y, r, 0.125f, 0.875f, w, c, a); break;
            case 'I': seg(x0 + u, t, x0 + u, b, w, c, a); break;
            case 'N': seg(x0, b, x0, t, w, c, a); seg(x0, t, x0 + 14.0f * u, b, w, c, a); seg(x0 + 14.0f * u, b, x0 + 14.0f * u, t, w, c, a); break;
            case 'L': seg(x0, t, x0, b, w, c, a); seg(x0, b, x1 - 2.0f * u, b, w, c, a); break;
            case 'E': seg(x0, t, x0, b, w, c, a); seg(x0, t, x1 - u, t, w, c, a); seg(x0, y, x1 - 3.0f * u, y, w, c, a); seg(x0, b, x1 - u, b, w, c, a); break;
            default:                            /* B: two bowls on a stem */
                seg(x0, t, x0, b, w, c, a);
                seg(x0, t, x0 + 5.0f * u, t, w, c, a); seg(x0, y, x0 + 6.0f * u, y, w, c, a); seg(x0, b, x0 + 6.0f * u, b, w, c, a);
                arc(x0 + 5.0f * u, y - h * 0.25f, h * 0.25f, 0.75f, 1.25f, w, c, a); arc(x0 + 6.0f * u, y + h * 0.25f, h * 0.25f, 0.75f, 1.25f, w, c, a);
                break;
            }
            x += (float)ADV[i] * u;
        }
    }
}
#define SPLASH_MS 3200u
static uint32_t splash(uint32_t now)            /* 0: over */
{
    static uint32_t rung;
    float t = clampf((float)(int32_t)(now - splash_t0) * 0.001f, 0.0f, 9.0f), d, b, lean;
    uint32_t i, j;
    gl_t g;
    if ((int32_t)(now - splash_t0) > (int32_t)SPLASH_MS) return 0;
    d = clampf(1.0f - t / 0.75f, 0.0f, 1.0f); d = d * d * 90.0f;
    b = t > 0.75f ? (t - 0.75f) : 0.0f;
    if (t > 0.75f && !rung) { rung = 1; push(EV_TOAST, 0, 0); for (rung = 1; rung < 14u; rung++) spark(120.0f, 58.0f, scr_rnd() * 150.0f - 75.0f, -20.0f - 90.0f * scr_rnd(), 1.1f); }
    b = b > 0.0f ? clampf(b * 3.0f, 0.0f, 1.0f) * 13.0f * (1.0f - clampf(1.6f - b, 0.0f, 1.0f) * 0.4f) : 0.0f;
    lean = 13.0f - b * 0.4f;
    g.y = 172.0f; g.h = 122.0f; g.w = 15.0f; g.wa = -0.60f; g.fill = 0.72f; g.sing = 0.0f; g.hit = 0.0f; g.ph = 0.0f;
    g.cd = c_liqd; g.cl = c_liql; g.body = CX(0xE0ECF4u); g.ba = 2u;
    for (i = 0; i < 26u; i++) {                 /* the bubbles, everywhere, and the two glasses in the middle of them */
        float a = t * (0.16f + 0.05f * (float)(i % 5u)) + (float)((i * 37u) % 100u) * 0.01f, r = 1.6f + (float)(i % 4u) * 1.3f, x;
        a -= (float)(int32_t)a;
        x = (float)((i * 61u) % 236u) + sin1(wrap1(a * 0.9f + (float)i * 0.03f)) * 6.0f;
        ring(x, 184.0f - 190.0f * a, r, r, c_acc, 15.0f, 11.0f); dot(x - r * 0.4f, 184.0f - 190.0f * a - r * 0.4f, WHITE, 26.0f);
    }
    for (j = 0; j < 2u; j++) {
        float sd = j ? 1.0f : -1.0f, sl = t > 0.75f ? sin1(wrap1(t * 1.9f - (float)(int32_t)(t * 1.9f))) * clampf(2.4f - t, 0.0f, 1.0f) * 0.8f : 0.0f;
        g.x = 120.0f + sd * (25.5f + d + b * 0.5f); g.lean = -sd * lean; g.tilt = -sd * sl;
        glow(g.x, 173.0f, 28.0f, 6.0f, c_liql, 14.0f);
        glass(&PF_FLUTE, &g, 0);
        for (i = 0; i < 9u; i++) {              /* and the ones inside */
            float a = t * (0.5f + 0.1f * (float)(i & 3u)) + (float)i * 0.29f, y;
            a -= (float)(int32_t)a; y = 126.0f - 50.0f * a;
            dot(g.x + g.lean * (g.y - y) / g.h + ((float)(i % 3u) - 1.0f) * 6.0f * a, y, WHITE, 28.0f);
        }
    }
    if (t > 0.75f) { float k = clampf(1.6f - t, 0.0f, 1.0f); if (k > 0.0f) { star(120.0f, 56.0f, 34.0f * k, WHITE, 32.0f * k); glow(120.0f, 56.0f, 60.0f, 44.0f, WHITE, 26.0f * k); } }
    word(25.0f, 30.0f, clampf((t - 0.8f) * 2.0f, 0.0f, 1.0f) * clampf((3.2f - t) * 3.0f, 0.0f, 1.0f));
    sparks(0.045f, 130.0f, c_acc, 3.0f);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ the words */
static const uint16_t F35[36] = {               /* the small print: 3 x 5, 0..9, A..Z */
    0x7B6F, 0x2C97, 0x73E7, 0x72CF, 0x5BC9, 0x79CF, 0x79EF, 0x7252, 0x7BEF, 0x7BCF, 0x2BED, 0x6BAE,
    0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497, 0x126A, 0x5BAD, 0x4927, 0x5FED, 0x6B6D,
    0x2B6A, 0x6BA4, 0x2B73, 0x6BAD, 0x388E, 0x7492, 0x5B6F, 0x5B6A, 0x5BFD, 0x5AAD, 0x5A92, 0x72A7};
static void tiny(int32_t x, int32_t y, int32_t z, const char *s, uint16_t c)
{
    for (; *s; s++, x += 4 * z) {
        uint32_t g = *s >= '0' && *s <= '9' ? F35[*s - '0'] : *s >= 'A' && *s <= 'Z' ? F35[*s - 'A' + 10] : 0u, b;
        for (b = 0; b < 15u; b++) if ((g >> (14u - b)) & 1u) H->cv_rect(x + (int32_t)(b % 3u) * z, y + (int32_t)(b / 3u) * z, z, z, c);
    }
}
static uint16_t c16(uint32_t h) { return HB_RGB((h >> 16) & 255u, (h >> 8) & 255u, h & 255u); }
static uint8_t *pval(uint32_t i) { return i < N_PV ? &P.v[i] : &set.g[i - N_PV]; }
static void value(uint32_t i, char *p)
{
    static const char *const A[N_ARP] = {"OFF", "UP", "UP DN", "DOWN", "RANDOM", "TOAST"}, *const R[6] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"},
        *const Q[5] = {"OFF", "1/4", "1/8", "1/16", "1/32"};
    uint32_t v = *pval(i);
    switch (i) {
    case P_BEND: put_s(put_u(p, v), " ST"); return;
    case P_BEAT: put_s(p, BEAT[v].name); return;
    case P_ARP: put_s(p, A[v]); return;
    case P_RATE: put_s(p, R[v]); return;
    case P_OCT: put_u(p, v + 1u); return;
    case P_QUANT: put_s(p, Q[v]); return;
    case P_TUNE: if (v < 50u) { *p++ = '-'; put_u(p, (50u - v) * 2u); } else { if (v > 50u) *p++ = '+'; put_u(p, (v - 50u) * 2u); } return;
    default: put_u(p, v); return;
    }
}
static void draw_top(uint32_t now)
{
    static const char *const LS[5] = {"", "PLAY!", "REC", "DUB", "LOOP"};
    char s[32], *p = s;
    uint32_t l = lst;
    int32_t x = 234;
    H->cv_begin(240, 20, c16(LK->top));
    if (toast_until > now) put_s(p, toast);
    else {
        if (set.preset >= N_SND) *p++ = 'U';
        p = put_u(p, set.preset >= N_SND ? set.preset - N_SND + 1u : set.preset + 1u);
        *p++ = ' ';
        put_s(p, P.name);
    }
    H->cv_text(6, 2, 0, s, toast_until > now ? c16(LK->acc) : HB_RGB(255, 255, 255));
    if (l) { x -= H->text_w(0, LS[l]); H->cv_text(x, 2, 0, LS[l], l == L_PLAY ? c16(LK->acc) : HB_RGB(255, 90, 70)); x -= 8; }
    if (run && drums_on) { x -= 9; for (l = 0; l < 9u; l++) H->cv_rect(x + (int32_t)l, 6 + (int32_t)(l / 2u) + (int32_t)(l & 1u), 1, 9 - (int32_t)l, c16(LK->acc)); }
    H->cv_blit(0, 0);
}
static void draw_page(void)                     /* 200..239: what KNOB1..4 do now */
{
    char s[16];
    uint32_t k;
    H->cv_begin(240, 40, HB_RGB(10, 9, 12));
    for (k = 0; k < 4u; k++) {
        uint32_t i = page * 4u + k, f = ((uint32_t)*pval(i) - PLO[i]) * 52u / (uint32_t)(PHI[i] - PLO[i]);
        int32_t x = 5 + (int32_t)k * 60;
        tiny(x, 4, 2, PN[page][k], HB_RGB(170, 164, 172));
        value(i, s);
        H->cv_text(x, 16, 0, s, HB_RGB(255, 255, 255));
        H->cv_rect(x, 35, 52, 2, HB_RGB(52, 48, 58)); H->cv_rect(x, 35, (int32_t)f, 2, c16(LK->acc));
    }
    H->cv_blit(0, 200);
}

/* ------------------------------------------------------------------------------------------------ a picture */
#define BANDS (FH / 20)
static uint32_t band_at = BANDS, band_was[BANDS];              /* the next band to send; what each one last showed */
static void show(void)                          /* one band that has changed, to the panel (it takes the high byte first) */
{
    static uint16_t band[FW * 20] __attribute__((aligned(4)));
    int32_t i;
    while (band_at < BANDS) {
        const uint32_t *s = (const uint32_t *)(const void *)&fb[band_at * FW * 20];
        uint32_t *d = (uint32_t *)(void *)band, h = 2166136261u, y = band_at++;
        for (i = 0; i < FW * 10; i++) { uint32_t w = s[i]; h = (h ^ w) * 16777619u; d[i] = ((w >> 8) & 0x00FF00FFu) | ((w & 0x00FF00FFu) << 8); }
        if (h == band_was[y]) continue;
        band_was[y] = h;
        H->blit(0, FY + (int32_t)y * 20, FW, 20, band);
        return;
    }
}
static void screen(uint32_t full, uint32_t now)
{
    static uint32_t t_f, d_top = ~0u, d_page = ~0u;
    uint32_t i, k;
    float dt;
    if (full) { for (i = 0; i < BANDS; i++) band_was[i] = 0; band_at = BANDS; }
    if (band_at < BANDS) { show(); return; }   /* a picture goes out a band a call: the host's loop runs between them */
    if (now - t_f < 40u && !full) return;
    dt = clampf((float)(now - t_f) * 0.001f, 0.0f, 0.12f);
    t_f = now; frame_n++;
    if (full) d_top = d_page = ~0u;
    k = splash_t0 ? 4u : P.look;                 /* the opening is champagne, whatever the sound */
    if (k != bg_for) { bg_for = k; backdrop(k); d_top = d_page = ~0u; for (i = 0; i < 24u; i++) sp[i].life = 0.0f; }
    an_wind += dt; if (an_wind > 1000.0f) an_wind = 0.0f;
    an_fill += (vis_fill - an_fill) * clampf(dt * 14.0f, 0.0f, 1.0f); an_tilt = clampf(vis_tilt, -1.0f, 1.0f);
    an_beat *= 1.0f - clampf(dt * 6.0f, 0.0f, 1.0f); an_clack *= 1.0f - clampf(dt * 7.0f, 0.0f, 1.0f);
    if (vis_beat != seen_beat) { seen_beat = vis_beat; an_beat = 1.0f; }
    if (vis_clack != seen_clack) { seen_clack = vis_clack; an_clack = 1.0f; for (i = 0; i < 4u; i++) if (P.glass == G_ROCKS) spark(120.0f + vis_cube * 30.0f, 96.0f, scr_rnd() * 80.0f - 40.0f, -40.0f - 60.0f * scr_rnd(), 0.6f); }
    for (i = 0; i < 12u; i++) {
        float h = clampf(vis_hit[i] * 2.6f, 0.0f, 1.0f);
        an_hit[i] += (h - an_hit[i]) * (h > an_hit[i] ? 0.9f : 0.35f);
        an_sing[i] += (vis_sing[i] - an_sing[i]) * 0.5f;
        an_strike[i] -= dt * 5.5f; if (an_strike[i] < 0.0f) an_strike[i] = 0.0f;
        if (vis_n[i] != seen_n[i]) { seen_n[i] = vis_n[i]; an_strike[i] = 1.0f; }
        an_ph[i] = wrap1(an_ph[i] + dt * 1.15f);
    }
    paint_bg();
    if (splash_t0) { if (!splash(now)) splash_t0 = 0; }
    else switch (P.glass) {
    case G_WINE: row(&PF_WINE, 16.6f, 104.0f, 84.0f, 0); break;
    case G_ROCKS: scene_rocks(P.kit, dt); break;
    case G_FLUTE: scene_flute(dt); break;
    case G_ARMON: scene_armonica(dt); break;
    case G_BOTTLE: row(&PF_BOTL, 14.6f, 116.0f, 92.0f, 1); break;
    default: scene_chand(dt); break;
    }
    band_at = 0;
    k = set.preset * 7u + lst * 1009u + (run && drums_on ? 5003u : 0u) + (toast_until > now ? 7919u + toast_until : 0u) + (uint32_t)P.name[0] * 31u;
    if (k != d_top) { d_top = k; draw_top(now); }
    for (k = page, i = 0; i < 4u; i++) k = k * 211u + *pval(page * 4u + i);
    if (k != d_page) { d_page = k; draw_page(); }
}
