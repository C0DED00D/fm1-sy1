/* SY1, tested natively: sy1.c is included whole, driven through ui() / midi() / cb_midi_fast() / render() with a
 * fake host, one 16-frame chunk a render() call. Each preset's sound goes to out/tests/sy1_NN_NAME.wav. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define CB_MIDI_FAST 1
static volatile uint32_t cb_frame;
int cb_midi_fast(uint32_t st, uint32_t d1, uint32_t d2, uint32_t due);
int cb_clock_fast(uint32_t st, uint32_t ticks, uint32_t due);
#include "../sy1/sy1.c"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- the fake host */
static uint64_t T;
static uint32_t h_ms(void) { return (uint32_t)(T * 1000u / SR); }
static uint32_t h_ticks(void) { return (uint32_t)(T * 24000000u / SR); }
static void h_log(const char *s) { (void)s; }
static void h_log_u32(const char *s, uint32_t v) { (void)s; (void)v; }
static int n_fill, n_blit;
static void h_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; n_fill++; }
static void h_text(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t center) { (void)x; (void)y; (void)w; (void)big; (void)s; (void)fg; (void)center; }
static void h_cv_begin(int32_t w, int32_t h, uint16_t bg) { (void)w; (void)h; (void)bg; }
static void h_cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
static void h_cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) { (void)x0; (void)y0; (void)x1; (void)y1; (void)c; }
static void h_cv_pixel(int32_t x, int32_t y, uint16_t c) { (void)x; (void)y; (void)c; }
static char last_text[64][32]; static int n_text;
static void h_cv_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t fg) { (void)x; (void)y; (void)big; (void)fg; if (n_text < 64) { strncpy(last_text[n_text], s, 31); n_text++; } }
static void h_cv_blit(int32_t x, int32_t y) { (void)x; (void)y; n_blit++; }
static uint8_t leds[64];
static void h_led(uint32_t id, uint32_t on) { if (id < 64u) leds[id] = (uint8_t)on; }
static int h_load(void *p, uint32_t n) { (void)p; (void)n; return -1; }
static void h_save(const void *p, uint32_t n) { (void)p; (void)n; }
static void h_midi_send(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; }
static uint32_t h_master(void) { return 4096u; }
static uint8_t bank[sizeof(store_t)]; static uint32_t bank_n; static int bank_has;
static int h_bank_load(void *p, uint32_t n) { if (!bank_has || n != bank_n) return -1; memcpy(p, bank, n); return 0; }
static int h_bank_save(const void *p, uint32_t n) { memcpy(bank, p, n); bank_n = n; bank_has = 1; return 0; }
static hb_host_t HOST = {
    .abi = HB_ABI, .size = sizeof(hb_host_t), .ms = h_ms, .ticks = h_ticks, .log = h_log, .log_u32 = h_log_u32,
    .fill = h_fill, .text = h_text, .cv_begin = h_cv_begin, .cv_rect = h_cv_rect, .cv_line = h_cv_line,
    .cv_pixel = h_cv_pixel, .cv_text = h_cv_text, .cv_blit = h_cv_blit, .led = h_led, .load = h_load, .save = h_save,
    .midi_send = h_midi_send, .master = h_master, .bank_load = h_bank_load, .bank_save = h_bank_save,
};

static int32_t outb[2 * CH];
static int32_t chunk(void)                      /* one chunk, as the host; the left channel's peak */
{
    int32_t pk = 0; uint32_t i;
    memset(outb, 0, sizeof outb);
    cb_frame = (uint32_t)T;
    render(outb, CH);
    for (i = 0; i < CH; i++) { int32_t a = abs(outb[2u * i]); if (a > pk) pk = a; }
    T += CH;
    if (T % 256u == 0) draw(0);
    return pk;
}
static void adv(uint64_t n) { uint64_t e = T + n; while (T < e) chunk(); }
static uint64_t dn16(uint64_t x) { return x / 16u * 16u; }
static void enc(uint32_t e, int32_t d) { hb_module.ui(HB_EV_ENC | e, d); }
static void btn(uint32_t b) { hb_module.ui(HB_EV_BTN_DOWN | b, 0); hb_module.ui(HB_EV_BTN_UP | b, 0); }
static void quiet(void) { sy_cut_all(); adv(64); }

static void wav_write(const char *path, const int16_t *x, uint32_t n)
{
    FILE *f = fopen(path, "wb"); uint32_t v;
    if (!f) return;
    fwrite("RIFF", 1, 4, f); v = 36u + n * 2u; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f); v = 1u | (1u << 16); fwrite(&v, 4, 1, f); v = SR; fwrite(&v, 4, 1, f);
    v = SR * 2u; fwrite(&v, 4, 1, f); v = 2u | (16u << 16); fwrite(&v, 4, 1, f);
    fwrite("data", 1, 4, f); v = n * 2u; fwrite(&v, 4, 1, f); fwrite(x, 2, n, f); fclose(f);
}
#define LEN (SR * 5u / CH * CH)
static int16_t buf[LEN];

/* zero crossings of channel c's hit in [from, from + len) frames after it, at key semis */
static uint32_t crossings(uint32_t c, int32_t semis, uint32_t from, uint32_t len)
{
    uint32_t zc = 0, i, n; int32_t prev = 0;
    quiet();
    queue_hit(c, semis, 100u);
    adv(from);
    for (n = 0; n < len; n += CH) {
        chunk();
        for (i = 0; i < CH; i++) { int32_t x = outb[2u * i]; if ((x >= 0) != (prev >= 0)) zc++; prev = x; }
    }
    return zc;
}


/* channel c's hit from `from` for `len` frames: the sums of x^2 and of (x[n] - x[n-1])^2 (their ratio: its brightness) */
static void hit_stats(uint32_t c, uint32_t from, uint32_t len, int64_t *sa, int64_t *sd)
{
    uint32_t i, n; int32_t prev = 0;
    *sa = 0; *sd = 0;
    quiet();
    queue_hit(c, 0, 100u);
    adv(from);
    for (n = 0; n < len; n += CH) {
        chunk();
        for (i = 0; i < CH; i++) { int32_t x = outb[2u * i]; *sa += (int64_t)x * x; *sd += (int64_t)(x - prev) * (x - prev); prev = x; }
    }
}

int main(void)
{
    uint32_t k, i, n, ok_peak = 1, ok_end = 1;
    uint64_t arr, due, first = 0;
    hb_module.init(&HOST);
    hb_module.draw(1);

    printf("timing\n");                         /* a MIDI note from the MIDI task starts in its due frame's chunk */
    adv(4000);
    arr = T + 1003u; due = arr + 64u;
    while (T + CH <= arr) chunk();
    CHECK(cb_midi_fast(0x90u, 60, 100, (uint32_t)due) == 1, "a note on MIDI channel 1: taken");
    while (T < due + 64u) { if (chunk() && !first) first = T - CH; }
    CHECK(first == dn16(due), "it starts in its due frame's chunk (%llu, want %llu)", (unsigned long long)first, (unsigned long long)dn16(due));
    CHECK(SYV[0].on && !SYV[1].on, "on channel 1's voice");
    CHECK(cb_midi_fast(0x91u, 60, 100, (uint32_t)T) == 1 && (adv(32), SYV[1].on), "MIDI channel 2: channel 2's voice");
    CHECK(cb_midi_fast(0x92u, 60, 100, (uint32_t)T) == 0, "MIDI channel 3: not taken");
    CHECK(cb_midi_fast(0x80u, 60, 100, (uint32_t)T) == 0 && cb_midi_fast(0x90u, 60, 0, (uint32_t)T) == 0, "note offs: not taken");

    printf("tuning\n");                         /* A2 with no sweep: 110 Hz at C4, an octave up at C5; FINE moves it */
    load_preset(0, 0);
    S.p[0].note = 45; S.p[0].sw_dir = 0; S.p[0].fine = 0;
    n = crossings(0, 0, SR / 10u, SR * 15u / 100u);
    CHECK(n >= 31u && n <= 35u, "TUNE A2 plays 110 Hz at C4 (%u crossings in 150 ms, want ~33)", n);
    n = crossings(0, 12, SR / 10u, SR * 15u / 100u);
    CHECK(n >= 63u && n <= 69u, "and 220 Hz at C5 (%u, want ~66)", n);
    S.p[0].note = 57; S.p[0].fine = 50;         /* A3 + 50 cents: 226 Hz */
    n = crossings(0, 0, SR / 10u, SR * 15u / 100u);
    CHECK(n >= 65u && n <= 71u, "TUNE A3 + 50 cents: ~226 Hz (%u, want ~68)", n);


    printf("cmos, hold, osc2, x-mod\n");
    {
        int64_t a0, d0, a1, d1;
        load_preset(0, 0);
        S.p[0].note = 45; S.p[0].sw_dir = 0; S.p[0].width = 127; S.p[0].decay = 100;
        hit_stats(0, SR / 10u, SR / 10u, &a0, &d0);
        S.p[0].cmos = 127;
        hit_stats(0, SR / 10u, SR / 10u, &a1, &d1);
        CHECK(d1 * 10000 / a1 > d0 * 10000 / a0 * 3 / 2, "CMOS up: a brighter tone (%lld vs %lld per mille)",
              (long long)(d1 * 10000 / a1), (long long)(d0 * 10000 / a0));
        S.p[0].cmos = 0;
        hit_stats(0, SR * 4u / 10u, SR / 5u, &a0, &d0);
        S.p[0].hold = 100;
        hit_stats(0, SR * 4u / 10u, SR / 5u, &a1, &d1);
        CHECK(a1 * 20 < a0, "HOLD: the tail is gone (%lld vs %lld)", (long long)a1, (long long)a0);
        hit_stats(0, 0, SR / 20u, &a1, &d1);
        CHECK(a1 > 0, "HOLD: the hit still sounds at first");
        S.p[0].hold = 0; S.p[0].mode = 1;       /* MODE B: OSC2 heard */
        n = crossings(0, 0, SR / 10u, SR * 15u / 100u);
        S.p[0].o2 = 12;
        k = crossings(0, 0, SR / 10u, SR * 15u / 100u);
        CHECK(k * 10u >= n * 17u && k * 10u <= n * 23u, "OSC2 +12: an octave up (%u vs %u crossings)", k, n);
        S.p[0].o2 = 0; S.p[0].mode = 2;        /* MODE C: OSC1 and OSC2 heard, no FM of its own */
        {   /* X-MOD bends OSC2 by OSC1: new, clangy partials, so the wave is another one */
            int64_t e0 = 0, ed = 0; uint32_t m2;
            for (m2 = 0; m2 < 2u; m2++) {
                S.p[0].xmod = m2 ? 127u : 0u;
                quiet(); sy_init(7u); queue_hit(0, 0, 100u); adv(SR / 10u);
                for (n = 0; n < SR / 10u; n += CH) {
                    chunk();
                    for (i = 0; i < CH; i++) {
                        int32_t x = outb[2u * i];
                        if (!m2) { buf[n + i] = (int16_t)x; e0 += (int64_t)x * x; }
                        else ed += (int64_t)(x - buf[n + i]) * (x - buf[n + i]);
                    }
                }
            }
            CHECK(ed * 5 > e0, "X-MOD: another wave (difference %lld%% of the energy)", (long long)(ed * 100 / (e0 ? e0 : 1)));
            S.p[0].xmod = 0; sy_init(1u);
        }
        (void)d0; (void)d1; (void)a0; (void)a1; (void)0;
    }

    printf("presets\n");                        /* every preset sounds, stays in range, ends; written out to hear */
    for (k = 0; k < SY_NPRESET; k++) {
        char path[64]; int32_t pk = 0, v;
        quiet();
        load_preset(0, k);
        queue_hit(0, 0, 110u);
        for (n = 0; n < LEN; n += CH) {
            chunk();
            for (i = 0; i < CH; i++) {
                v = outb[2u * i];
                if (v > 32767 || v < -32768) ok_peak = 0;
                if (abs(v) > pk) pk = abs(v);
                buf[n + i] = (int16_t)v;
            }
        }
        snprintf(path, sizeof path, "sy1_%02u_%s.wav", k + 1u, SY_PRESET[k].name);
        wav_write(path, buf, LEN);
        printf("  %-7s peak %6d\n", SY_PRESET[k].name, pk);
        CHECK(pk > 3000, "%s sounds (peak %d)", SY_PRESET[k].name, pk);
        if (SYV[0].on) { ok_end = 0; printf("  %s still on after 5 s\n", SY_PRESET[k].name); }
    }
    CHECK(ok_peak, "every preset within full scale");
    CHECK(ok_end, "every preset ends within 5 s");

    printf("panel\n");
    quiet();
    sel = 0; page = 0; load_preset(0, 0); load_preset(1, 8);
    enc(HB_ENC_KNOB2, 5);
    CHECK(S.p[0].decay == SY_PRESET[0].decay + 15, "KNOB2: DECAY up, a fast turn x3 (%u)", S.p[0].decay);
    enc(HB_ENC_ALGORITHM, 1);
    CHECK(S.p[0].mode == 1, "ALGORITHM: MODE A -> B (%u)", S.p[0].mode);
    btn(HB_BTN_SEL);
    CHECK(sel == 1, "SEL: channel 2");
    enc(HB_ENC_KNOB3, -1);
    CHECK(S.p[1].width == SY_PRESET[8].width - 1 && S.p[0].width == SY_PRESET[0].width, "KNOB3 edits channel 2's WIDTH only (%u, %u)", S.p[1].width, S.p[0].width);
    btn(HB_BTN_EDIT);
    enc(HB_ENC_ALGORITHM, 1);
    CHECK(page == 1 && S.p[1].sw_dir == SY_PRESET[8].sw_dir + 1, "EDIT: page 2, ALGORITHM: SWEEP one step up (%d)", S.p[1].sw_dir);
    enc(HB_ENC_SELECT, 2);
    CHECK(S.p[1].lfo_wave == 1, "SELECT: LFO wave (%u)", S.p[1].lfo_wave);
    btn(HB_BTN_FX);
    CHECK(S.p[1].sh == 1, "FX: S&H on");
    btn(HB_BTN_REC); adv(32);
    CHECK(SYV[1].on, "REC: TRIGGER 2");
    btn(HB_BTN_PLAY); adv(32);
    CHECK(SYV[0].on, "PLAY: TRIGGER 1");
    btn(HB_BTN_EDIT);
    CHECK(page == 2, "EDIT again: page 3");
    sel = 0;
    enc(HB_ENC_KNOB1, 1); enc(HB_ENC_KNOB2, 2); enc(HB_ENC_KNOB3, -3); enc(HB_ENC_KNOB4, 1);
    CHECK(S.p[0].cmos == SY_PRESET[0].cmos + 1 && S.p[0].hold == SY_PRESET[0].hold + 2 && S.p[0].o2 == SY_PRESET[0].o2 - 1
          && S.p[0].xmod == SY_PRESET[0].xmod + 1, "page 3: CMOS, HOLD, OSC2, X-MOD (%u %u %d %u)",
          S.p[0].cmos, S.p[0].hold, S.p[0].o2, S.p[0].xmod);
    hb_module.draw(0);
    btn(HB_BTN_EDIT);
    CHECK(page == 0, "EDIT a third time: back to page 1");
    hb_module.midi(0xB0u, CC_CMOS, 127); hb_module.midi(0xB0u, CC_HOLD, 64);
    hb_module.midi(0xB0u, CC_OSC2, 127); hb_module.midi(0xB0u, CC_XMOD, 10);
    CHECK(S.p[0].cmos == 127 && S.p[0].hold == 64 && S.p[0].o2 == 24 && S.p[0].xmod == 10, "CCs 14-17: CMOS, HOLD, OSC2, X-MOD");
    hb_module.midi(0xB0u, CC_OSC2, 0);
    CHECK(S.p[0].o2 == -24, "CC 16 at 0: OSC2 -24");
    sel = 1;
    hb_module.ui(HB_EV_KEY_DOWN | 7u, 0); adv(32);
    CHECK(SYV[1].on && SYV[1].semis == 0, "key C4 plays the selected channel at its TUNE (semis %d)", SYV[1].semis);
    enc(HB_ENC_PRESETS, 1);
    CHECK(S.preset[1] == 9 && S.p[1].sh == 1 && S.p[1].note == 60, "PRESETS: the next preset into channel 2 (%u)", S.preset[1]);
    hb_module.midi(0xB0u, CC_DECAY, 127);
    CHECK(S.p[0].decay == 127, "CC 23 on MIDI channel 1: channel 1's DECAY");
    hb_module.draw(0);

    printf("save\n");
    btn(HB_BTN_SAVE);
    CHECK(bank_has, "SAVE writes the store");
    S.p[0].decay = 3;
    hb_module.init(&HOST);
    CHECK(S.p[0].decay == 127 && S.preset[1] == 9, "a restart loads what was saved");

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
