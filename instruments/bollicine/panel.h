/* SPDX-License-Identifier: GPL-3.0-only */
/* BOLLICINE's controls: the panel, MIDI, what is kept in flash, and the descriptor. */
static uint32_t dirty, t_save;
static void touched(void) { dirty = 1; t_save = H->ms(); rev_ctr++; }
static void patch_fix(patch_t *p)
{
    uint32_t i;
    if (p->glass >= N_GLASS) p->glass = 0;
    if (p->look >= N_LOOK) p->look = 0;
    p->kit = p->kit ? 1u : 0u;
    for (i = 0; i < N_PV; i++) p->v[i] = (uint8_t)clampi(p->v[i], PLO[i], PHI[i]);
    p->name[12] = 0;
}
static void show_name(void)
{
    static char s[28];
    put_s(put_s(s, "BOLLICINE "), P.name);
    if (HB_HOST_HAS(H, sound_name)) H->sound_name(s);
}
static void load_preset(uint32_t i)
{
    uint8_t keep[4];
    uint32_t k;
    for (k = 0; k < 4u; k++) keep[k] = P.v[P_BEAT + k];
    set.preset = (uint8_t)i;
    P = i < N_SND ? SND[i] : bank.p[i - N_SND];
    if (run || lst != L_EMPTY) for (k = 0; k < 4u; k++) P.v[P_BEAT + k] = keep[k];     /* the beat goes on under a new sound */
    push(EV_SOUND, 0, 0);
    show_name();
    touched();
}
static uint32_t same(const patch_t *a, const patch_t *b)
{
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    uint32_t i;
    for (i = 0; i < sizeof *a; i++) if (x[i] != y[i]) return 0;
    return 1;
}
static uint32_t save_slot(void)                 /* SAVE from a factory sound: the first USER slot untouched, then in turn */
{
    uint32_t i;
    for (i = 0; i < N_USER; i++) if (!bank.has[i] && same(&bank.p[i], &SND[i % N_SND])) return i;
    i = set.next % N_USER;                      /* kept with the settings: a restart goes on from here */
    set.next = (uint8_t)((i + 1u) % N_USER);
    return i;
}
static int32_t kacc[4];
static void knob(uint32_t k, int32_t arg)
{
    uint32_t i = page * 4u + k, was;
    uint8_t *v = pval(i);
    int32_t span = PHI[i] - PLO[i], s = arg * 2;
    if (span <= 12) { kacc[k] += arg; s = kacc[k] / 2; kacc[k] -= s * 2; if (!s) return; }      /* a list: a step every two clicks */
    else if (i == P_BPM) s = arg;
    was = *v;
    *v = (uint8_t)clampi((int32_t)*v + s, PLO[i], PHI[i]);
    if (*v == was) return;
    touched();
    if (i == P_ARP && (!was || !*v)) push(EV_ARP, 0, 0);
}
static void go_page(uint32_t p)                 /* HOME on the first page turns to the last, TOUCH (GLO's), for hosts with fewer buttons */
{
    if (!p && !page) p = N_PAGE - 1u;
    page = set.page = (uint8_t)p;
    dirty = 1; t_save = H->ms();
    say(PT[p]);
}
static uint8_t key_note_[27];
static uint32_t t_rec, t_home, home_from;
static void ui(uint32_t ev, int32_t arg)
{
    static const uint8_t PB[N_PAGE] = {HB_BTN_HOME, HB_BTN_EDIT, HB_BTN_LFO, HB_BTN_ENV, HB_BTN_FX, HB_BTN_SEQ, HB_BTN_ARP, HB_BTN_GLO};
    uint32_t id = HB_EV_ID(ev), i, down;
    int32_t n;
    char s[24];
    if (HB_EV_KIND(ev) != HB_EV_BTN_UP && HB_EV_KIND(ev) != HB_EV_KEY_UP) splash_t0 = 0;       /* whatever it is, it also does what it does */
    switch (HB_EV_KIND(ev)) {
    case HB_EV_KEY_DOWN:
        if (id >= 27u) return;
        n = 53 + 12 * set.oct + (int32_t)id;
        i = hb_key_note(H, (uint32_t)n, id, arg ? (uint32_t)arg : 100u);
        key_note_[id] = (uint8_t)i;
        if (i != HB_NO_NOTE) push(EV_ON, i, arg ? (uint32_t)arg : 100u);
        return;
    case HB_EV_KEY_UP:
        if (id < 27u && key_note_[id] != HB_NO_NOTE) {
            hb_key_note(H, key_note_[id], id, 0);
            push(EV_OFF, key_note_[id], 0);
            key_note_[id] = HB_NO_NOTE;
        }
        return;
    case HB_EV_BTN_DOWN: case HB_EV_BTN_UP:
        down = HB_EV_KIND(ev) == HB_EV_BTN_DOWN;
        if (id == HB_BTN_SEL) { pour_btn = down; return; }
        if (id == HB_BTN_REC) {
            if (down) t_rec = H->ms() | 1u;
            else if (t_rec) { t_rec = 0; push(EV_REC, 0, 0); }
            return;
        }
        if (id == HB_BTN_HOME && !down) {       /* held, it was to leave (the host's list, FM-Zero's deck): the page stays */
            if (t_home && H->ms() - t_home > 700u) { page = set.page = (uint8_t)home_from; toast_until = 0; }
            t_home = 0;
            return;
        }
        if (!down) return;
        if (id == HB_BTN_HOME) { t_home = H->ms() | 1u; home_from = page; }
        for (i = 0; i < N_PAGE; i++) if (PB[i] == id) { go_page(i); return; }
        switch (id) {
        case HB_BTN_PLAY: push(EV_PLAY, 0, 0); return;
        case HB_BTN_OCT_DOWN: case HB_BTN_OCT_UP:
            set.oct = (int8_t)clampi(set.oct + (id == HB_BTN_OCT_UP ? 1 : -1), -2, 2);
            put_s(s, "OCTAVE 0"); if (set.oct) { s[7] = set.oct < 0 ? '-' : '+'; put_u(s + 8, (uint32_t)(set.oct < 0 ? -set.oct : set.oct)); }
            say(s); touched();
            return;
        case HB_BTN_SAVE:
            i = set.preset >= N_SND ? set.preset - N_SND : save_slot();
            bank.p[i] = P; bank.has[i] = 1; bank.magic = BANK_MAGIC;
            if (H->bank_save(&bank, sizeof bank) == 0) {
                set.preset = (uint8_t)(N_SND + i);
                put_u(put_s(s, "SAVED IN U"), i + 1u); say(s);
                touched();
            }
            return;
        default: return;
        }
    case HB_EV_ENC:
        switch (id) {
        case HB_ENC_PRESETS: load_preset((uint32_t)clampi((int32_t)set.preset + (arg > 0 ? 1 : -1), 0, N_PRE - 1)); return;
        case HB_ENC_ALGORITHM: P.v[P_RUB] = (uint8_t)clampi(P.v[P_RUB] + arg * 2, 0, 100); put_u(put_s(s, "RUB "), P.v[P_RUB]); say(s); touched(); return;
        case HB_ENC_SELECT:
            set.water = (uint8_t)clampi(set.water + arg, 0, 12);
            if (set.water) put_s(put_u(put_s(s, "WATER -"), set.water), " ST"); else put_s(s, "WATER 0");
            say(s); touched();
            return;
        default: if (id >= HB_ENC_KNOB1 && id <= HB_ENC_KNOB4) knob(id - HB_ENC_KNOB1, arg); return;
        }
    default: return;
    }
}
static void midi_note(uint32_t ch, uint32_t key, uint32_t vel)
{
    uint32_t i;
    if (ch == 9u) {
        if (vel) for (i = 0; i < N_DR; i++) if (GM[i] == key || (key == 35u && i == DR_K)) { push(EV_DRUM, i, vel); break; }
        return;
    }
    push(vel ? EV_ON : EV_OFF, key & 127u, vel);
}
static void midi(uint32_t st_, uint32_t d1, uint32_t d2)
{
    switch (st_ & 0xF0u) {
    case 0x90: midi_note(st_ & 15u, d1, d2); break;
    case 0x80: midi_note(st_ & 15u, d1, 0); break;
    case 0xE0: wheel_bend = (float)((int32_t)(d1 | d2 << 7) - 8192) * (1.0f / 8192.0f); break;
    case 0xC0: if (d1 < N_PRE) load_preset(d1); break;
    case 0xB0:
        switch (d1) {
        case 1: wheel_rub = (float)d2 * (1.0f / 127.0f); break;
        case 7: chvol = (float)d2 * (1.0f / 100.0f); break;
        case 64: push(EV_PED, d2 >= 64u, 0); break;
        case 120: case 123: push(EV_ALLOFF, 0, 0); break;
        default: break;
        }
        break;
    case 0xF0:                                  /* in the audio interrupt (HB_F_MIDI_RT) */
        if (st_ == 0xF8u) { clk_pend++; clk_seen = sample_ctr ? sample_ctr : 1u; }
        else if (st_ == 0xFAu) {
            clk_seen = sample_ctr ? sample_ctr : 1u;   /* the clock leads from here: no step of our own before its first tick */
            play(1, 1); clk_first = 1; clk_pend = 0;
        }
        else if (st_ == 0xFBu) { clk_seen = sample_ctr ? sample_ctr : 1u; run = 1; drums_on = 1; }
        else if (st_ == 0xFCu) play(0, 0);
        break;
    default: break;
    }
}
static void note(uint32_t ch, uint32_t key, uint32_t vel) { midi_note(ch, key & 127u, vel); }
static void cc(uint32_t ch, uint32_t num, uint32_t val) { midi(0xB0u | ch, num, val); }
static void key_play(uint32_t n, uint32_t vel) { push(vel ? EV_ON : EV_OFF, n, vel); }

static void leds(void)
{
    static const uint8_t PB[N_PAGE] = {HB_BTN_HOME, HB_BTN_EDIT, HB_BTN_LFO, HB_BTN_ENV, HB_BTN_FX, HB_BTN_SEQ, HB_BTN_ARP, HB_BTN_GLO};
    uint32_t i, blink = (H->ms() / 200u) & 1u;
    for (i = 0; i < N_PAGE; i++) H->led(PB[i], i == page ? 1u : 2u);
    H->led(HB_BTN_SEL, pour_btn ? 1u : 2u);
    H->led(HB_BTN_PLAY, run ? 1u : 2u);
    H->led(HB_BTN_REC, lst == L_REC || lst == L_DUB || (lst == L_ARM && blink) ? 1u : 2u);
    H->led(HB_BTN_SAVE, 2u); H->led(HB_BTN_OCT_DOWN, set.oct < 0 ? 1u : 2u); H->led(HB_BTN_OCT_UP, set.oct > 0 ? 1u : 2u);
    for (i = 0; i < 27u; i++) {                 /* the glasses that ring glow, the keys held are lit */
        uint32_t pc = (53u + i) % 12u;
        H->led(HB_LED_KEY(i), key_note_[i] != HB_NO_NOTE ? 1u : an_hit[pc] > 0.25f || an_sing[pc] > 0.1f ? 2u : 0u);
    }
}
static void draw(uint32_t full)
{
    static uint32_t t_led;
    uint32_t now = H->ms(), i;
    hb_key0(H, 53 + 12 * set.oct);
    while (mor != mow) { i = mor & 127u; H->midi_send(moq[i].s, moq[i].a, moq[i].b); mor++; }
    if (t_rec && (int32_t)(now - t_rec) > 700) { t_rec = 0; push(EV_ERASE, 0, 0); say("LOOP EMPTY"); }
    screen(full, now);
    if (now - t_led >= 40u) { t_led = now; leds(); }
    if (dirty && now - t_save > 2000u) { set.magic = SET_MAGIC; H->save(&set, sizeof set); dirty = 0; }
}

static int init(const hb_host_t *h)
{
    uint32_t i;
    H = h;
    hb_play_entry(H, key_play);
    for (i = 0; i < 27u; i++) key_note_[i] = HB_NO_NOTE;
    for (i = 0; i < NV; i++) vo[i].ev = NOEV;
    beat_wait = -1;
    if (H->bank_load(&bank, sizeof bank) || bank.magic != BANK_MAGIC) {
        for (i = 0; i < N_USER; i++) { bank.p[i] = SND[i % N_SND]; bank.has[i] = 0; }
        bank.magic = BANK_MAGIC;
    }
    for (i = 0; i < N_USER; i++) { patch_fix(&bank.p[i]); bank.has[i] = bank.has[i] ? 1u : 0u; }
    if (H->load(&set, sizeof set) || set.magic != SET_MAGIC) {
        set.magic = SET_MAGIC;
        set.preset = set.water = set.next = set.page = 0; set.oct = 0;
        set.g[0] = 50; set.g[1] = 3; set.g[2] = 70; set.g[3] = 80;
        P = SND[0];
    }
    patch_fix(&P);
    if (set.preset >= N_PRE) set.preset = 0;
    if (set.water > 12u) set.water = 0;
    set.oct = (int8_t)clampi(set.oct, -2, 2);
    for (i = 0; i < 4u; i++) set.g[i] = (uint8_t)clampi(set.g[i], PLO[N_PV + i], PHI[N_PV + i]);
    if (set.page >= N_PAGE) set.page = 0;
    page = set.page;
    water_cur = (float)set.water;
    derive();
    rev_seen = rev_ctr;
    show_name();
    splash_t0 = H->ms() | 1u;
    H->log("bollicine: ready");
    return 0;
}
static void release(void) { push(EV_ALLOFF, 0, 0); run = 0; drums_on = 0; }

HB_DESC = {HB_ABI, "BOLLICINE", init, release, note, cc, render, ui, draw, 0, 0,
           HB_F_SCREEN | HB_F_PANEL | HB_F_MIDI_RT | HB_F_ASK, midi};
