/* SPDX-License-Identifier: GPL-3.0-only */
/* SY1: a nine-track analog-style drum machine for the M-VAVE FM-1, its sounds after the Pearl Syncussion SY-1,
 * its sequencer after the TR-8S. See README.md for the panel, voice.h for the sound.
 *
 * Nine tracks (BD SD LT MT HT CH OH MTL ZAP), each with its own SY-1 patch and its own voice: a track struck
 * again restarts its own voice from where it is, as a real SY-1 channel does, so no track ever cuts another's
 * tail. VOICES can lower how many sound at once (the quietest is faded out for a new hit), in case a real FM-1
 * runs short. The closed hat chokes the open hat.
 *
 * The sequencer: 16 steps a track, an accent on any step, 16 patterns, TEMPO 40..240, SWING 50..75 %, LENGTH
 * 1..16, and MIDI clock in (F8 / FA / FB / FC). It runs inside render(), so every step starts on its own
 * 16-frame chunk (0.36 ms), whatever the main loop is doing.
 *
 * Threads: render() runs in the audio interrupt; ui(), draw() and midi() in the main loop; sy_midi_fast() and
 * sy_clock_fast() in the host's MIDI task. Hits reach render() through one-way rings: the main loop's (at once),
 * the MIDI task's notes (each at its own frame, one audio block after it came in) and its
 * clock bytes (the same way). The patches and patterns are edited in place by the main loop, byte by byte, and
 * render() reads them as they are. */
#include "hb_module.h"

void *memset(void *d, int c, __SIZE_TYPE__ n);
void *memcpy(void *d, const void *s, __SIZE_TYPE__ n);

#ifndef SY_AUDIO
#define SY_AUDIO
#define SY_AUDIO_DATA
#endif

static const hb_host_t *H;
#ifndef SY_NV
#define SY_NV 9u                                /* a voice a track */
#endif
#include "voice.h"

#define NT   9u                                 /* tracks */
#define NS   16u                                /* steps */
#define NPAT 16u                                /* patterns */
#define CH   16u                                /* frames a control chunk */
#define SR   44100u
/* the FM-1's 27 keys, 0 (F3) to 26 (G5): the 16 lower (white) ones are the steps, the first nine upper (black) ones
 * the tracks; the last two, D#5 and F#5, do nothing */
static const uint8_t STEP_KEY[NS] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t TRACK_KEY[NT] = {1, 3, 5, 8, 10, 13, 15, 17, 20};
#define T_CH 5u                                 /* the closed hat, which chokes */
#define T_OH 6u                                 /* the open hat */
#define VEL_STEP 96u                            /* a step's velocity, and an accented one's */
#define VEL_ACC  127u

static const char TNAME[NT][4] = {"BD", "SD", "LT", "MT", "HT", "CH", "OH", "MTL", "ZAP"};
static const uint8_t TPRESET[NT] = {1, 8, 0, 13, 11, 7, 12, 4, 2};   /* KICK SNARE TOM MID-TOM HI-TOM HAT OPEN-HAT METAL ZAP */
static const uint8_t GM[NT][3] = {{35, 36, 0}, {38, 40, 0}, {41, 43, 45}, {47, 48, 0}, {50, 0, 0}, {42, 44, 0}, {46, 0, 0},
                                  {49, 51, 56}, {37, 39, 0}};   /* General MIDI drum notes on MIDI channel 10 */

/* ---- the kit, the patterns, and what is saved */
#define STORE_MAGIC 0x314B5953u                 /* "SYK1" */
#define STORE_VERSION 3u
typedef struct { uint16_t on[NT], acc[NT]; } pat_t;
typedef struct {
    uint32_t magic, version;
    sy_patch_t p[NT];
    uint8_t preset[NT];
    uint8_t tempo, swing, len, voices, cur, pad;
    uint16_t mute;                              /* a bit a track */
    pat_t pat[NPAT];
} store_t;
static store_t S;

/* a track's sound as V05 to V07 saved it: before SINE */
typedef struct {
    char name[10];
    uint8_t mode, note; int8_t fine; uint8_t decay, width, sw_speed; int8_t sw_dir;
    uint8_t sw_range, lfo_speed, lfo_wave, lfo_depth, sh, level, cmos, hold; int8_t o2; uint8_t xmod;
} patch_old_t;
typedef struct {                                /* what V06 and V07 saved (read once, by store_from_v2()) */
    uint32_t magic, version;
    patch_old_t p[NT];
    uint8_t preset[NT];
    uint8_t tempo, swing, len, voices, cur, pad;
    uint16_t mute;
    pat_t pat[NPAT];
} store2_t;

/* what V05 saved: eight tracks, no MT (read once, by store_from_v1()) */
#define NT1 8u
typedef struct {
    uint32_t magic, version;
    patch_old_t p[NT1];
    uint8_t preset[NT1];
    uint8_t tempo, swing, len, voices, mute, cur, pad[2];
    struct { uint16_t on[NT1], acc[NT1]; } pat[NPAT];
} store1_t;
#define T_MT 3u                                 /* the mid tom, new in V06: V05's tracks from here on moved up one */

/* ---- hits into render() */
typedef struct { uint8_t t, vel; int8_t semis; uint8_t pad; uint32_t due; } hit_t;
#define HQ 32u
static hit_t hq[HQ], fq[HQ];                    /* the main loop's (at once), the MIDI task's (at `due`) */
static volatile uint32_t hq_w, hq_r, fq_w, fq_r;
typedef struct { uint32_t st, due; } clk_t;
static clk_t cq[HQ];                            /* MIDI clock bytes, at `due` */
static volatile uint32_t cq_w, cq_r;
#define FQ_STALE 2048u                          /* frames: a note this late (the sound was stopped) is dropped */
static uint32_t ages;

/* ---- the sequencer (render() runs it; the main loop asks through these) */
static volatile uint8_t play_cmd;               /* main loop -> render(): 1 start, 2 stop */
static volatile uint8_t playing, ext_clock;     /* render() -> main loop */
static volatile uint8_t step_now = 0xFF;        /* the step playing (0xFF: stopped) */
static volatile uint8_t step_frac;              /* how far through it, 0..255 */
static volatile uint8_t next_pat = 0xFF;        /* a pattern to change to at the next bar (0xFF: none) */
static volatile uint16_t rec_skip;              /* tracks recorded onto the coming step: not struck again there */
static volatile uint8_t rec_skip_step;
static int32_t sq_left, sq_len;                 /* frames (Q8) to the next step, and this step's length */
static uint32_t sq_pair, sq_first, sq_rem;      /* this pair of steps' length, its first step's, the carry (no drift) */
static uint32_t ck_cnt, ck_since = SR, ck_iv = 1837u * 256u, ck_armed;   /* the external clock */
static int32_t ck_wait = -1;                    /* frames (Q8) to a swung step under the external clock */
static uint32_t ck_pend;                        /* ... and that step */
static uint8_t ck_resume = 0xFF;                /* where FC stopped, for FB */

/* ---- the panel */
static uint8_t sel, page, func, rec, acc_mode, mix;   /* mix: the MIX screen, every track's LEVEL */
static uint8_t dirty = 1;
static uint32_t msg_until;
static const char *msg;
static volatile uint8_t trig[NT];               /* render(): a track was struck (the main loop flashes it) */
static uint32_t flash_ms[NT];

static void queue_hit(uint32_t t, int32_t semis, uint32_t vel)
{
    hit_t *h;
    if (hq_w - hq_r >= HQ || t >= NT) return;
    h = &hq[hq_w % HQ];
    h->t = (uint8_t)t; h->semis = (int8_t)semis; h->vel = (uint8_t)vel; h->due = 0;
    __asm__ volatile("" ::: "memory");
    hq_w++;
}

/* ================================================================ the sound */

#ifdef SY_TRACE
/* the test build: every strike, with its frame, for the emulator's memory dump (tools/emu_suite.py) */
#define TR_N 4096u
volatile uint32_t sy_trace[2u * TR_N] __attribute__((used));
volatile uint32_t sy_trace_n __attribute__((used));
volatile uint32_t sy_load_max __attribute__((used));   /* render()'s worst share of a block, per mille */
static uint32_t tr_frame, tr_src;
#define TRACE(t, vel, semis) do { uint32_t i_ = sy_trace_n % TR_N; sy_trace[2u * i_] = tr_frame; \
    sy_trace[2u * i_ + 1u] = (t) | ((vel) << 8) | (((uint32_t)(semis) & 0xFFu) << 16) | (tr_src << 24); sy_trace_n++; } while (0)
#else
#define TRACE(t, vel, semis) do {} while (0)
#endif

/* track t struck: its own voice, from where it is; VOICES: the quietest other voice fades if too many sound */
static SY_AUDIO void strike(uint32_t t, int32_t semis, uint32_t vel)
{
    uint32_t k, n = 0, q = NT;
    int32_t qa = 0x7FFFFFFF;
    if (t >= NT) return;
    for (k = 0; k < NT; k++) {
        if (k == t || !SYV[k].on || SYV[k].fade) continue;
        n++;
        if (SYV[k].a < qa) { qa = SYV[k].a; q = k; }
    }
    if (n >= S.voices && q < NT) sy_fade(q);
#ifndef SY_STRESS
    if (t == T_CH) sy_fade(T_OH);
#endif
    sy_hit(t, &S.p[t], semis, vel ? vel : 1u, ++ages);
    TRACE(t, vel, semis);
    trig[t] = 1;
}

/* one step of the current pattern */
static SY_AUDIO void play_step(uint32_t s)
{
    const pat_t *p = &S.pat[S.cur < NPAT ? S.cur : 0];
    uint32_t t, bit = 1u << s;
    for (t = 0; t < NT; t++) {
        if (!(p->on[t] & bit) || (S.mute >> t & 1u)) continue;
        if ((rec_skip >> t & 1u) && rec_skip_step == s) { rec_skip &= (uint16_t)~(1u << t); continue; }
#ifdef SY_TRACE
        tr_src = 2u;
#endif
        strike(t, 0, (p->acc[t] & bit) ? VEL_ACC : VEL_STEP);
    }
    step_now = (uint8_t)s;
}

/* the next step: a new bar takes a waiting pattern */
static SY_AUDIO uint32_t next_step(void)
{
    uint32_t n = step_now >= NS ? 0u : step_now + 1u, len = S.len ? S.len : NS;
    if (n >= len) n = 0;
    if (!n && next_pat < NPAT) { S.cur = next_pat; next_pat = 0xFF; }
    return n;
}

static SY_AUDIO uint32_t swing_pc(void) { return S.swing < 50u ? 50u : S.swing > 75u ? 75u : S.swing; }

/* this step's length under the internal clock, frames Q8: a pair of steps is an eighth note, SWING % of it the
 * first. The eighth's fraction of 1/256 frame is carried over, so the steps keep to the tempo exactly over any
 * length of time. (32-bit sums only: no division helper from flash in the audio interrupt.) */
static SY_AUDIO int32_t step_len(uint32_t s)
{
    uint32_t bpm = S.tempo < 40u ? 40u : S.tempo, sw = swing_pc();
    if (!(s & 1u) || !sq_pair) {                /* a new pair */
        sq_pair = SR * 30u * 256u / bpm;
        sq_rem += SR * 30u * 256u % bpm;
        if (sq_rem >= bpm) { sq_rem -= bpm; sq_pair++; }
        sq_first = sq_pair * sw / 100u;
        return (int32_t)sq_first;
    }
    return (int32_t)(sq_pair - sq_first);
}

static SY_AUDIO void seq_stop(void) { playing = 0; step_now = 0xFF; ck_wait = -1; }

/* the sequencer over one chunk, starting at frame f0 of the host's count */
static SY_AUDIO void seq_chunk(uint32_t f0)
{
    uint32_t c = play_cmd;
    if (c) {
        play_cmd = 0;
        if (c == 1u && !ext_clock) { playing = 1; step_now = 0xFF; sq_left = 0; sq_pair = 0; sq_rem = 0; }
        if (c == 2u) seq_stop();
    }
    /* the external clock: 6 clocks a step, the first after FA starting the bar */
    if (ck_since < SR) ck_since += CH;
    if (ck_since > SR / 2u && ext_clock) { ext_clock = 0; ck_armed = 0; seq_stop(); }   /* the clock stopped */
    while (cq_r != cq_w) {
        const clk_t *k = &cq[cq_r % HQ];
        if ((int32_t)(k->due - f0) >= (int32_t)CH) break;
        switch (k->st) {
        case 0xF8u:
            if (ck_since < SR / 4u) ck_iv = (ck_iv * 7u + ck_since * 256u) / 8u;   /* frames a clock, Q8 */
            ck_since = 0;
            ext_clock = 1;
            if (ck_armed) { ck_armed = 0; playing = 1; step_now = 0xFF; ck_cnt = 0; }
            if (playing && ck_cnt++ % 6u == 0u) {
                uint32_t n = next_step();
                ck_wait = (n & 1u) ? (int32_t)(ck_iv * 6u * (2u * swing_pc() - 100u) / 100u) : 0;
                if (ck_wait <= 0) { ck_wait = -1; play_step(n); }
                else ck_pend = n;               /* SWING: the second 16th of a pair, later */
            }
            break;
        case 0xFAu: seq_stop(); ck_resume = 0xFF; ck_armed = 1; ext_clock = 1; ck_since = 0; break;
        case 0xFBu:                             /* continue: the step after the one FC stopped on */
            ck_armed = 0; ext_clock = 1; ck_since = 0;
            if (!playing) { playing = 1; step_now = ck_resume; ck_cnt = 0; }
            break;
        case 0xFCu: ck_armed = 0; if (playing) ck_resume = step_now; seq_stop(); break;
        default: break;
        }
        cq_r++;
    }
    if (ck_wait >= 0) {
        ck_wait -= (int32_t)(CH << 8);
        if (ck_wait < 0) { ck_wait = -1; if (playing) play_step(ck_pend); }
    }
    if (ext_clock) {
        if (playing) step_frac = (uint8_t)((ck_cnt + 5u) % 6u * 42u);
        return;
    }
    /* the internal clock */
    if (!playing) return;
    sq_left -= (int32_t)(CH << 8);
    while (sq_left <= 0) {
        uint32_t n = next_step();
        play_step(n);
        sq_len = step_len(n);
        sq_left += sq_len;
    }
    step_frac = (uint8_t)((((uint32_t)(sq_len - sq_left) >> 8) * 255u) / (((uint32_t)sq_len >> 8) + 1u));
}

#ifdef SY_STRESS
static volatile uint32_t ld_mean, ld_max;       /* render()'s share of each block, per mille: mean, worst */
static uint32_t ld_sum, ld_n, ld_hi, ld_keys, ld_lastkey;
#endif

static SY_AUDIO void render(int32_t *out, uint32_t n)
{
    int32_t mono[CH];
    uint32_t c, i;
#ifdef SY_STRESS
    uint32_t lt0 = H->ticks();
#endif
#ifdef SY_MIDI_FAST
    uint32_t f0 = sy_frame;
#else
    static uint32_t fr;
    uint32_t f0 = fr;
    fr += n;
#endif
#ifdef SY_TRACE
    uint32_t lt0 = H->ticks();
    tr_frame = f0; tr_src = 0;
#endif
    while (hq_r != hq_w) { const hit_t *h = &hq[hq_r % HQ]; strike(h->t, h->semis, h->vel); hq_r++; }
    for (c = 0; c + CH <= n; c += CH) {
#ifdef SY_TRACE
        tr_frame = f0 + c; tr_src = 1;
#endif
        while (fq_r != fq_w) {                  /* MIDI notes due in this chunk (or late) */
            const hit_t *f = &fq[fq_r % HQ];
            int32_t d = (int32_t)(f->due - (f0 + c));
            if (d >= (int32_t)CH) break;
            if (d > -(int32_t)FQ_STALE) strike(f->t, f->semis, f->vel);
            fq_r++;
        }
#ifdef SY_TRACE
        tr_src = 2;
#endif
        seq_chunk(f0 + c);
        for (i = 0; i < CH; i++) { mono[i] = 0; __asm__ volatile("" ::: "memory"); }   /* no memset call */
        sy_chunk(mono, CH);
        for (i = 0; i < CH; i++) {              /* -4 dB for the tracks, a soft knee above -6 dB, the limit */
            int32_t x = (mono[i] * 5) >> 3, a = x < 0 ? -x : x;
            if (a > 16384) a = 16384 + ((a - 16384) >> 2);
            if (a > 32767) a = 32767;
            x = x < 0 ? -a : a;
            out[2u * (c + i)] += x;
            out[2u * (c + i) + 1u] += x;
        }
    }
#ifdef SY_TRACE
    {
        uint32_t pm = (H->ticks() - lt0) * 1000u / (n * 544u);
        if (pm > sy_load_max && f0 > 44100u) sy_load_max = pm;   /* (not the first second: the boot) */
    }
#endif
#ifdef SY_STRESS
    {   /* TIMER4: 24 MHz; a block of n frames lasts n * 24e6 / 44118 ticks */
        uint32_t pm = (H->ticks() - lt0) * 1000u / (n * 544u);
        ld_sum += pm; ld_n++; if (pm > ld_hi) ld_hi = pm;
        if (ld_n == 512u) { ld_mean = ld_sum / ld_n; ld_max = ld_hi; ld_sum = ld_n = ld_hi = 0; }
    }
#endif
}

/* ================================================================ MIDI */

/* SY-1 or SINE. The knobs they share stay as they are; SINE's own get a start the first time */
static void set_engine(sy_patch_t *p, uint32_t sine)
{
    if (sine && !p->mtune) { p->mtune = (uint8_t)(p->note + 7u); p->mlevel = 64; p->strike = 30; }
    if (!sine && p->lfo_wave > 2u) p->lfo_wave -= 2u;
    p->eng = (uint8_t)sine;
}

/* the controllers (on MIDI channels 1..9, for that track): 0..127 each, as the knobs */
enum { CC_LEVEL = 7, CC_SINE = 12, CC_STRIKE, CC_CMOS, CC_HOLD, CC_OSC2, CC_XMOD, CC_MTUNE, CC_MLEVEL, CC_MODE, CC_TUNE, CC_FINE, CC_DECAY, CC_WIDTH,
       CC_SPEED, CC_DIR, CC_RANGE, CC_LFO_SPEED, CC_LFO_WAVE, CC_LFO_DEPTH, CC_SH };

/* a note's track: MIDI channel 10 by the General MIDI drum map, channels 1..9 a track each, chromatically
 * (C4 at its TUNE); -1 none */
static int note_track(uint32_t st, uint32_t key, int32_t *semis)
{
    uint32_t c = st & 15u, t, j;
    *semis = 0;
    if (c == 9u) {
        for (t = 0; t < NT; t++) for (j = 0; j < 3u; j++) if (GM[t][j] && GM[t][j] == key) return (int)t;
        return -1;
    }
    if (c < NT) { *semis = (int32_t)(key & 127u) - 60; return (int)c; }
    return -1;
}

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
    case CC_LFO_WAVE: p->lfo_wave = (uint8_t)(p->eng ? v * 5u / 128u : v < 43u ? 0 : v < 85u ? 1 : 2); break;
    case CC_SINE: set_engine(p, v >= 64u); break;
    case CC_STRIKE: p->strike = (uint8_t)v; break;
    case CC_MTUNE: p->mtune = (uint8_t)(12u + v * 108u / 127u); break;
    case CC_MLEVEL: p->mlevel = (uint8_t)v; break;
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
    int32_t semis;
    int t;
    if ((st & 0xF0u) == 0x90u && d2) {
        t = note_track(st, d1 & 127u, &semis);
        if (t >= 0) queue_hit((uint32_t)t, semis, d2 & 127u);
    } else if ((st & 0xF0u) == 0xB0u && (st & 15u) < NT) set_cc(&S.p[st & 15u], d1 & 127u, d2);
}
static void note(uint32_t ch, uint32_t key, uint32_t vel) { midi((vel ? 0x90u : 0x80u) | (ch & 15u), key, vel); }
static void cc(uint32_t ch, uint32_t num, uint32_t val) { midi(0xB0u | (ch & 15u), num, val); }

#ifdef SY_MIDI_FAST
/* the host's MIDI task (hb_module.h): a note on for a track, played at frame `due`; 1: taken */
int sy_midi_fast(uint32_t st, uint32_t d1, uint32_t d2, uint32_t due)
{
    uint32_t w = fq_w;
    int32_t semis;
    int t;
    hit_t *f;
    if ((st & 0xF0u) != 0x90u || !d2 || w - fq_r >= HQ) return 0;
    t = note_track(st, d1 & 127u, &semis);
    if (t < 0) return 0;
    f = &fq[w % HQ];
    f->t = (uint8_t)t; f->semis = (int8_t)semis; f->vel = (uint8_t)(d2 & 127u); f->due = due;
    __asm__ volatile("" ::: "memory");
    fq_w = w + 1u;
    return 1;
}
/* MIDI clock, start, continue, stop: the sequencer follows them, each at its own frame */
int sy_clock_fast(uint32_t st, uint32_t ticks, uint32_t due)
{
    uint32_t w = cq_w;
    (void)ticks;
    if ((st != 0xF8u && st != 0xFAu && st != 0xFBu && st != 0xFCu) || w - cq_r >= HQ) return 0;
    cq[w % HQ].st = st; cq[w % HQ].due = due;
    __asm__ volatile("" ::: "memory");
    cq_w = w + 1u;
    return 1;
}
#endif

/* ================================================================ the panel */

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static void show_msg(const char *s) { msg = s; msg_until = H->ms() + 1200u; dirty = 1; }

static void load_preset(uint32_t t, uint32_t i)
{
    S.preset[t] = (uint8_t)(i % SY_NPRESET);
    S.p[t] = SY_PRESET[S.preset[t]];
    dirty = 1;
}

static void kit_defaults(void)
{
    uint32_t t;
    memset(&S, 0, sizeof S);
    for (t = 0; t < NT; t++) load_preset(t, TPRESET[t]);
    S.tempo = 120; S.swing = 50; S.len = NS; S.voices = NT;
    /* pattern 1: something to start from */
    S.pat[0].on[0] = 0x1111u;                   /* BD on the beats */
    S.pat[0].on[1] = 0x1010u;                   /* SD on 2 and 4 */
    S.pat[0].on[T_CH] = 0x1111u;                   /* CH on the beats, OH on the offbeats */
    S.pat[0].on[T_OH] = 0x4444u;
    S.pat[0].acc[0] = 0x0001u;
#ifdef SY_STRESS
    /* the load test: every track on every step, ringing as long as it can, playing from power-on */
    for (t = 0; t < NT; t++) { S.pat[0].on[t] = 0xFFFFu; S.p[t].decay = 127; S.p[t].hold = 0; }
#endif
}

#define NPAGE 4u                                /* SOUND, SWEEP / LFO, CMOS / HOLD, SEQUENCER */

/* LEVEL on MIX's bar of 16: the level a lower key sets, and how many keys that lights */
#define MIX_LEVEL(s) ((((s) + 1u) * 127u + 8u) / 16u)
static uint32_t mix_keys(uint32_t level) { uint32_t n = (level * 16u + 63u) / 127u; return n || !level ? n : 1u; }

/* every track but the selected one louder or softer together, as far as the first of them can go: the balance
 * between them stays */
static void mix_others(int32_t d)
{
    uint32_t t;
    for (t = 0; t < NT; t++) if (t != sel) {
        int32_t l = S.p[t].level;
        if (l + d > 127) d = 127 - l;
        if (l && l + d < 1) d = 1 - l;          /* (one that is silent already does not hold the others) */
    }
    for (t = 0; t < NT; t++) if (t != sel && S.p[t].level) S.p[t].level = (uint8_t)(S.p[t].level + d);
}

static void encoder(uint32_t id, int32_t d)
{
    sy_patch_t *p = &S.p[sel];
    int32_t a = d < 0 ? -d : d, step = a > 2 ? d * 3 : d;   /* (the host gathers clicks: fast turns go further) */
    if (id == HB_ENC_PRESETS) {                 /* a sound into the selected track */
        int32_t i = (int32_t)S.preset[sel] + d;
        while (i < 0) i += (int32_t)SY_NPRESET;
        {   /* the track stays as much louder or softer than its sound's own level as it was set */
            int32_t was = p->level, off = was - SY_PRESET[S.preset[sel] % SY_NPRESET].level;
            load_preset(sel, (uint32_t)i);
            p->level = (uint8_t)(was ? clampi(p->level + off, 1, 127) : 0);
        }
        if (!playing) queue_hit(sel, 0, 100u);  /* heard at once */
        return;
    }
    if (mix) {
        if (id == HB_ENC_SELECT) sel = (uint8_t)clampi((int32_t)sel + d, 0, NT - 1u);
        else if (id == HB_ENC_KNOB3) mix_others(step);
        else if (id == HB_ENC_KNOB4) p->level = (uint8_t)clampi(p->level + step, 0, 127);
        else return;
        dirty = 1;
        return;
    }
    if (page == 3u) {                           /* the sequencer */
        switch (id) {
        case HB_ENC_ALGORITHM: {
            uint32_t n = (uint32_t)clampi((int32_t)(next_pat < NPAT ? next_pat : S.cur) + d, 0, NPAT - 1u);
            if (playing) next_pat = (uint8_t)n; else S.cur = (uint8_t)n;
            break;
        }
        case HB_ENC_SELECT: sel = (uint8_t)clampi((int32_t)sel + d, 0, NT - 1u); break;
        case HB_ENC_KNOB1: S.tempo = (uint8_t)clampi(S.tempo + step, 40, 240); break;
        case HB_ENC_KNOB2: S.swing = (uint8_t)clampi(S.swing + d, 50, 75); break;
        case HB_ENC_KNOB3: S.len = (uint8_t)clampi(S.len + d, 1, NS); break;
        case HB_ENC_KNOB4: S.voices = (uint8_t)clampi(S.voices + d, 1, NT); break;
        default: return;
        }
        dirty = 1;
        return;
    }
    if (!page && p->eng) switch (id) {          /* SINE: OSC2's two on the first page, for FINE and LEVEL */
    case HB_ENC_SELECT: p->mtune = (uint8_t)clampi(p->mtune + d, 12, 120); dirty = 1; return;
    case HB_ENC_KNOB4: p->mlevel = (uint8_t)clampi(p->mlevel + step, 0, 127); dirty = 1; return;
    default: break;
    }
    if (page == 2u && p->eng) switch (id) {     /* SINE's MOD page: those, STRIKE and HOLD */
    case HB_ENC_KNOB1: p->strike = (uint8_t)clampi(p->strike + step, 0, 127); dirty = 1; return;
    case HB_ENC_KNOB3: return;
    case HB_ENC_KNOB4: p->level = (uint8_t)clampi(p->level + step, 0, 127); dirty = 1; return;
    default: break;                             /* (HOLD is KNOB2 for both kinds) */
    }
    switch (id) {
    case HB_ENC_ALGORITHM:
        if (page != 1u) p->mode = (uint8_t)clampi(p->mode + d, 0, 5);
        else p->sw_dir = (int8_t)clampi(p->sw_dir + d, -1, 1);
        break;
    case HB_ENC_SELECT:
        if (page != 1u) p->fine = (int8_t)clampi(p->fine + d, -50, 50);
        else p->lfo_wave = (uint8_t)clampi(p->lfo_wave + d, 0, p->eng ? 4 : 2);
        break;
    case HB_ENC_KNOB1:
        if (!page) p->note = (uint8_t)clampi(p->note + d, 24, 96);   /* a semitone a click */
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
        else if (page == 2u) p->o2 = (int8_t)clampi(p->o2 + d, -24, 24);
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

static void change_pattern(int32_t d)
{
    uint32_t n = (uint32_t)(((int32_t)(next_pat < NPAT ? next_pat : S.cur) + d + (int32_t)NPAT) % (int32_t)NPAT);
    if (func) {                                 /* GLO + OCT: copy this pattern into that one first */
        S.pat[n] = S.pat[S.cur];
        show_msg("COPIED");
    }
    if (playing) next_pat = (uint8_t)n; else S.cur = (uint8_t)n;
}

static void button(uint32_t id, uint32_t down)
{
    if (id == HB_BTN_GLO) { func = (uint8_t)down; return; }
    if (!down) return;
    switch (id) {
    case HB_BTN_PLAY:
        if (ext_clock) show_msg("MIDI CLOCK");
        else play_cmd = playing ? 2u : 1u;
        break;
    case HB_BTN_REC: rec ^= 1u; break;
    case HB_BTN_SEL: sel = (uint8_t)((sel + (func ? NT - 1u : 1u)) % NT); break;
    case HB_BTN_EDIT: if (mix) mix = 0; else page = (uint8_t)((page + 1u) % NPAGE); break;
    case HB_BTN_HOME:                           /* the selected track: SY-1 or SINE */
        set_engine(&S.p[sel], !S.p[sel].eng);
        show_msg(S.p[sel].eng ? "SINE" : "SY-1");
        if (!playing) queue_hit(sel, 0, 100u);
        break;
    case HB_BTN_ENV: mix ^= 1u; break;          /* the volumes, and back */
    case HB_BTN_FX: acc_mode ^= 1u; break;      /* step keys set accents */
    case HB_BTN_SEQ: S.mute ^= (uint16_t)(1u << sel); break;   /* mute the selected track */
    case HB_BTN_ARP:
        if (func) { S.pat[S.cur].on[sel] = 0; S.pat[S.cur].acc[sel] = 0; show_msg("CLEARED"); }
        else show_msg("GLO+ARP: CLEAR");
        break;
    case HB_BTN_OCT_DOWN: change_pattern(-1); break;
    case HB_BTN_OCT_UP: change_pattern(1); break;
    case HB_BTN_SAVE: show_msg(store_save() == 0 ? "SAVED" : "NOT SAVED"); break;
    default: break;
    }
    dirty = 1;
}

/* a track key while recording: onto the step playing, or the next one if it is past half way */
static void record(uint32_t t)
{
    uint32_t s = step_now, len = S.len ? S.len : NS;
    pat_t *p = &S.pat[S.cur];
    if (s >= NS) return;
    if (step_frac >= 128u) {
        s = (s + 1u) % len;
        rec_skip_step = (uint8_t)s;
        rec_skip |= (uint16_t)(1u << t);
    }
    p->on[t] |= (uint16_t)(1u << s);
    if (acc_mode) p->acc[t] |= (uint16_t)(1u << s);
}

static void ui(uint32_t ev, int32_t arg)
{
    uint32_t id = HB_EV_ID(ev);
    switch (HB_EV_KIND(ev)) {
    case HB_EV_BTN_DOWN: button(id, 1); break;
    case HB_EV_BTN_UP: button(id, 0); break;
    case HB_EV_ENC: encoder(id, arg); break;
    case HB_EV_KEY_DOWN:
#ifdef SY_STRESS
        ld_keys++; ld_lastkey = id;
#endif
    {
        uint32_t s, t;
        for (s = 0; s < NS && STEP_KEY[s] != id; s++) { }
        for (t = 0; t < NT && TRACK_KEY[t] != id; t++) { }
        if (s < NS && mix) {                    /* MIX: the selected track's LEVEL */
            S.p[sel].level = (uint8_t)MIX_LEVEL(s);
            dirty = 1;
        } else if (s < NS) {                    /* a step of the selected track */
            pat_t *p = &S.pat[S.cur];
            uint16_t b = (uint16_t)(1u << s);
            if (acc_mode) {
                if (p->acc[sel] & b) p->acc[sel] &= (uint16_t)~b;
                else { p->acc[sel] |= b; p->on[sel] |= b; }
            } else {
                p->on[sel] ^= b;
                if (!(p->on[sel] & b)) p->acc[sel] &= (uint16_t)~b;
            }
            dirty = 1;
        } else if (t < NT) {                    /* a track: select it and strike it */
            sel = (uint8_t)t;
            queue_hit(t, 0, arg > 0 ? (uint32_t)arg : 100u);
            if (rec && playing) record(t);
            dirty = 1;
        }
        break;
    }
    default: break;
    }
}

/* ================================================================ the screen */

#define C_BG    HB_RGB(232, 226, 210)           /* the SY-1's cream panel */
#define C_SEL   HB_RGB(212, 204, 182)           /* the selected track's row */
#define C_INK   HB_RGB(40, 36, 32)
#define C_HEAD  HB_RGB(150, 30, 30)
#define C_DIM   HB_RGB(150, 140, 120)
#define C_OFF   HB_RGB(196, 188, 166)           /* a step that is off */
#define C_OFF2  HB_RGB(178, 168, 144)           /* ... on the second and fourth beat */
#define C_ACT   HB_RGB(220, 60, 40)             /* an accent, a hit's flash */

#define Y_TRK   24                              /* the tracks' rows */
#define H_TRK   16
#define Y_PH    (Y_TRK + (int32_t)NT * H_TRK)   /* the playhead's strip */
#define Y_INFO  (Y_PH + 6)                      /* the four lines below */
#define X_GRID  44                              /* the steps: 16 of 12 px */
#define W_CELL  12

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
static char *put_num2(char *q, int32_t v) { if (v < 10) *q++ = '0'; return put_num(q, v, 0); }
static char *put_note(char *q, uint32_t note)
{
    static const char NM[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    q = put(q, NM[note % 12u]);
    return put_num(q, (int32_t)(note / 12u) - 1, 0);
}
static int same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }

/* what is on the screen now: only a change is drawn */
static uint32_t row_shown[NT], name_shown[NT];
static char head_shown[40], info_shown[4][48];
static uint8_t ph_shown = 0xFE;

/* a track's name: a small piece of its own, so that a hit's flash sends 1.4 KB to the screen, not a whole row */
static void draw_name(uint32_t t, uint32_t fl)
{
    uint32_t muted = S.mute >> t & 1u;
    uint16_t bg = t == sel ? C_SEL : C_BG;
    H->cv_begin(X_GRID, H_TRK, bg);
    if (t == sel) H->cv_rect(0, 0, 4, H_TRK, C_HEAD);
    if (fl) H->cv_rect(6, 1, 34, H_TRK - 2, C_ACT);
    H->cv_text(9, 0, 0, TNAME[t], fl ? 0xFFFFu : muted ? C_DIM : C_INK);
    H->cv_blit(0, Y_TRK + (int32_t)t * H_TRK);
}

/* a track's 16 steps */
static void draw_steps(uint32_t t)
{
    const pat_t *p = &S.pat[S.cur];
    uint32_t s, len = S.len ? S.len : NS, muted = S.mute >> t & 1u;
    uint16_t bg = t == sel ? C_SEL : C_BG;
    H->cv_begin(240 - X_GRID, H_TRK, bg);
    for (s = 0; s < NS; s++) {
        int32_t x = (int32_t)s * W_CELL;
        uint16_t c = (s & 4u) ? C_OFF2 : C_OFF;
        if (p->on[t] >> s & 1u) c = muted ? C_DIM : (p->acc[t] >> s & 1u) ? C_ACT : C_INK;
        if (s >= len) H->cv_rect(x + 4, H_TRK / 2 - 1, W_CELL - 8, 2, C_OFF);
        else H->cv_rect(x + 1, 2, W_CELL - 2, H_TRK - 4, c);
    }
    H->cv_blit(X_GRID, Y_TRK + (int32_t)t * H_TRK);
}

/* MIX: a track's LEVEL as a bar, as long as 16 steps at 127 */
static void draw_level(uint32_t t)
{
    uint32_t l = S.p[t].level, s;
    H->cv_begin(240 - X_GRID, H_TRK, t == sel ? C_SEL : C_BG);
    for (s = 0; s < NS; s++) H->cv_rect((int32_t)s * W_CELL + 1, H_TRK / 2 - 1, W_CELL - 2, 2, C_OFF2);
    if (l) H->cv_rect(1, 3, (int32_t)(l * (NS * W_CELL - 2u) / 127u) + 1, H_TRK - 6, (S.mute >> t & 1u) ? C_DIM : t == sel ? C_HEAD : C_INK);
    H->cv_blit(X_GRID, Y_TRK + (int32_t)t * H_TRK);
}

/* a line of two label / value pairs */
static void draw_pairs(uint32_t i, const char *a, const char *va, const char *b, const char *vb, uint32_t full)
{
    char t[48], *q = put(t, a);
    *q++ = '|'; q = put(q, va); *q++ = '|'; q = put(q, b); *q++ = '|'; put(q, vb);
    if (!full && same(t, info_shown[i])) return;
    put(info_shown[i], t);
    H->cv_begin(240, 16, C_BG);
    H->cv_text(6, 0, 0, a, C_DIM);
    H->cv_text(66, 0, 0, va, C_INK);
    H->cv_text(126, 0, 0, b, C_DIM);
    H->cv_text(186, 0, 0, vb, C_INK);
    H->cv_blit(0, Y_INFO + (int32_t)i * 16);
}

/* the selected track, its sound and the knobs' page */
static void draw_track_line(uint32_t full)
{
    static const char *const PAGE[NPAGE] = {"SOUND", "SWEEP", "CMOS", "SEQ"};
    const char *nm = SY_PRESET[S.preset[sel] % SY_NPRESET].name, *pg = mix ? "MIX" : page == 2u && S.p[sel].eng ? "MOD" : PAGE[page];
    char t[48], *q = put(t, TNAME[sel]);
    *q++ = '|'; q = put(q, nm); *q++ = '|'; q = put(q, pg); *q++ = (char)('0' + (S.mute >> sel & 1u) + 2 * S.p[sel].eng); *q = 0;
    if (!full && same(t, info_shown[0])) return;
    put(info_shown[0], t);
    H->cv_begin(240, 16, C_BG);
    H->cv_text(6, 0, 0, TNAME[sel], C_HEAD);
    H->cv_text(46, 0, 0, nm, C_INK);
    if (S.mute >> sel & 1u) H->cv_text(136, 0, 0, "MUTE", C_ACT);
    else if (S.p[sel].eng) H->cv_text(136, 0, 0, "SINE", C_HEAD);
    H->cv_rect(176, 0, 64, 16, C_DIM);
    H->cv_text(234 - H->text_w(0, pg), 0, 0, pg, 0xFFFFu);
    H->cv_blit(0, Y_INFO);
}

static void draw(uint32_t full)
{
    const sy_patch_t *p = &S.p[sel];
    static const char *const DIR[3] = {"DOWN", "OFF", "UP"};
    static const char *const WAVE[5] = {"OFF", "SQR", "TRI", "SQR FLT", "TRI FLT"};
    char v1[16], v2[16], *q;
    uint32_t now = H->ms(), t, fl = 0;
    static uint8_t mix_shown;
    if (mix != mix_shown) { mix_shown = mix; memset(row_shown, 0xFF, sizeof row_shown); }   /* bars for steps, or back */
    if (full) {
        H->fill(0, 0, 240, 240, C_BG);
        memset(row_shown, 0xFF, sizeof row_shown);
        memset(name_shown, 0xFF, sizeof name_shown);
        ph_shown = 0xFE;
    }
    for (t = 0; t < NT; t++) {                  /* a struck track's name flashes */
        if (trig[t]) { trig[t] = 0; flash_ms[t] = now | 1u; }
        if (flash_ms[t] && now - flash_ms[t] < 90u) fl |= 1u << t;
    }
    if (msg && now >= msg_until) { msg = 0; dirty = 1; }

    /* the top line: pattern, tempo, what plays */
    {
        char h[40];
        q = put(h, "SY1   P"); q = put_num2(q, (int32_t)S.cur + 1);
        if (next_pat < NPAT) { q = put(q, " > "); q = put_num2(q, (int32_t)next_pat + 1); }
        q = put(q, "   ");
#ifdef SY_STRESS
        q = put(q, "L"); q = put_num(q, (int32_t)ld_mean / 10, 0); q = put(q, " M"); q = put_num(q, (int32_t)ld_max / 10, 0); q = put(q, " K"); q = put_num(q, (int32_t)ld_keys, 0); q = put(q, "/"); put_num(q, (int32_t)ld_lastkey, 0);
#else
        if (msg) put(q, msg);
        else {
            if (ext_clock) q = put(q, "MIDI CLK");
            else { q = put_num(q, S.tempo, 0); q = put(q, " BPM"); }
            put(q, rec ? "   REC" : playing ? "   PLAY" : "   STOP");
        }
#endif
        if (full || !same(h, head_shown)) {
            put(head_shown, h);
            H->cv_begin(240, 22, C_HEAD);
            H->cv_text(6, 3, 0, h, 0xFFFFu);
            H->cv_blit(0, 0);
        }
    }
    /* the tracks: a row each */
    {   /* at most a few pieces each call, so that the main loop gets back to the keys soon (the screen takes
         * ~1 ms a KB): names (a hit's flash) first, then the steps */
        uint32_t budget = full ? 99u : 6u;
        for (t = 0; t < NT && budget; t++) {
            uint32_t key = ((uint32_t)(t == sel) << 2) | ((S.mute >> t & 1u) << 1) | (fl >> t & 1u);
            if (key != name_shown[t] || full) { name_shown[t] = key; draw_name(t, fl >> t & 1u); budget--; }
        }
        for (t = 0; t < NT && budget > 1u; t++) {
            const pat_t *pt = &S.pat[S.cur];
            uint32_t key = (uint32_t)pt->on[t] ^ ((uint32_t)pt->acc[t] << 16) ^ ((uint32_t)S.len << 8) ^ (S.cur << 12)
                           ^ ((uint32_t)(t == sel) << 28) ^ ((S.mute >> t & 1u) << 29);
            if (mix) key = S.p[t].level | ((uint32_t)(t == sel) << 8) | ((S.mute >> t & 1u) << 9);
            if (key != row_shown[t] || full) { row_shown[t] = key; if (mix) draw_level(t); else draw_steps(t); budget -= 2u; }
        }
    }
    /* the playhead */
    if (step_now != ph_shown) {
        uint8_t s = step_now;
        ph_shown = s;
        H->cv_begin(240, 4, C_BG);
        if (s < NS) H->cv_rect(X_GRID + (int32_t)s * W_CELL + 1, 0, W_CELL - 2, 4, C_HEAD);
        H->cv_blit(0, Y_PH + 1);
    }
    /* below: the selected track and its knobs (or the sequencer's) */
    if (dirty || full) {
        dirty = 0;
        draw_track_line(full);
        if (mix) {
            draw_pairs(1, "UPPER", "DRUM", "LOWER", "LEVEL", full);
            draw_pairs(2, "KNOB3", "", "KNOB4", "", full);
            put_num(v2, p->level, 0);
            draw_pairs(3, "OTHERS", "- / +", "LEVEL", v2, full);
        } else if (page == 3u) {
            q = put(v1, "P"); put_num2(q, (int32_t)S.cur + 1);
            draw_pairs(1, "PATTERN", v1, "KEYS", acc_mode ? "ACCENT" : "STEPS", full);
            put_num(v1, S.tempo, 0);
            q = put_num(v2, S.swing, 0); put(q, "%");
            draw_pairs(2, "TEMPO", v1, "SWING", v2, full);
            put_num(v1, S.len, 0); put_num(v2, S.voices, 0);
            draw_pairs(3, "LENGTH", v1, "VOICES", v2, full);
        } else if (page == 1u) {
            draw_pairs(1, "SWEEP", DIR[p->sw_dir + 1], "LFO", WAVE[p->lfo_wave < 5u ? p->lfo_wave : 0], full);
            put_num(v1, p->sw_speed, 0); put_num(v2, p->sw_range, 0);
            draw_pairs(2, "SPEED", v1, "RANGE", v2, full);
            put_num(v1, p->lfo_speed, 0); put_num(v2, p->lfo_depth, 0);
            draw_pairs(3, "LFO SPD", v1, "LFO DEP", v2, full);
        } else {
            v1[0] = (char)('A' + p->mode); v1[1] = 0;
            if (!page && p->eng) {
                put_note(v2, p->mtune);
                draw_pairs(1, "MODE", v1, "MOD TUN", v2, full);
            } else {
                q = put_num(v2, p->fine, 1); put(q, " CT");
                draw_pairs(1, "MODE", v1, "FINE", v2, full);
            }
            if (!page) {
                put_note(v1, p->note); put_num(v2, p->decay, 0);
                draw_pairs(2, "TUNE", v1, "DECAY", v2, full);
                put_num(v1, p->width, 0); put_num(v2, p->eng ? p->mlevel : p->level, 0);
                draw_pairs(3, "WIDTH", v1, p->eng ? "MOD LVL" : "LEVEL", v2, full);
            } else if (p->eng) {
                put_num(v1, p->strike, 0); put_num(v2, p->hold, 0);
                draw_pairs(2, "STRIKE", v1, "HOLD", v2, full);
                put_num(v2, p->level, 0);
                draw_pairs(3, "", "", "LEVEL", v2, full);
            } else {
                put_num(v1, p->cmos, 0); put_num(v2, p->hold, 0);
                draw_pairs(2, "CMOS", v1, "HOLD", v2, full);
                q = put_num(v1, p->o2, 1); put(q, " ST"); put_num(v2, p->xmod, 0);
                draw_pairs(3, "OSC2", v1, "X-MOD", v2, full);
            }
        }
    }

    /* LEDs, only where they change: the step keys show the selected track's steps (the playhead lights an
     * empty step dimly and blinks a full one out), the track keys the selected track and each hit */
    {
        static uint8_t led_shown[64], led_init;
        uint8_t want[64];
        uint32_t i, s = step_now, len = S.len ? S.len : NS;
        const pat_t *pt = &S.pat[S.cur];
        memset(want, 0, sizeof want);
        for (i = 0; i < NS; i++) {
            uint32_t on = i < len ? pt->on[sel] >> i & 1u : 0u;
            if (mix) { want[HB_LED_KEY(STEP_KEY[i])] = (uint8_t)(i < mix_keys(S.p[sel].level)); continue; }
            want[HB_LED_KEY(STEP_KEY[i])] = (uint8_t)(i == s ? (on ? 0u : 2u) : on);
        }
        for (t = 0; t < NT; t++) want[HB_LED_KEY(TRACK_KEY[t])] = (uint8_t)(t == sel ? 1u : (fl >> t & 1u) ? 2u : 0u);
        want[HB_BTN_PLAY] = playing;
        want[HB_BTN_REC] = rec;
        want[HB_BTN_FX] = acc_mode;
        want[HB_BTN_SEQ] = (uint8_t)(S.mute >> sel & 1u);
        want[HB_BTN_EDIT] = page != 0u && !mix;
        want[HB_BTN_ENV] = mix;
        want[HB_BTN_HOME] = S.p[sel].eng;
        want[HB_BTN_LFO] = (uint8_t)(playing && s < NS && (s & 3u) == 0u);   /* the beat */
        for (i = 0; i < HB_LED_KEY(27); i++) {
            if (led_init && want[i] == led_shown[i]) continue;
            led_shown[i] = want[i];
            H->led(i, want[i]);
        }
        led_init = 1;
    }
}

/* ================================================================ start and stop */

static void patch_from_old(sy_patch_t *p, const patch_old_t *o)
{
    memset(p, 0, sizeof *p);
    memcpy(p, o, sizeof *o);                    /* (the new fields follow the old ones, all of them bytes) */
}

/* a kit saved by V06 or V07; 0: done */
static int store_from_v2(void)
{
    static store2_t o;
    uint32_t t;
    if (H->bank_load(&o, sizeof o) != 0 || o.magic != STORE_MAGIC || o.version != 2u) return -1;
    for (t = 0; t < NT; t++) patch_from_old(&S.p[t], &o.p[t]);
    memcpy(S.preset, o.preset, sizeof S.preset);
    memcpy(S.pat, o.pat, sizeof S.pat);
    S.tempo = o.tempo; S.swing = o.swing; S.len = o.len; S.voices = o.voices; S.cur = o.cur; S.mute = o.mute;
    return 0;
}

/* a kit saved by V05: its eight tracks round a new MT (MID TOM, no steps yet); 0: done */
static int store_from_v1(void)
{
    static store1_t o;
    uint32_t t, n, k;
    if (H->bank_load(&o, sizeof o) != 0 || o.magic != STORE_MAGIC || o.version != 1u) return -1;
    kit_defaults();
    memset(S.pat, 0, sizeof S.pat);
    for (t = 0; t < NT1; t++) {
        n = t < T_MT ? t : t + 1u;
        patch_from_old(&S.p[n], &o.p[t]);
        S.preset[n] = o.preset[t];
        if (o.mute >> t & 1u) S.mute |= (uint16_t)(1u << n);
        for (k = 0; k < NPAT; k++) { S.pat[k].on[n] = o.pat[k].on[t]; S.pat[k].acc[n] = o.pat[k].acc[t]; }
    }
    S.tempo = o.tempo; S.swing = o.swing; S.len = o.len; S.cur = o.cur;
    S.voices = o.voices >= NT1 ? NT : o.voices; /* all of them, still */
    return 0;
}

static int init(const hb_host_t *h)
{
    uint32_t t;
    H = h;
    if (H->bank_load(&S, sizeof S) != 0 || S.magic != STORE_MAGIC || S.version != STORE_VERSION) {
        if (store_from_v2() != 0 && store_from_v1() != 0) kit_defaults();
    }
    for (t = 0; t < NT; t++) {                  /* (a damaged record: back into range) */
        sy_patch_t *p = &S.p[t];
        if (p->mode > 5u) p->mode = 0;
        if (p->sw_dir < -1 || p->sw_dir > 1) p->sw_dir = 0;
        if (p->eng > 1u) p->eng = 0;
        if (p->lfo_wave > (p->eng ? 4u : 2u)) p->lfo_wave = 0;
        if (p->mtune && (p->mtune < 12u || p->mtune > 120u)) p->mtune = 60;
        if (p->eng && !p->mtune) p->mtune = p->note;
        if (p->note < 24u || p->note > 96u) p->note = 60;
        if (p->fine < -50 || p->fine > 50) p->fine = 0;
        if (p->o2 < -24 || p->o2 > 24) p->o2 = 0;
        if (S.preset[t] >= SY_NPRESET) S.preset[t] = 0;
    }
    if (S.tempo < 40u || S.tempo > 240u) S.tempo = 120;
    if (S.swing < 50u || S.swing > 75u) S.swing = 50;
    if (S.len < 1u || S.len > NS) S.len = NS;
    if (S.voices < 1u || S.voices > NT) S.voices = NT;
    if (S.cur >= NPAT) S.cur = 0;
    sy_init(H->rand ? H->rand() : 0x5EED1u);    /* each power-on its own component spread */
    sel = 0; page = 0; rec = 0; acc_mode = 0; mix = 0;
    playing = 0; step_now = 0xFF; next_pat = 0xFF; ext_clock = 0;
    dirty = 1;
#ifdef SY_STRESS
    kit_defaults();
    play_cmd = 1;
#endif
    return 0;
}

static void release(void) { sy_cut_all(); }

HB_DESC = {HB_ABI, "SY1", init, release, note, cc, render, ui, draw, 0, 0, HB_F_SCREEN | HB_F_PANEL, midi, 0};
