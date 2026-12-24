/* SPDX-License-Identifier: GPL-3.0-only */
/* SY1's voice: a drum voice after the Pearl Syncussion SY-1 (1979). Included by sy1.c (the firmware) and the
 * native tests.
 *
 * A behavioural model of one SY-1 channel, the way its circuit behaves rather than every part of it:
 *
 *   two triangle VCOs (CMOS 4069 cores: slightly lopsided slopes, OSC1 can frequency-modulate OSC2)
 *   + white noise  ->  MODE A..F picks the mix and the routing, as the SY-1's six-way mode knob
 *   -> soft saturation (the inverters' own clipping)
 *   -> VCF: two low-pass poles a little over an octave apart, no resonance (the SY-1's 4069 state-variable
 *      filter with unequal integrator caps); WIDTH sets the cutoff, the hit's envelope opens it
 *   -> VCA on EG2, the decay envelope: exponential, 6 ms .. 2.5 s, shorter when tuned higher
 *   pitch = TUNE + SWEEP (EG1: up, down or off, SPEED and RANGE) + LFO (square or triangle, 0.4 .. 50 Hz,
 *           DEPTH) + S&H (a new random offset each hit) + MODE D's envelope-to-pitch
 *
 * Analog feel: every voice gets its own small fixed errors at start (tuning, the slopes' asymmetry, the
 * filter's pole spread: component tolerance) and a slow random drift of a few cents. The VCOs are never reset:
 * a hit lands wherever they are, as on the hardware.
 *
 * Fixed point throughout (fm1-dock's rule: no float), Q15 signals, pitch and cutoff in Q16 octaves above
 * MIDI note 0 (8.18 Hz), envelopes in the log domain (Q16 octaves of attenuation) turned linear once a chunk.
 * The VCOs, the noise and the filter run at twice the rate (88.2 kHz) so the sweeps' fast top end aliases
 * less; controls once a 16-frame chunk, ramped across it, read live from the channel's patch (turning a knob
 * changes a ringing hit, as on the hardware). Two voices, one a channel, as the SY-1's: a hit retriggers its
 * channel's voice from where it is.
 *
 * SINE, a second kind of voice, switched a track at a time (patch.eng). It is inspired by Subconscious
 * Communications' BRAP SY1, from what its maker publishes about it (the modes, the filter's slope, the strike tone);
 * its ranges and times are not published and are set by ear here. Two sine oscillators, each with its own tuning:
 *
 *   A  both sines, OSC2 at MOD LEVEL          B  a cycle of one, then a cycle of the other
 *   C  OSC2 bends OSC1's phase (FM through zero)   D  OSC1 hard-synced to OSC2, MOD LEVEL drives it
 *   E  the two multiplied, MOD LEVEL drives it     F  noise, a new value at OSC1's rate, OSC2 moving that rate
 *   -> four low-pass poles (24 dB an octave), the same EG2, HOLD, sweep, LFO and S&H; STRIKE starts a hit far up for
 *      a few ms; the LFO can move the filter and the volume in place of the pitch */
#ifndef SY1_H
#define SY1_H

#ifndef SY_NV
#define SY_NV   2u                              /* voices: the SY-1's two channels */
#endif
#define SY_OS   2u                              /* oversampling */
#ifndef SY_DRIVE
#define SY_DRIVE 2                              /* into the soft clip: x2 gives the overtones the real SY-1 has */
#endif
#define SY_OCT  65536                           /* one octave, Q16 */

typedef struct {
    char name[10];
    uint8_t mode;                               /* 0..5: A..F */
    uint8_t note;                               /* TUNE, as a MIDI note (C4 on the keys plays it) */
    int8_t fine;                                /* fine tune, -50 .. +50 cents */
    uint8_t decay;                              /* 0..127: 6 ms .. 2.5 s to -60 dB */
    uint8_t width;                              /* 0..127: the filter's cutoff, 80 Hz .. ~15 kHz at the hit */
    uint8_t sw_speed;                           /* 0..127: the sweep's time, 3 ms .. 2 s */
    int8_t sw_dir;                              /* -1 down, 0 off, 1 up */
    uint8_t sw_range;                           /* 0..127: 0 .. 4 octaves */
    uint8_t lfo_speed;                          /* 0..127: 0.4 .. 50 Hz */
    uint8_t lfo_wave;                           /* 0 off, 1 square, 2 triangle; SINE: 3, 4 the same on the filter and VCA */
    uint8_t lfo_depth;                          /* 0..127: 0 .. 1 octave (also the S&H's range) */
    uint8_t sh;                                 /* 1: a random pitch offset each hit */
    uint8_t level;                              /* 0..127 */
    uint8_t cmos;                               /* 0..127: the oscillators' CMOS stage gain, x1 .. x8 (a triangle
                                                 * towards a rounded square: overtones) */
    uint8_t hold;                               /* 0..127: the VCA's cut-off, as EG2 falls: 0 a plain fade, more
                                                 * holds the hit, then stops it */
    int8_t o2;                                  /* -24..+24: OSC2's pitch, semitones from where the MODE puts it */
    uint8_t xmod;                               /* 0..127: OSC1 -> OSC2 frequency modulation, added to the MODE's */
    uint8_t eng;                                /* 0: SY-1, 1: SINE; the next three are SINE's own */
    uint8_t mtune;                              /* OSC2's note, 12..120 (0: not set yet) */
    uint8_t mlevel;                             /* 0..127: MOD LEVEL, what it does is the MODE's */
    uint8_t strike;                             /* 0..127: how far up a hit starts, 0 .. 6 octaves */
} sy_patch_t;

/* the presets (PRESETS steps through them). KICK, TOM, SNARE, HAT, ZAP, METAL and DROP are each fitted to one recording
 * of a real SY-1 (MusicRadar's free retro drum machine pack, raw one-shots; their settings unknown): Kick01, Tom02, Snr01,
 * ClHat, Perc04, Perc01, Perc02, by spectrum over the first half second and, for the tones, start and end pitch. The rest
 * by ear */
static const sy_patch_t SY_PRESET[] = {
    /* name       mode note fine dec wid speed dir range lfo wave depth sh lvl cmos hold o2 xmod */
    {"TOM",       0,  38,  0,  91, 127, 115,  -1,  26,   0,  0,   0,  0, 110,   0,   0,  0,   0},
    {"KICK",      0,  27,  0,  82,  86,  74,  -1,  78,   0,  0,   0,  0, 120,   0,   0,  0,   0},
    {"ZAP",       1,  40,  0,  57, 127,  53,  -1, 127,   0,  0,   0,  0, 100,   0,   0,  0,   0},
    {"BOING",     1,  50,  0,  95,  70,  70,   1,  25,  60,  2,  10,  0, 105,   0,   0,  0,   0},
    {"METAL",     2,  93, 50,  93, 125,   0,   0,   0,   0,  0,   0,  0, 100, 127,  16,-16,   0},
    {"DROP",      3,  51,  0,  89,  59,  97,  -1,  27,   0,  0,   0,  0, 105,  10,   0, -2,  37},
    {"LASER",     4,  64,  0,  80,  85,  55,  -1,  70,   0,  0,   0,  0,  95,   0,   0,  0,   0},
    {"HAT",       5,  46,  0,  51, 127,  28,  -1,  44,   0,  0,   0,  0, 100,   0,   0,  0,   0},
    {"SNARE",     5,  28,  0, 101, 113,   0,  -1,  64,   0,  0,   0,  0, 105,   0,  20,  0,   0},
    {"RANDOM",    0,  60,  0,  60,  80,   0,   0,   0,   0,  0,  60,  1, 100,   0,   0,  0,   0},
    {"UFO",       1,  55,  0, 115,  90,  90,   1,  15,  75,  1,  30,  0, 100,   0,   0,  0,   0},
    {"HI TOM",    0,  45,  0,  91, 127, 115,  -1,  26,   0,  0,   0,  0, 110,   0,   0,  0,   0},
    {"OPEN HAT",  5,  46,  0,  90, 127,  28,  -1,  44,   0,  0,   0,  0, 100,   0,   0,  0,   0},
    {"MID TOM",   0,  41,  0,  91, 127, 115,  -1,  26,   0,  0,   0,  0, 110,   0,   0,  0,   0},
    /* SINE's, by ear: the last four are eng, MOD TUNE, MOD LEVEL, STRIKE */
    {"SUB",       0,  27,  0,  92, 100,  70,  -1,  50,   0,  0,   0,  0, 112,   0,   0,  0,   0, 1,  39,  25,  50},
    {"PUNCH",     3,  36,  0,  92, 105,  45,  -1,  50,   0,  0,   0,  0,  88,   0,  12,  0,   0, 1,  26,  30,  70},
    {"GRIT",      5,  58,  0,  98, 118,  30,  -1,  40,   0,  0,   0,  0, 110,   0,  15,  0,   0, 1,  52, 120,  20},
    {"TICK",      5,  90,  0,  72, 127,   0,   0,   0,   0,  0,   0,  0, 110,   0,   0,  0,   0, 1, 100, 120,   0},
    {"CLANK",     4,  70,  0,  97, 125,   0,   0,   0,   0,  0,   0,  0,  88,   0,   0,  0,   0, 1,  81,  40,  40},
    {"BELL",      2,  72,  0, 116, 120,   0,   0,   0,   0,  0,   0,  0,  85,   0,   0,  0,   0, 1,  91,  30,   0},
    {"BRRP",      1,  38,  0,  95, 110,  80,   1,  30,  85,  3,  70,  0,  92,   0,   0,  0,   0, 1,  62, 110,  30},
    {"SNARL",     2,  36,  0,  97, 105,  70,  -1,  45,  70,  4,  60,  0, 120,   0,   0,  0,   0, 1,  43,  70,  40},
};
#define SY_NPRESET (sizeof SY_PRESET / sizeof SY_PRESET[0])

#include "sine.h"

/* the six modes: OSC1 / OSC2 / noise levels (Q7), OSC1 -> OSC2 FM (Q7), EG2 -> pitch (Q16 octaves at the
 * hit), each VCO's offset from TUNE (cents), OSC2's rising share (Q16: 32768 a triangle, less towards a saw),
 * the filter's extra cutoff (Q16 octaves). Ratios and amounts are first guesses, to tune by ear */
typedef struct { uint8_t l1, l2, ln, fm; int32_t egp; int16_t c1, c2; uint16_t rise2; int32_t cut; } sy_mode_t;
static const sy_mode_t SY_MODE[6] SY_AUDIO_DATA = {
    {128,   0,   0,   0,          0,    0,    0, 32768,           0},   /* A: OSC1 */
    {  0, 128,   0,  90,          0, -700,    0, 32768,           0},   /* B: OSC1 FMs OSC2, OSC2 heard */
    { 90,  70,   0,   0,          0,    0,  760, 32768,           0},   /* C: both, OSC2 higher (inharmonic) */
    { 90,  70,   0,   0,     SY_OCT,    0,  760, 32768,           0},   /* D: as C, EG2 bends both */
    {  0, 128,   0, 110,          0,    0, 1450,  7864, 3 * SY_OCT / 2},   /* E: FM into a pseudo-saw OSC2 */
    {  0,   0, 128,   0,          0,    0,    0, 32768, SY_OCT / 2},    /* F: noise */
};

static const uint32_t SY_EXP2[65] SY_AUDIO_DATA = {   /* 2^(i/64) x 65536 */
    65536,66250,66971,67700,68438,69183,69936,70698,71468,72246,73032,73828,74632,75444,76266,77096,77936,78785,
    79642,80510,81386,82273,83169,84074,84990,85915,86851,87796,88752,89719,90696,91684,92682,93691,94711,95743,
    96785,97839,98905,99982,101070,102171,103283,104408,105545,106694,107856,109031,110218,111418,112631,113858,
    115098,116351,117618,118899,120194,121502,122825,124163,125515,126882,128263,129660,131072};

/* constants, worked out on the computer (Q16 octaves) */
#define SY_INC0   170582                        /* log2 of the 88.2 kHz phase step at MIDI note 0, less 16 (pow2 is Q16) */
#define SY_CV_MAX 737696                        /* 20 kHz */
#define SY_FC_MIN 215651                        /* 80 Hz */
#define SY_FC_MAX 737696                        /* 20 kHz */
#define SY_SPREAD 71490                         /* the second pole: x 2.13 (47k / 100k, 1 nF / 2 nF) */
#define SY_R2_0   (-47884)                      /* EG2: log2 of its rate (octaves a chunk) at 6 ms */
#define SY_R2_K   570344                        /* .. down by log2(2.5 s / 6 ms) over the knob */
#define SY_R1_0   (-134518)                     /* EG1 (sweep): 15 ms .. (slower than the first build: */
#define SY_R1_K   528148                        /* .. 4 s     real SY-1 kicks drop 2 octaves over ~100 ms) */
#define SY_LFO_0  212965                        /* the LFO's phase step a chunk at 0.4 Hz, as pow2's argument */
#define SY_LFO_K  456510                        /* .. x 125: 50 Hz */
#define SY_TWO_PI 411775                        /* 2 pi, Q16 */

typedef struct {
    uint8_t on;
    const sy_patch_t *q;                        /* its channel's patch, read live */
    uint32_t ph1, ph2, inc1, inc2;              /* the VCOs: phases and their steps at the end of the last chunk */
    int32_t y1, y2;                             /* the filter's poles */
    int32_t z[7];                               /* the last 88.2 kHz samples, for the half-band down-sampler */
    int32_t a;                                  /* the VCA's gain at the end of the last chunk (Q15) */
    uint32_t e1, e2;                            /* EG1 (sweep), EG2 (decay): attenuation, Q16 octaves */
    int32_t semis;                              /* the key's offset from TUNE */
    int32_t sh;                                 /* this hit's S&H offset */
    int32_t gain;                               /* velocity x level, Q15 */
    uint32_t lfo;                               /* the LFO's phase: free running */
    int32_t drift;                              /* the slow random walk */
    uint32_t rnd;                               /* the voice's own noise */
    int32_t tol_cv, tol_c2, tol_spread;         /* component tolerance: fixed per voice */
    int32_t tol_rise1, tol_rise2;
    uint32_t age;
    uint8_t fade;                               /* cut short (a choke, or a voice taken): fading out over ~4 ms */
    /* SINE's own */
    uint8_t strike;                             /* chunks of the strike tone left */
    uint8_t second;                             /* MODE B: OSC2's cycle is playing */
    uint8_t eng;                                /* what the filter's state belongs to */
    int32_t y3, y4, nz;                         /* two more poles; MODE F's held value */
} sy_voice_t;
static sy_voice_t SYV[SY_NV];

static inline __attribute__((always_inline)) uint32_t sy_rand(uint32_t *s)
{
    uint32_t x = *s;                            /* xorshift32 */
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}
/* 2^(cv / 65536) x 65536, cv from -16 to just under +15 octaves */
static SY_AUDIO uint32_t sy_pow2(int32_t cv)
{
    int32_t oct;
    uint32_t f, i, m;
    if (cv < -16 * SY_OCT) return 0;
    if (cv > 15 * SY_OCT - 1) cv = 15 * SY_OCT - 1;
    oct = cv >> 16;                             /* floor */
    f = (uint32_t)cv & 0xFFFFu;
    i = f >> 10;
    m = SY_EXP2[i] + (((SY_EXP2[i + 1] - SY_EXP2[i]) * (f & 1023u)) >> 10);
    return oct >= 0 ? m << oct : m >> -oct;
}
/* the 88.2 kHz phase step for a pitch (Q16 octaves above MIDI note 0) */
static SY_AUDIO uint32_t sy_inc(int32_t cv)
{
    if (cv < 0) cv = 0;
    if (cv > SY_CV_MAX) cv = SY_CV_MAX;
    return sy_pow2(SY_INC0 + cv);
}
/* a one-pole low-pass's coefficient (Q15) for a cutoff (Q16 octaves): w / (1 + w), w = 2 pi fc / 88.2 kHz */
static SY_AUDIO int32_t sy_pole(int32_t cv)
{
    uint32_t w;
    if (cv < SY_FC_MIN / 2) cv = SY_FC_MIN / 2;
    if (cv > SY_FC_MAX) cv = SY_FC_MAX;
    w = (uint32_t)(((uint64_t)sy_inc(cv) * SY_TWO_PI) >> 32);   /* Q16 */
    return (int32_t)((w << 15) / (65536u + w));
}
static SY_AUDIO int32_t sy_env(uint32_t e)      /* attenuation (Q16 octaves) -> gain, Q15 */
{
    uint32_t g = e >= (uint32_t)(16 * SY_OCT) ? 0 : sy_pow2(-(int32_t)e) >> 1;
    return (int32_t)(g > 32767u ? 32767u : g);
}
/* a triangle from a 16-bit phase, its rising share `rise` (Q16) and the slopes' factors */
static inline __attribute__((always_inline)) int32_t sy_tri(uint32_t ph, uint32_t rise, uint32_t kup, uint32_t kdn)
{
    int32_t v = ph < rise ? (int32_t)((ph * kup) >> 15) - 32768 : 32768 - (int32_t)(((ph - rise) * kdn) >> 15);
    return v > 32767 ? 32767 : v < -32767 ? -32767 : v;
}

/* a sine from a 32-bit phase */
static inline __attribute__((always_inline)) int32_t sy_sin(uint32_t ph)
{
    uint32_t i = ph >> 23;
    int32_t a = SY_SINE[i];
    return a + (((SY_SINE[i + 1u] - a) * (int32_t)((ph >> 8) & 0x7FFFu)) >> 15);
}
#define SY_STRIKE 12                            /* the strike tone: 12 chunks, 4.4 ms */

/* the CMOS inverter stage after each triangle core: gain g (Q8), then the inverters' rounded clipping. At x1 it
 * leaves the triangle as it is; turned up, the triangle flattens into a rounded square and gains overtones */
static inline __attribute__((always_inline)) int32_t sy_cmos(int32_t x, int32_t g)
{
    int32_t x2;
    if (g <= 256) return x;
    x = (x * g) >> 8;
    x = x > 32767 ? 32767 : x < -32767 ? -32767 : x;
    x2 = (x * x) >> 15;
    return (3 * x - ((x * x2) >> 15)) >> 1;
}

static void sy_init(uint32_t seed)
{
    uint32_t k, s = seed | 1u;
    memset(SYV, 0, sizeof SYV);
    for (k = 0; k < SY_NV; k++) {               /* each voice's own parts: +-6 cents, +-8 cents on OSC2, the
                                                 * slopes +-2 %, the pole spread +-5 % */
        sy_voice_t *v = &SYV[k];
        v->tol_cv = (int32_t)(sy_rand(&s) % 657u) - 328;
        v->tol_c2 = (int32_t)(sy_rand(&s) % 875u) - 437;
        v->tol_rise1 = (int32_t)(sy_rand(&s) % 2621u) - 1310;
        v->tol_rise2 = (int32_t)(sy_rand(&s) % 2621u) - 1310;
        v->tol_spread = (int32_t)(sy_rand(&s) % 9230u) - 4615;
        v->rnd = sy_rand(&s) | 1u;
        v->lfo = sy_rand(&s);
        v->ph1 = sy_rand(&s);
        v->ph2 = sy_rand(&s);
    }
}

/* a hit on voice (channel) k, its patch q, `semis` from its TUNE, velocity 1..127 */
static SY_AUDIO void sy_hit(uint32_t k, const sy_patch_t *q, int32_t semis, uint32_t vel, uint32_t age)
{
    sy_voice_t *v = &SYV[k < SY_NV ? k : 0];
    if (!v->on) {                               /* else: on from where it is, no click */
        uint32_t i;
        v->a = 0; v->y1 = v->y2 = v->y3 = v->y4 = 0; v->inc1 = v->inc2 = 0;
        for (i = 0; i < 7u; i++) v->z[i] = 0;
    }
    v->q = q;
    v->semis = semis < -60 ? -60 : semis > 60 ? 60 : semis;
    v->e1 = v->e2 = 0;
    v->sh = q->sh ? (int32_t)(((int32_t)(sy_rand(&v->rnd) >> 16) - 32768) * (int32_t)q->lfo_depth / 127) * 2 : 0;
    v->gain = (int32_t)(vel > 127u ? 127u : vel) * 258;
    v->age = age;
    v->fade = 0;
    v->strike = SY_STRIKE;
    v->on = 1;
}

/* voice k cut short, without a click (a choke, or its voice taken for another hit) */
static SY_AUDIO void sy_fade(uint32_t k) { if (k < SY_NV && SYV[k].on) SYV[k].fade = 1; }

static void sy_cut_all(void)
{
    uint32_t k;
    for (k = 0; k < SY_NV; k++) SYV[k].on = 0;
}
static int sy_on(void)
{
    uint32_t k;
    for (k = 0; k < SY_NV; k++) if (SYV[k].on) return 1;
    return 0;
}

/* n frames of a SINE voice's oscillators and filter, into out; its controls are worked out in sy_chunk() */
static SY_AUDIO void sy_sines(sy_voice_t *v, const sy_patch_t *q, int32_t *out, uint32_t n, int32_t cv, int32_t cut, int32_t da)
{
    uint32_t i, j, k2, mode = q->mode < 6u ? q->mode : 0, i1 = v->inc1, i2 = v->inc2, i1n, i2n, sync = 0;
    int32_t di1, di2, g, ml = q->mlevel, drive = 256 + ml * 14;   /* x1 .. x8, Q8 */
    int32_t cv2 = cv + ((int32_t)q->mtune - (int32_t)q->note) * SY_OCT / 12 + v->tol_c2 / 4;
    i1n = mode == 5u ? sy_pow2(SY_INC0 + cv + 5 * SY_OCT) : sy_inc(cv);   /* F: OSC1 x 32 clocks the noise */
    i2n = sy_inc(cv2);
    if (!i1) { i1 = i1n; i2 = i2n; }
    di1 = ((int32_t)(i1n >> 4) - (int32_t)(i1 >> 4)) / (int32_t)(n * SY_OS);
    di2 = ((int32_t)(i2n >> 4) - (int32_t)(i2 >> 4)) / (int32_t)(n * SY_OS);
    if (mode == 3u) sync = sy_pow2(cv - cv2);   /* OSC1's step against OSC2's, Q16 */
    g = sy_pole(cut);
    for (i = 0; i < n; i++) {
        int32_t s;
        for (j = 0; j < SY_OS; j++) {
            int32_t x = 0;
            switch (mode) {
            case 0:                             /* A: both */
                x = ((sy_sin(v->ph1) + ((sy_sin(v->ph2) * ml) >> 7)) * 5) >> 3;
                v->ph1 += i1; v->ph2 += i2;
                break;
            case 1: {                           /* B: cycle about, OSC2's at MOD LEVEL */
                uint32_t st = v->second ? i2 : i1, ph = v->ph1;
                x = sy_sin(ph);
                if (v->second) x = (x * ml) >> 7;
                v->ph1 = ph + st;
                if (v->ph1 < ph) v->second ^= 1u;
                break;
            }
            case 2:                             /* C: FM through zero, up to a cycle and a half either way */
                x = sy_sin(v->ph1 + (uint32_t)((sy_sin(v->ph2) * ml) * 3) * 512u);
                v->ph1 += i1; v->ph2 += i2;
                break;
            case 3: {                           /* D: hard sync: OSC1 starts again with each cycle of OSC2 */
                uint32_t ph = v->ph2;
                x = sy_cmos(sy_sin(v->ph1), drive);
                v->ph1 += i1; v->ph2 = ph + i2;
                if (v->ph2 < ph) v->ph1 = (uint32_t)(((uint64_t)v->ph2 * sync) >> 16);
                break;
            }
            case 4:                             /* E: multiplied */
                x = sy_cmos((sy_sin(v->ph1) * sy_sin(v->ph2)) >> 15, drive);
                v->ph1 += i1; v->ph2 += i2;
                break;
            default: {                          /* F: held noise, its clock moved by OSC2 */
                uint32_t ph = v->ph1;
                int32_t m = sy_sin(v->ph2) >> 1;
                v->ph1 = ph + (uint32_t)((int64_t)i1 + (((int64_t)i1 * m) >> 15));
                v->ph2 += i2;
                if (v->ph1 < ph) v->nz = (int32_t)sy_rand(&v->rnd) >> 16;
                x = (v->nz * ml) >> 7;
                break;
            }
            }
            i1 += (uint32_t)(di1 * 16);
            i2 += (uint32_t)(di2 * 16);
            x = x > 32767 ? 32767 : x < -32767 ? -32767 : x;
            v->y1 += (g * (x - v->y1)) >> 15;
            v->y2 += (g * (v->y1 - v->y2)) >> 15;
            v->y3 += (g * (v->y2 - v->y3)) >> 15;
            v->y4 += (g * (v->y3 - v->y4)) >> 15;
            for (k2 = 6; k2; k2--) v->z[k2] = v->z[k2 - 1];
            v->z[0] = v->y4;
        }
        s = (9 * (v->z[2] + v->z[4]) + 16 * v->z[3] - v->z[0] - v->z[6]) >> 5;
        out[i] += (s * v->a) >> 15;
        v->a += da;
    }
    v->inc1 = i1n; v->inc2 = i2n;
}

/* n frames (a chunk, 16) of every voice, added into out (mono) */
static SY_AUDIO void sy_chunk(int32_t *out, uint32_t n)
{
    uint32_t k, i, j;
    for (k = 0; k < SY_NV; k++) {
        sy_voice_t *v = &SYV[k];
        const sy_patch_t *q;
        const sy_mode_t *m;
        int32_t env, cv, mod, cut, g1, g2, a1, trem = 32767, lcut = 0, da, di1, di2, fm, note, r1r, r2r, cg;
        uint32_t i1, i2, r1, kup1, kdn1, r2, kup2, kdn2, i1n, i2n, k2;
        if (!v->on) continue;
        q = v->q;
        if (v->eng != q->eng) {                 /* switched while it rings: start its oscillators' steps afresh */
            v->eng = q->eng; v->inc1 = v->inc2 = 0; v->y3 = v->y4 = v->y2;
        }
        m = &SY_MODE[q->mode < 6u ? q->mode : 0];
        note = (int32_t)q->note + v->semis;
        note = note < 0 ? 0 : note > 127 ? 127 : note;

        /* the envelopes' rates, from the knobs as they are now: SPEED, and DECAY shorter when tuned higher */
        r1r = (int32_t)sy_pow2(SY_R1_0 - (int32_t)(q->sw_speed * (uint32_t)SY_R1_K / 127u));
        r2r = (int32_t)sy_pow2(SY_R2_0 - (int32_t)(q->decay * (uint32_t)SY_R2_K / 127u) + (note - 48) * SY_OCT / 48);
        /* the control voltages, for the end of this chunk */
        v->e1 += (uint32_t)r1r;
        if (v->e1 > (uint32_t)(16 * SY_OCT)) v->e1 = 16 * SY_OCT;
        v->e2 += (uint32_t)r2r;
        env = sy_env(v->e2);                    /* EG2, Q15 */
        mod = 0;
        if (q->sw_dir) {                        /* EG1: down falls back to TUNE, up rises away from it */
            int32_t e1 = sy_env(v->e1), range = (int32_t)q->sw_range * (4 * SY_OCT / 127);
            mod += q->sw_dir < 0 ? (int32_t)(((int64_t)range * e1) >> 15)
                                 : (int32_t)(((int64_t)range * (32767 - e1)) >> 15);
        }
        if (q->lfo_wave) {
            int32_t l, depth = (int32_t)q->lfo_depth * (SY_OCT / 127);
            v->lfo += sy_pow2(SY_LFO_0 + (int32_t)(q->lfo_speed * (uint32_t)SY_LFO_K / 127u)) * (n / 16u);
            if (q->lfo_wave & 1u) l = (int32_t)v->lfo < 0 ? -32767 : 32767;
            else { uint32_t t = v->lfo >> 16; l = t < 32768u ? (int32_t)t * 2 - 32767 : 32767 - ((int32_t)t - 32768) * 2; }
            if (q->eng && q->lfo_wave > 2u) {   /* SINE: on the filter (3 octaves) and the volume */
                lcut = (int32_t)(((int64_t)depth * 3 * l) >> 15);
                trem = 32767 - ((int32_t)q->lfo_depth * (32767 - l) >> 8);
            } else mod += (int32_t)(((int64_t)depth * l) >> 15);
        }
        mod += v->sh;
        if (!q->eng) mod += (int32_t)(((int64_t)m->egp * env) >> 15);
        {                                       /* the drift: a slow random walk of a few cents */
            int32_t r = (int32_t)sy_rand(&v->rnd) >> 20;
            v->drift += r - (v->drift >> 9);
            v->drift = v->drift > 60000 ? 60000 : v->drift < -60000 ? -60000 : v->drift;
        }
        cv = note * SY_OCT / 12 + (int32_t)q->fine * (SY_OCT / 1200) + v->tol_cv + (v->drift >> 6) + mod;
        if (q->eng && v->strike) {              /* the strike tone falls to the pitch in a few ms */
            cv += (int32_t)q->strike * (6 * SY_OCT / 127) / SY_STRIKE * v->strike;
            v->strike--;
        }
        i1n = sy_inc(cv + m->c1 * (SY_OCT / 1200));
        i2n = sy_inc(cv + (m->c2 * (SY_OCT / 1200)) + (int32_t)q->o2 * SY_OCT / 12 + v->tol_c2);
        if (!v->inc1 && !q->eng) { v->inc1 = i1n; v->inc2 = i2n; }   /* a voice from silence: no glide in */
        /* WIDTH: up to 8.2 octaves over 80 Hz at the hit, half of it as the hit dies away */
        cut = SY_FC_MIN + (int32_t)(((int64_t)q->width * (41 * SY_OCT / 5 / 127)
                                     * (16384 + ((int64_t)env >> 1))) >> 15) + (q->eng ? SY_OCT + lcut : m->cut);   /* (four poles: an octave up) */
        g1 = sy_pole(cut);
        g2 = sy_pole(cut + SY_SPREAD + v->tol_spread);
        {   /* HOLD: the VCA's transistors pass nothing below a threshold, so EG2 holds the hit, then it stops */
            int32_t th = (int32_t)q->hold * 176, e = env;   /* up to 22,352 of 32,768 */
            if (th) e = env > th ? (int32_t)(((int64_t)(env - th) * (int32_t)(1073741824 / (32768 - th))) >> 15) : 0;
            a1 = (int32_t)(((int64_t)e * (v->gain * (int32_t)q->level / 127)) >> 15);
        }
        if (q->eng) a1 = (int32_t)(((int64_t)a1 * trem) >> 15);
        if (v->e2 >= (uint32_t)(15 * SY_OCT)) a1 = 0;   /* -90 dB: done after this chunk */
        if (v->fade) { a1 = v->a >> 1; if (a1 < 32) a1 = 0; }   /* -6 dB a chunk: gone in ~4 ms, no click */

        if (q->eng) {
            sy_sines(v, q, out, n, cv, cut, (a1 - v->a) / (int32_t)n);
            v->a = a1;
            if (!a1) v->on = 0;
            continue;
        }

        /* across the chunk: the steps and the gain glide from where they were */
        di1 = ((int32_t)(i1n >> 4) - (int32_t)(v->inc1 >> 4)) / (int32_t)(n * SY_OS);   /* (>> 4: no overflow) */
        di2 = ((int32_t)(i2n >> 4) - (int32_t)(v->inc2 >> 4)) / (int32_t)(n * SY_OS);
        da = (a1 - v->a) / (int32_t)n;
        r1 = (uint32_t)(32768 + v->tol_rise1);
        r2 = (uint32_t)((int32_t)m->rise2 + v->tol_rise2);
        kup1 = 0x80000000u / r1; kdn1 = 0x80000000u / (65536u - r1);
        kup2 = 0x80000000u / r2; kdn2 = 0x80000000u / (65536u - r2);
        i1 = v->inc1; i2 = v->inc2;
        fm = (int32_t)m->fm + q->xmod;          /* the MODE's and X-MOD, below 1 (Q7) */
        if (fm > 120) fm = 120;
        cg = 256 + (int32_t)q->cmos * 1792 / 127;   /* CMOS: x1 .. x8, Q8 */
        for (i = 0; i < n; i++) {
            int32_t s;
            for (j = 0; j < SY_OS; j++) {
                int32_t o1 = sy_cmos(sy_tri(v->ph1 >> 16, r1, kup1, kdn1), cg);
                int32_t o2 = sy_cmos(sy_tri(v->ph2 >> 16, r2, kup2, kdn2), cg);
                int32_t x, x2, nz = (int32_t)sy_rand(&v->rnd) >> 16;
                uint32_t st2 = i2;
                if (fm)                         /* OSC1 bends OSC2's rate, never below zero (fm < 1) */
                    st2 = (uint32_t)((int64_t)i2 + (((int64_t)i2 * ((o1 * fm) >> 7)) >> 15));
                v->ph1 += i1;
                v->ph2 += st2;
                i1 += (uint32_t)(di1 * 16);
                i2 += (uint32_t)(di2 * 16);
                x = ((o1 * m->l1 + o2 * m->l2 + nz * m->ln) >> 7) * SY_DRIVE;
                x = x > 32767 ? 32767 : x < -32767 ? -32767 : x;
                x2 = (x * x) >> 15;             /* the inverters' soft clip: 1.5 x - 0.5 x^3 */
                x = (3 * x - ((x * x2) >> 15)) >> 1;
                v->y1 += (g1 * (x - v->y1)) >> 15;
                v->y2 += (g2 * (v->y1 - v->y2)) >> 15;
                for (k2 = 6; k2; k2--) v->z[k2] = v->z[k2 - 1];
                v->z[0] = v->y2;
            }
            /* back to 44.1 kHz through a 7-tap half-band (-1 0 9 16 9 0 -1) / 32: flat to ~15 kHz, where the old
             * pair average lost 7 dB at 16 kHz and dulled the noise */
            s = (9 * (v->z[2] + v->z[4]) + 16 * v->z[3] - v->z[0] - v->z[6]) >> 5;
            s = (s * v->a) >> 15;
            v->a += da;
            out[i] += s;
        }
        v->inc1 = i1n; v->inc2 = i2n;
        v->a = a1;
        if (!a1) v->on = 0;
    }
}
#endif
