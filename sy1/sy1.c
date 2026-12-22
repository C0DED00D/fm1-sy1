/* SPDX-License-Identifier: GPL-3.0-only */
/* SY1: a two-channel analog-style drum synth for the M-VAVE FM-1, after the Pearl Syncussion SY-1.
 * See README.md for the panel, voice.h for the sound.
 *
 * Two channels, as the SY-1: each has its own patch (all of the SY-1's channel controls) and its own voice.
 * The keys play the selected channel chromatically (C4 = its TUNE); PLAY and REC are the two TRIGGER buttons;
 * MIDI channel 1 plays channel 1, MIDI channel 2 channel 2, with the controls on CCs (README).
 *
 * Threads: render() runs in the audio interrupt; ui(), draw() and midi() in the main loop; cb_midi_fast() in
 * the host's MIDI task. Hits reach render() through two one-way rings: the main loop's (at once) and the MIDI
 * task's (each at its own frame, one audio block after it came in, as COWBELL V06 does). The patches are
 * edited in place by the main loop, byte by byte, and render() reads them as they are. */
#include "hb_module.h"

void *memset(void *d, int c, __SIZE_TYPE__ n);
void *memcpy(void *d, const void *s, __SIZE_TYPE__ n);

#ifndef CB_AUDIO
#define CB_AUDIO
#define CB_AUDIO_DATA
#endif

static const hb_host_t *H;
#include "voice.h"

#define NCH 2u                                  /* channels */
#define CH  16u                                 /* frames a control chunk */
#define SR  44100u
#define KEY_C4 7                                /* key 0 is F3 */

/* ---- the patches, and what is saved */
#define STORE_MAGIC 0x31595353u                 /* "SSY1" */
#define STORE_VERSION 2u
typedef struct { uint32_t magic, version; sy_patch_t p[NCH]; uint8_t preset[NCH], pad[2]; } store_t;
static store_t S;

/* ---- hits into render() */
typedef struct { uint8_t ch, vel; int8_t semis; uint8_t pad; uint32_t due; } hit_t;
#define HQ 32u
static hit_t hq[HQ], fq[HQ];                    /* the main loop's (at once), the MIDI task's (at `due`) */
static volatile uint32_t hq_w, hq_r, fq_w, fq_r;
#define FQ_STALE 2048u                          /* frames: a note this late (the sound was stopped) is dropped */
static uint32_t ages;

/* ---- the panel */
static uint8_t sel, page, func, oct;            /* oct: the keys' octave, 0 is -2 .. 4 is +2 */
static uint8_t dirty = 1;
static uint32_t msg_until;
static const char *msg;
static volatile uint8_t trig[NCH];              /* render(): a channel was hit (the main loop lights its button) */
static uint32_t trig_ms[NCH];

static void queue_hit(uint32_t ch, int32_t semis, uint32_t vel)
{
    hit_t *h;
    if (hq_w - hq_r >= HQ) return;
    h = &hq[hq_w % HQ];
    h->ch = (uint8_t)ch; h->semis = (int8_t)semis; h->vel = (uint8_t)vel; h->due = 0;
    __asm__ volatile("" ::: "memory");
    hq_w++;
}

/* ================================================================ the sound */

static CB_AUDIO void start(const hit_t *h)
{
    uint32_t c = h->ch < NCH ? h->ch : 0u;
    sy_hit(c, &S.p[c], h->semis, h->vel ? h->vel : 1u, ++ages);
    trig[c] = 1;
}


#ifdef SY_BENCH
/* the voice budget, measured: every 2 s more voices sound at once (each struck again each second), and each
 * stage's TIMER4 ticks a render() block (64 frames) are kept, mean and worst, for --dump to read */
static const uint8_t BN[] = {0, 1, 2, 4, 6, 8, 10, 12, 16};
static const sy_patch_t BP = {"BENCH", 2, 45, 0, 127, 100, 40, -1, 30, 0, 0, 0, 0, 100, 0, 0, 0, 0};
volatile uint32_t sy_bench[4 + 3 * sizeof BN] __attribute__((used));
static uint32_t bblk, bsum, bmax, bcnt;
static CB_AUDIO void bench_block(uint32_t dt)
{
    uint32_t st = bblk / 1378u, ph = bblk % 1378u, k;
    sy_bench[0] = 0x48434E42u;                  /* 'BNCH' */
    sy_bench[1] = st;
    if (st < sizeof BN) {
        if (ph > 60u) { bsum += dt; bcnt++; if (dt > bmax) bmax = dt; }
        if (ph == 1377u) {
            sy_bench[4 + 3 * st] = BN[st]; sy_bench[5 + 3 * st] = bcnt ? bsum / bcnt : 0; sy_bench[6 + 3 * st] = bmax;
            bsum = bmax = bcnt = 0;
        }
        if (ph == 0u || ph == 689u)
            for (k = 0; k < BN[st]; k++) sy_hit(k, &BP, (int32_t)(k * 5u % 24u), 100u, ++ages);
    }
    bblk++;
}
#endif

static CB_AUDIO void render(int32_t *out, uint32_t n)
{
#ifdef SY_BENCH
    uint32_t bt0 = H->ticks();
#endif
    int32_t mono[CH];
    uint32_t c, i;
#ifdef CB_MIDI_FAST
    uint32_t f0 = cb_frame;
#endif
    while (hq_r != hq_w) { start(&hq[hq_r % HQ]); hq_r++; }
    for (c = 0; c + CH <= n; c += CH) {
#ifdef CB_MIDI_FAST
        while (fq_r != fq_w) {                  /* MIDI notes due in this chunk (or late) */
            const hit_t *f = &fq[fq_r % HQ];
            int32_t d = (int32_t)(f->due - (f0 + c));
            if (d >= (int32_t)CH) break;
            if (d > -(int32_t)FQ_STALE) start(f);
            fq_r++;
        }
#endif
        for (i = 0; i < CH; i++) { mono[i] = 0; __asm__ volatile("" ::: "memory"); }   /* no memset call */
        sy_chunk(mono, CH);
        for (i = 0; i < CH; i++) {              /* soft knee above -6 dB, then the limit */
            int32_t x = mono[i], a = x < 0 ? -x : x;
            if (a > 16384) a = 16384 + ((a - 16384) >> 2);
            if (a > 32767) a = 32767;
            x = x < 0 ? -a : a;
            out[2u * (c + i)] += x;
            out[2u * (c + i) + 1u] += x;
        }
    }
#ifdef SY_BENCH
    bench_block(H->ticks() - bt0);
#endif
}

/* ================================================================ MIDI */

/* the controllers (on MIDI channel 1 or 2, for that channel): 0..127 each, as the knobs */
enum { CC_LEVEL = 7, CC_MODE = 20, CC_TUNE, CC_FINE, CC_DECAY, CC_WIDTH, CC_SPEED, CC_DIR, CC_RANGE, CC_LFO_SPEED,
       CC_LFO_WAVE, CC_LFO_DEPTH, CC_SH, CC_CMOS = 14, CC_HOLD, CC_OSC2, CC_XMOD };

static int midi_ch(uint32_t st) { uint32_t c = st & 15u; return c < NCH ? (int)c : -1; }

static void set_cc(sy_patch_t *p, uint32_t num, uint32_t v)
{
    v &= 127u;
    switch (num) {
    case CC_LEVEL: p->level = (uint8_t)v; break;
    case CC_MODE: p->mode = (uint8_t)(v * 6u / 128u); break;
    case CC_TUNE: p->note = (uint8_t)(24u + v * 72u / 127u); break;
    case CC_FINE: p->fine = (int8_t)((int32_t)v * 100 / 127 - 50); break;
    case CC_DECAY: p->decay = (uint8_t)v; break;
    case CC_WIDTH: p->width = (uint8_t)v; break;
    case CC_SPEED: p->sw_speed = (uint8_t)v; break;
    case CC_DIR: p->sw_dir = (int8_t)(v < 43u ? -1 : v < 85u ? 0 : 1); break;
    case CC_RANGE: p->sw_range = (uint8_t)v; break;
    case CC_LFO_SPEED: p->lfo_speed = (uint8_t)v; break;
    case CC_LFO_WAVE: p->lfo_wave = (uint8_t)(v < 43u ? 0 : v < 85u ? 1 : 2); break;
    case CC_LFO_DEPTH: p->lfo_depth = (uint8_t)v; break;
    case CC_SH: p->sh = v >= 64u; break;
    case CC_CMOS: p->cmos = (uint8_t)v; break;
    case CC_HOLD: p->hold = (uint8_t)v; break;
    case CC_OSC2: p->o2 = (int8_t)((int32_t)v * 48 / 127 - 24); break;
    case CC_XMOD: p->xmod = (uint8_t)v; break;
    default: return;
    }
    dirty = 1;
}

static void midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    int c = midi_ch(st);
    if (c < 0) return;
    if ((st & 0xF0u) == 0x90u && d2) queue_hit((uint32_t)c, (int32_t)(d1 & 127u) - 60, d2 & 127u);
    else if ((st & 0xF0u) == 0xB0u) set_cc(&S.p[c], d1 & 127u, d2);
}
static void note(uint32_t ch, uint32_t key, uint32_t vel) { midi((vel ? 0x90u : 0x80u) | (ch & 15u), key, vel); }
static void cc(uint32_t ch, uint32_t num, uint32_t val) { midi(0xB0u | (ch & 15u), num, val); }

#ifdef CB_MIDI_FAST
/* the host's MIDI task (hb_module.h): a note on, on MIDI channel 1 or 2, played at frame `due`; 1: taken */
int cb_midi_fast(uint32_t st, uint32_t d1, uint32_t d2, uint32_t due)
{
    uint32_t w = fq_w;
    int c = midi_ch(st);
    hit_t *f;
    if ((st & 0xF0u) != 0x90u || !d2 || c < 0 || w - fq_r >= HQ) return 0;
    f = &fq[w % HQ];
    f->ch = (uint8_t)c; f->semis = (int8_t)((int32_t)(d1 & 127u) - 60); f->vel = (uint8_t)(d2 & 127u); f->due = due;
    __asm__ volatile("" ::: "memory");
    fq_w = w + 1u;
    return 1;
}
int cb_clock_fast(uint32_t st, uint32_t ticks, uint32_t due) { (void)st; (void)ticks; (void)due; return 0; }
#endif

/* ================================================================ the panel */

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static void show_msg(const char *s) { msg = s; msg_until = H->ms() + 1200u; dirty = 1; }

static void load_preset(uint32_t c, uint32_t i)
{
    S.preset[c] = (uint8_t)(i % SY_NPRESET);
    S.p[c] = SY_PRESET[S.preset[c]];
    dirty = 1;
}

static void encoder(uint32_t id, int32_t d)
{
    sy_patch_t *p = &S.p[sel];
    int32_t a = d < 0 ? -d : d, step = a > 2 ? d * 3 : d;   /* fast turns go further */
    switch (id) {
    case HB_ENC_PRESETS: {
        int32_t i = (int32_t)S.preset[sel] + (d > 0 ? 1 : -1);
        while (i < 0) i += (int32_t)SY_NPRESET;
        load_preset(sel, (uint32_t)i);
        queue_hit(sel, 0, 100u);                /* heard at once */
        return;
    }
    case HB_ENC_ALGORITHM:
        if (page != 1u) p->mode = (uint8_t)clampi(p->mode + (d > 0 ? 1 : -1), 0, 5);
        else p->sw_dir = (int8_t)clampi(p->sw_dir + (d > 0 ? 1 : -1), -1, 1);
        break;
    case HB_ENC_SELECT:
        if (page != 1u) p->fine = (int8_t)clampi(p->fine + d, -50, 50);
        else p->lfo_wave = (uint8_t)clampi(p->lfo_wave + (d > 0 ? 1 : -1), 0, 2);
        break;
    case HB_ENC_KNOB1:
        if (!page) p->note = (uint8_t)clampi(p->note + (d > 0 ? 1 : -1), 24, 96);
        else if (page == 2u) p->cmos = (uint8_t)clampi(p->cmos + step, 0, 127);
        else p->sw_speed = (uint8_t)clampi(p->sw_speed + step, 0, 127);
        break;
    case HB_ENC_KNOB2:
        if (!page) p->decay = (uint8_t)clampi(p->decay + step, 0, 127);
        else if (page == 2u) p->hold = (uint8_t)clampi(p->hold + step, 0, 127);
        else p->sw_range = (uint8_t)clampi(p->sw_range + step, 0, 127);
        break;
    case HB_ENC_KNOB3:
        if (!page) p->width = (uint8_t)clampi(p->width + step, 0, 127);
        else if (page == 2u) p->o2 = (int8_t)clampi(p->o2 + (d > 0 ? 1 : -1), -24, 24);
        else p->lfo_speed = (uint8_t)clampi(p->lfo_speed + step, 0, 127);
        break;
    case HB_ENC_KNOB4:
        if (!page) p->level = (uint8_t)clampi(p->level + step, 0, 127);
        else if (page == 2u) p->xmod = (uint8_t)clampi(p->xmod + step, 0, 127);
        else p->lfo_depth = (uint8_t)clampi(p->lfo_depth + step, 0, 127);
        break;
    default: return;
    }
    dirty = 1;
}

static int store_save(void)
{
    S.magic = STORE_MAGIC; S.version = STORE_VERSION;
    return H->bank_save(&S, sizeof S);
}

static void button(uint32_t id, uint32_t down)
{
    if (id == HB_BTN_GLO) { func = (uint8_t)down; return; }
    if (!down) return;
    switch (id) {
    case HB_BTN_PLAY: queue_hit(0, 0, 100u); break;           /* TRIGGER 1 */
    case HB_BTN_REC: queue_hit(1, 0, 100u); break;            /* TRIGGER 2 */
    case HB_BTN_SEL: sel ^= 1u; dirty = 1; break;
    case HB_BTN_EDIT: page = (uint8_t)(page < 2u ? page + 1u : 0u); dirty = 1; break;   /* P1, P2, P3 */
    case HB_BTN_FX: S.p[sel].sh ^= 1u; dirty = 1; break;      /* S&H */
    case HB_BTN_OCT_DOWN: if (oct) oct--; dirty = 1; break;
    case HB_BTN_OCT_UP: if (oct < 4u) oct++; dirty = 1; break;
    case HB_BTN_SAVE: show_msg(store_save() == 0 ? "SAVED" : "NOT SAVED"); break;
    default: break;
    }
}

static void ui(uint32_t ev, int32_t arg)
{
    uint32_t id = HB_EV_ID(ev);
    switch (HB_EV_KIND(ev)) {
    case HB_EV_BTN_DOWN: button(id, 1); break;
    case HB_EV_BTN_UP: button(id, 0); break;
    case HB_EV_ENC: encoder(id, arg); break;
    case HB_EV_KEY_DOWN:
        if (id < 27u) queue_hit(sel, (int32_t)id - KEY_C4 + ((int32_t)oct - 2) * 12, arg > 0 ? (uint32_t)arg : 100u);
        break;
    default: break;
    }
}

/* ================================================================ the screen */

#define C_BG    HB_RGB(232, 226, 210)           /* the SY-1's cream panel */
#define C_INK   HB_RGB(40, 36, 32)
#define C_HEAD  HB_RGB(150, 30, 30)
#define C_DIM   HB_RGB(150, 140, 120)
#define C_ACT   HB_RGB(220, 60, 40)

#define NLINE 11u
static char shown[NLINE][28];                   /* what each line shows now: only a change is drawn */
static int8_t lvl_shown[NCH] = {-1, -1};

static char *put(char *q, const char *s) { while (*s) *q++ = *s++; *q = 0; return q; }
static char *put_num(char *q, int32_t v, int sign)
{
    char t[8]; int n = 0;
    if (v < 0) { *q++ = '-'; v = -v; } else if (sign) *q++ = '+';
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 7);
    while (n) *q++ = t[--n];
    *q = 0;
    return q;
}
static char *put_note(char *q, uint32_t note)
{
    static const char NM[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    q = put(q, NM[note % 12u]);
    return put_num(q, (int32_t)(note / 12u) - 1, 0);
}
/* a label and a value, the value from column 96 */
static void line(uint32_t i, int32_t y, const char *label, const char *val, uint16_t fg, uint16_t bg, uint32_t full)
{
    char t[28], *q = put(t, label);
    int32_t k;
    *q++ = '|'; put(q, val);
    for (k = 0; t[k] && shown[i][k] == t[k]; k++) {}
    if (!full && t[k] == shown[i][k]) return;
    for (k = 0; (shown[i][k] = t[k]) != 0; k++) {}
    H->cv_begin(240, 16, bg);
    H->cv_text(8, 0, 0, label, fg);
    H->cv_text(104, 0, 0, val, fg);
    H->cv_blit(0, y);
}

static void draw(uint32_t full)
{
    const sy_patch_t *p = &S.p[sel];
    char v[20], *q;
#ifdef SY_BENCH
    {   /* the voice budget: voices, then mean / worst TIMER4 ticks a block (34,816 is all of a block) */
        uint32_t st;
        (void)p;
        if (full) H->fill(0, 0, 240, 240, C_BG);
        for (st = 0; st < sizeof BN && st < 10u; st++) {
            char l[12];
            q = put_num(l, (int32_t)BN[st], 0); put(q, " V");
            q = put_num(v, (int32_t)sy_bench[5 + 3 * st], 0); q = put(q, " "); put_num(q, (int32_t)sy_bench[6 + 3 * st], 0);
            line(st, (int32_t)st * 22 + 4, l, v, C_INK, C_BG, full);
        }
        return;
    }
#endif
    uint32_t now = H->ms(), c;
    static const char *const DIR[3] = {"DOWN", "OFF", "UP"};
    static const char *const WAVE[3] = {"OFF", "SQUARE", "TRIANGLE"};
    if (full) { H->fill(0, 0, 240, 240, C_BG); }
    if (dirty || full || (msg && now >= msg_until)) {
        if (msg && now >= msg_until) msg = 0;
        dirty = 0;
        q = put(v, "CH "); q = put_num(q, (int32_t)sel + 1, 0); q = put(q, page == 2u ? "  P3" : page ? "  P2" : "  P1");
        line(0, 0, "SY1", v, 0xFFFFu, C_HEAD, full);
        line(1, 24, "PRESET", msg ? msg : SY_PRESET[S.preset[sel]].name, C_INK, C_BG, full);
        if (page != 1u) {
            v[0] = (char)('A' + p->mode); v[1] = 0;
            line(2, 48, "MODE", v, C_INK, C_BG, full);
            q = put_num(v, p->fine, 1); put(q, " CT");
            line(3, 68, "FINE", v, C_INK, C_BG, full);
        }
        if (!page) {
            put_note(v, p->note);          line(4, 96, "TUNE", v, C_INK, C_BG, full);
            put_num(v, p->decay, 0);       line(5, 116, "DECAY", v, C_INK, C_BG, full);
            put_num(v, p->width, 0);       line(6, 136, "WIDTH", v, C_INK, C_BG, full);
            put_num(v, p->level, 0);       line(7, 156, "LEVEL", v, C_INK, C_BG, full);
        } else if (page == 2u) {
            put_num(v, p->cmos, 0);        line(4, 96, "CMOS", v, C_INK, C_BG, full);
            put_num(v, p->hold, 0);        line(5, 116, "HOLD", v, C_INK, C_BG, full);
            q = put_num(v, p->o2, 1); put(q, " ST");
            line(6, 136, "OSC2", v, C_INK, C_BG, full);
            put_num(v, p->xmod, 0);        line(7, 156, "X-MOD", v, C_INK, C_BG, full);
        } else {
            line(2, 48, "SWEEP", DIR[p->sw_dir + 1], C_INK, C_BG, full);
            line(3, 68, "LFO WAVE", WAVE[p->lfo_wave < 3u ? p->lfo_wave : 0], C_INK, C_BG, full);
            put_num(v, p->sw_speed, 0);    line(4, 96, "SPEED", v, C_INK, C_BG, full);
            put_num(v, p->sw_range, 0);    line(5, 116, "RANGE", v, C_INK, C_BG, full);
            put_num(v, p->lfo_speed, 0);   line(6, 136, "LFO SPEED", v, C_INK, C_BG, full);
            put_num(v, p->lfo_depth, 0);   line(7, 156, "LFO DEPTH", v, C_INK, C_BG, full);
        }
        line(8, 180, "S&H", p->sh ? "ON" : "OFF", C_INK, C_BG, full);
        q = put(v, "OCT "); put_num(q, (int32_t)oct - 2, 1);
        line(9, 220, "MIDI 1 / 2", v, C_DIM, C_BG, full);
    }
    for (c = 0; c < NCH; c++) {                 /* each channel's level: a bar, as the SY-1's trigger lamps */
        int32_t a = SYV[c].on ? SYV[c].a : 0, w = a * 100 / 32768;
        int8_t lv = (int8_t)(w / 4);
        if (lv != lvl_shown[c] || full) {
            lvl_shown[c] = lv;
            H->fill(8 + (int32_t)c * 116, 202, 108, 12, C_DIM);
            if (w > 0) H->fill(8 + (int32_t)c * 116, 202, w * 108 / 100, 12, c == sel ? C_ACT : C_INK);
        }
    }
    /* LEDs: PLAY / REC the triggers (lit while that channel's hit is loud), SEL the channel, EDIT page 2, FX S&H,
     * LFO blinks at the selected channel's LFO */
    for (c = 0; c < NCH; c++) {
        if (trig[c]) { trig[c] = 0; trig_ms[c] = now; }
        H->led(c ? HB_BTN_REC : HB_BTN_PLAY, now - trig_ms[c] < 80u);
    }
    H->led(HB_BTN_SEL, sel);
    H->led(HB_BTN_EDIT, page != 0u);
    H->led(HB_BTN_FX, p->sh);
    H->led(HB_BTN_LFO, p->lfo_wave && (int32_t)SYV[sel].lfo < 0);
    (void)func;
}

/* ================================================================ start and stop */

static int init(const hb_host_t *h)
{
    uint32_t c;
    H = h;
    if (H->bank_load(&S, sizeof S) != 0 || S.magic != STORE_MAGIC || S.version != STORE_VERSION) {
        memset(&S, 0, sizeof S);
        load_preset(0, 1);                      /* KICK on 1, SNARE on 2: something to hit at once */
        load_preset(1, 8);
    }
    for (c = 0; c < NCH; c++) {                 /* (a damaged record: back into range) */
        sy_patch_t *p = &S.p[c];
        if (p->mode > 5u) p->mode = 0;
        if (p->sw_dir < -1 || p->sw_dir > 1) p->sw_dir = 0;
        if (p->lfo_wave > 2u) p->lfo_wave = 0;
        if (p->note < 24u || p->note > 96u) p->note = 60;
        if (p->fine < -50 || p->fine > 50) p->fine = 0;
        if (p->o2 < -24 || p->o2 > 24) p->o2 = 0;
        if (S.preset[c] >= SY_NPRESET) S.preset[c] = 0;
    }
    sy_init(H->rand ? H->rand() : 0x5EED1u);    /* each power-on its own component spread */
    sel = 0; page = 0; oct = 2;
    dirty = 1;
    return 0;
}

static void release(void) { sy_cut_all(); }

HB_DESC = {HB_ABI, "SY1", init, release, note, cc, render, ui, draw, 0, 0, HB_F_SCREEN | HB_F_PANEL, midi, 0};
