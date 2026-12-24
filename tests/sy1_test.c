/* SY1, tested natively: sy1.c is included whole, driven through ui() / midi() / sy_midi_fast() / sy_clock_fast() /
 * render() with a fake host, one 16-frame chunk a render() call. Each preset's sound goes to
 * out/tests/sy1_NN_NAME.wav, and pattern 1 playing to out/tests/sy1_pattern1.wav. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stdint.h>

#define SY_MIDI_FAST 1
static volatile uint32_t sy_frame;
int sy_midi_fast(uint32_t st, uint32_t d1, uint32_t d2, uint32_t due);
int sy_clock_fast(uint32_t st, uint32_t ticks, uint32_t due);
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
static int32_t h_text_w(uint32_t big, const char *s) { return (int32_t)strlen(s) * (big ? 16 : 8); }
static uint8_t bank[sizeof(store_t)]; static uint32_t bank_n; static int bank_has;
static int h_bank_load(void *p, uint32_t n) { if (!bank_has || n != bank_n) return -1; memcpy(p, bank, n); return 0; }
static int h_bank_save(const void *p, uint32_t n) { memcpy(bank, p, n); bank_n = n; bank_has = 1; return 0; }
static hb_host_t HOST = {
    .abi = HB_ABI, .size = sizeof(hb_host_t), .ms = h_ms, .ticks = h_ticks, .log = h_log, .log_u32 = h_log_u32,
    .fill = h_fill, .text = h_text, .cv_begin = h_cv_begin, .cv_rect = h_cv_rect, .cv_line = h_cv_line,
    .cv_pixel = h_cv_pixel, .cv_text = h_cv_text, .cv_blit = h_cv_blit, .led = h_led, .load = h_load, .save = h_save,
    .midi_send = h_midi_send, .master = h_master, .bank_load = h_bank_load, .bank_save = h_bank_save,
    .text_w = h_text_w,
};

static int32_t outb[2 * CH];
static int32_t chunk(void)                      /* one chunk, as the host; the left channel's peak */
{
    int32_t pk = 0; uint32_t i;
    memset(outb, 0, sizeof outb);
    sy_frame = (uint32_t)T;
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

/* zero crossings of track c's hit in [from, from + len) frames after it, at key semis */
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


/* track c's hit from `from` for `len` frames: the sums of x^2 and of (x[n] - x[n-1])^2 (their ratio: its brightness) */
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


static int nvoices(void) { int k, n = 0; for (k = 0; k < (int)SY_NV; k++) if (SYV[k].on && !SYV[k].fade) n++; return n; }
static void key(uint32_t k) { hb_module.ui(HB_EV_KEY_DOWN | k, 0); hb_module.ui(HB_EV_KEY_UP | k, 0); }
/* frames from now until track t is next struck (by the sequencer), at most `max` */
static uint64_t until_hit(uint32_t t, uint64_t max)
{
    uint64_t t0 = T;
    trig[t] = 0;
    while (T - t0 < max) { chunk(); if (trig[t]) return T - CH - t0; }
    return max;
}

/* the next 16384 frames of the left channel, and what is in them: a tone's amplitude (Hann window), the rms */
static double tw[16384];
static void tone_run(void) { uint32_t i, j; for (i = 0; i < 16384u; i += CH) { chunk(); for (j = 0; j < CH; j++) tw[i + j] = outb[2u * j]; } }
static double tone_at(double f)
{
    double c = 0, s = 0, w; uint32_t i;
    for (i = 0; i < 16384u; i++) { w = 1 - cos(2 * 3.14159265358979 * i / 16384.); c += w * tw[i] * cos(2 * 3.14159265358979 * f * i / SR); s += w * tw[i] * sin(2 * 3.14159265358979 * f * i / SR); }
    return 2 * sqrt(c * c + s * s) / 16384.;
}
/* (each voice is a few cents out, as built: the strongest within 1 %) */
static double tone(double f) { double m = 0, a; int k; for (k = -8; k <= 8; k++) if ((a = tone_at(f * (1 + k / 800.))) > m) m = a; return m; }
static double tone_rms(void) { double e = 0; uint32_t i; for (i = 0; i < 16384u; i++) e += tw[i] * tw[i]; return sqrt(e / 16384.); }
static uint32_t zero_cross(uint32_t n) { uint32_t i, j, z = 0; static int32_t last; for (i = 0; i < n; i += CH) { chunk(); for (j = 0; j < CH; j++) { int32_t x = outb[2u * j]; if ((x > 0) != (last > 0)) z++; last = x; } } return z; }

int main(void)
{
    uint32_t k, i, n, ok_peak = 1, ok_end = 1;
    uint64_t arr, due, first = 0, a, b;
    hb_module.init(&HOST);
    hb_module.draw(1);

    printf("timing\n");                         /* a MIDI note from the MIDI task starts in its due frame's chunk */
    adv(4000);
    arr = T + 1003u; due = arr + 64u;
    while (T + CH <= arr) chunk();
    CHECK(sy_midi_fast(0x90u, 60, 100, (uint32_t)due) == 1, "a note on MIDI channel 1: taken");
    while (T < due + 64u) { if (chunk() && !first) first = T - CH; }
    CHECK(first == dn16(due), "it starts in its due frame's chunk (%llu, want %llu)", (unsigned long long)first, (unsigned long long)dn16(due));
    CHECK(SYV[0].on && !SYV[1].on, "on track 1's voice (BD)");
    CHECK(sy_midi_fast(0x91u, 60, 100, (uint32_t)T) == 1 && (adv(32), SYV[1].on), "MIDI channel 2: track 2's voice (SD)");
    quiet();
    CHECK(sy_midi_fast(0x99u, 42, 100, (uint32_t)T) == 1 && (adv(32), SYV[T_CH].on && nvoices() == 1), "channel 10, note 42: the closed hat");
    CHECK(sy_midi_fast(0x99u, 38, 100, (uint32_t)T) == 1 && (adv(32), SYV[1].on), "channel 10, note 38: the snare");
    CHECK(sy_midi_fast(0x99u, 47, 100, (uint32_t)T) == 1 && (adv(32), SYV[T_MT].on), "channel 10, note 47: the mid tom");
    quiet();
    CHECK(sy_midi_fast(0x98u, 60, 100, (uint32_t)T) == 1 && (adv(32), SYV[8].on && nvoices() == 1), "MIDI channel 9: track 9's voice (ZAP)");
    CHECK(sy_midi_fast(0x99u, 60, 100, (uint32_t)T) == 0, "channel 10, note 60: not a drum, not taken");
    CHECK(sy_midi_fast(0x9Au, 60, 100, (uint32_t)T) == 0 && sy_midi_fast(0x9Fu, 60, 100, (uint32_t)T) == 0, "MIDI channels 11 and 16: not taken");
    CHECK(sy_midi_fast(0x80u, 60, 100, (uint32_t)T) == 0 && sy_midi_fast(0x90u, 60, 0, (uint32_t)T) == 0, "note offs: not taken");

    printf("tuning\n");                         /* A2 with no sweep: 110 Hz at C4, an octave up at C5; FINE moves it */
    load_preset(0, 0);
    S.p[0].note = 45; S.p[0].sw_dir = 0; S.p[0].fine = 0;
    n = crossings(0, 0, SR / 10u, SR * 15u / 100u);
    CHECK(n >= 31u && n <= 35u, "TUNE A2 plays 110 Hz at C4 (%u crossings in 150 ms, want ~33)", n);
    n = crossings(0, 12, SR / 10u, SR * 15u / 100u);
    CHECK(n >= 63u && n <= 69u, "and 220 Hz at C5 (%u, want ~66)", n);
    S.p[0].note = 57; S.p[0].fine = 50;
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
        CHECK(d1 * 10000 / a1 > d0 * 10000 / a0 * 3 / 2, "CMOS up: a brighter tone");
        S.p[0].cmos = 0;
        hit_stats(0, SR * 4u / 10u, SR / 5u, &a0, &d0);
        S.p[0].hold = 100;
        hit_stats(0, SR * 4u / 10u, SR / 5u, &a1, &d1);
        CHECK(a1 * 20 < a0, "HOLD: the tail is gone");
        S.p[0].hold = 0; S.p[0].mode = 1;
        n = crossings(0, 0, SR / 10u, SR * 15u / 100u);
        S.p[0].o2 = 12;
        k = crossings(0, 0, SR / 10u, SR * 15u / 100u);
        CHECK(k * 10u >= n * 17u && k * 10u <= n * 23u, "OSC2 +12: an octave up (%u vs %u crossings)", k, n);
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
        if (SYV[0].on) ok_end = 0;
        printf("  %-9s peak %6d\n", SY_PRESET[k].name, pk);
        CHECK(pk > 2000, "%s sounds (peak %d)", SY_PRESET[k].name, pk);
        snprintf(path, sizeof path, "sy1_%02u_%s.wav", k + 1, SY_PRESET[k].name);
        for (i = 0; path[i]; i++) if (path[i] == ' ') path[i] = '_';
        wav_write(path, buf, LEN);
    }
    CHECK(ok_peak, "every preset within full scale");
    CHECK(ok_end, "every preset ends within 5 s");

    printf("kit\n");
    bank_has = 0; hb_module.init(&HOST); quiet();
    for (k = 0; k < NT; k++) CHECK(S.preset[k] == TPRESET[k], "track %u starts with %s", k + 1, SY_PRESET[TPRESET[k]].name);
    {   /* the 16 white keys in order are the steps, the first nine black ones the tracks, the last two nothing */
        uint32_t w = 0, b = 0, good = 1;
        for (k = 0; k < 27u; k++) {
            uint32_t n = (k + 5u) % 12u, black = n == 1u || n == 3u || n == 6u || n == 8u || n == 10u;
            uint16_t before = S.pat[S.cur].on[sel]; uint8_t was = sel;
            key(k);
            if (!black) { good &= sel == was && (S.pat[S.cur].on[sel] ^ before) == (1u << w); w++; key(k); }
            else { good &= sel == (b < NT ? b : was) && S.pat[S.cur].on[was] == before; b++; }
        }
        CHECK(good && w == 16u && b == 11u, "white keys: steps 1..16; black keys: BD..ZAP, then two that do nothing");
        adv(32); quiet();
    }
    key(TRACK_KEY[1]); adv(32);
    CHECK(sel == 1 && SYV[1].on && nvoices() == 1, "key G#3: selects SD and strikes it, on its own voice");
    key(TRACK_KEY[1]); adv(32);
    CHECK(nvoices() == 1, "struck again: the same voice, restarted (no second one)");
    key(TRACK_KEY[T_OH]); adv(32);
    CHECK(SYV[T_OH].on && !SYV[T_OH].fade, "OH rings");
    key(TRACK_KEY[T_CH]); adv(32);
    CHECK(SYV[T_CH].on && (!SYV[T_OH].on || SYV[T_OH].fade), "CH chokes OH");
    adv(SR / 50u);
    CHECK(!SYV[T_OH].on, "OH gone within 20 ms of the choke");
    quiet();
    for (k = 0; k < NT; k++) { S.p[k].decay = 127; S.p[k].hold = 0; }
    S.voices = 4;
    for (k = 0; k < 6u; k++) { queue_hit(k == T_CH ? 8u : k, 0, 100u); adv(64); }
    CHECK(nvoices() <= 4, "VOICES 4: six tracks struck, %d sounding (the quietest faded)", nvoices());
    S.voices = NT;
    for (k = 0; k < NT; k++) queue_hit(k, 0, 100u);
    adv(32);
    CHECK(nvoices() == (int)NT - 1 || nvoices() == (int)NT, "VOICES 9: all nine tracks sound (CH choked OH): %d", nvoices());

    CHECK(!strcmp(TNAME[T_MT], "MT") && S.p[2].note < S.p[T_MT].note && S.p[T_MT].note < S.p[T_MT + 1u].note, "MT is tuned between LT and HT");

    printf("sequencer\n");
    bank_has = 0; hb_module.init(&HOST); quiet();
    btn(HB_BTN_PLAY); adv(32);
    CHECK(playing && step_now == 0 && SYV[0].on, "PLAY: step 1 at once, BD on it");
    a = until_hit(1, SR * 2u);              /* SD is on step 5 */
    CHECK(a + 32u >= 4u * 5512u - 32u && a + 32u <= 4u * 5512u + 48u, "120 BPM: SD on step 5, 4 sixteenths later (%llu frames, want ~22050)", (unsigned long long)(a + 32u));
    btn(HB_BTN_PLAY); adv(32);
    CHECK(!playing && step_now == 0xFF, "PLAY again: stopped");
    S.pat[0].on[2] = 0x0003u; S.swing = 66;
    btn(HB_BTN_PLAY);
    a = until_hit(2, SR);                   /* LT on steps 1 and 2 */
    b = until_hit(2, SR);
    CHECK(b >= 2u * 5512u * 66u / 100u - 32u && b <= 2u * 5512u * 66u / 100u + 32u, "SWING 66 %%: step 2 comes 66 %% into the eighth (%llu frames, want ~7276)", (unsigned long long)b);
    btn(HB_BTN_PLAY); S.swing = 50; S.pat[0].on[2] = 0; adv(64);
    S.len = 4; S.pat[0].on[3] = 0x0001u;
    btn(HB_BTN_PLAY);
    a = until_hit(3, SR); b = until_hit(3, SR);
    CHECK(b >= 4u * 5512u - 32u && b <= 4u * 5512u + 32u, "LENGTH 4: step 1 again after 4 steps (%llu frames)", (unsigned long long)b);
    S.len = NS; S.pat[0].on[3] = 0;
    S.pat[1].on[7] = 0x0001u;
    btn(HB_BTN_OCT_UP);
    CHECK(S.cur == 0 && next_pat == 1, "OCT+ while playing: pattern 2 waits for the bar");
    a = until_hit(7, SR * 3u);
    CHECK(S.cur == 1 && a < SR * 3u, "the next bar: pattern 2, and its step 1 plays");
    btn(HB_BTN_OCT_DOWN); until_hit(0, SR * 3u);
    CHECK(S.cur == 0, "OCT-: back to pattern 1");
    sel = 8;
    key(STEP_KEY[3]);
    CHECK(S.pat[0].on[8] == 0x0008u, "step key 4: ZAP on step 4");
    btn(HB_BTN_FX); key(STEP_KEY[3]); btn(HB_BTN_FX);
    CHECK(S.pat[0].acc[8] == 0x0008u, "FX then step key 4: accented");
    key(STEP_KEY[3]);
    CHECK(S.pat[0].on[8] == 0 && S.pat[0].acc[8] == 0, "step key 4 again: off, accent too");
    sel = 0; btn(HB_BTN_SEQ);
    CHECK(S.mute == 1u, "SEQ: BD muted");
    a = until_hit(0, SR * 3u);
    CHECK(a == SR * 3u, "a muted BD is not struck");
    btn(HB_BTN_SEQ);
    sel = 8; btn(HB_BTN_SEQ);
    CHECK(S.mute == 0x100u, "SEQ: the ninth track mutes too (%x)", S.mute);
    btn(HB_BTN_SEQ); sel = 0;
    btn(HB_BTN_REC);
    while (step_now != 2u) chunk();
    key(TRACK_KEY[7]);
    CHECK(S.pat[0].on[7] & 0x000Cu, "REC: MTL struck on step 3 is recorded there (or on step 4)");
    btn(HB_BTN_REC);
    btn(HB_BTN_PLAY); adv(32);
    CHECK(!playing, "stopped");
    {   /* the pattern playing, to hear */
        uint32_t m;
        bank_has = 0; hb_module.init(&HOST); quiet();
        btn(HB_BTN_PLAY);
        for (m = 0; m < LEN; m += CH) { chunk(); for (i = 0; i < CH; i++) buf[m + i] = (int16_t)outb[2u * i]; }
        wav_write("sy1_pattern1.wav", buf, LEN);
        btn(HB_BTN_PLAY); adv(32);
    }

    printf("midi clock\n");
    quiet();
    {
        uint32_t c, iv = 919u;                  /* 120 BPM: 24 clocks a beat */
        uint64_t t0;
        CHECK(sy_clock_fast(0xFAu, 0, (uint32_t)T) == 1, "FA: taken");
        adv(64);
        CHECK(ext_clock && !playing, "FA: waits for the first clock");
        t0 = T;
        for (c = 0; c < 13u; c++) {
            uint64_t d = t0 + 200u + (uint64_t)c * iv;
            sy_clock_fast(0xF8u, 0, (uint32_t)d);
            if (c == 0u) { while (T < d + CH) chunk(); CHECK(playing && step_now == 0, "the first clock: step 1"); }
            if (c == 6u) { while (T < d + CH) chunk(); CHECK(step_now == 1, "the 7th clock: step 2"); }
            if (c == 12u) { while (T < d + CH) chunk(); CHECK(step_now == 2, "the 13th clock: step 3"); }
        }
        btn(HB_BTN_PLAY);
        CHECK(play_cmd == 0, "PLAY under MIDI clock: left to the clock");
        sy_clock_fast(0xFCu, 0, (uint32_t)T); adv(64);
        CHECK(!playing, "FC: stopped");
        sy_clock_fast(0xFBu, 0, (uint32_t)T); sy_clock_fast(0xF8u, 0, (uint32_t)T + 100u); adv(200);
        CHECK(playing && step_now == 3, "FB, then a clock: on from step 4, after where FC stopped (%u)", step_now);
        sy_clock_fast(0xFCu, 0, (uint32_t)T); adv(64);
        adv(SR);
        CHECK(!ext_clock, "no clock for a second: back to the internal clock");
    }

    printf("panel\n");
    bank_has = 0; hb_module.init(&HOST); quiet();
    for (k = 0; k < 4u; k++) btn(HB_BTN_EDIT);
    CHECK(page == 0, "EDIT: four pages, round");
    for (k = 0; k < 3u; k++) btn(HB_BTN_EDIT);
    enc(HB_ENC_KNOB1, 5); enc(HB_ENC_KNOB2, 8); enc(HB_ENC_KNOB3, -4); enc(HB_ENC_KNOB4, -2);
    CHECK(S.tempo == 135 && S.swing == 58 && S.len == 12 && S.voices == 7, "page 4: TEMPO, SWING, LENGTH, VOICES (%u %u %u %u)", S.tempo, S.swing, S.len, S.voices);
    enc(HB_ENC_ALGORITHM, 1);
    CHECK(S.cur == 1, "page 4, ALGORITHM: pattern 2");
    btn(HB_BTN_EDIT);
    sel = 2;
    enc(HB_ENC_KNOB2, 1);
    CHECK(S.p[2].decay == SY_PRESET[0].decay + 1 && S.p[0].decay == SY_PRESET[1].decay, "page 1, KNOB2: LT's DECAY only");
    enc(HB_ENC_PRESETS, 1);
    CHECK(S.preset[2] == 1 && S.p[2].note == SY_PRESET[1].note, "PRESETS: KICK into LT");
    hb_module.midi(0xB3u, CC_DECAY, 5);
    CHECK(S.p[T_MT].decay == 5, "CC 23 on MIDI channel 4: MT's DECAY");
    hb_module.midi(0x99u, 46, 100); adv(32);
    CHECK(SYV[T_OH].on, "channel 10 note 46 through midi(): OH");
    sel = 1; S.cur = 0; S.len = NS; hb_module.draw(0);
    CHECK(leds[HB_LED_KEY(STEP_KEY[4])] == 1 && leds[HB_LED_KEY(STEP_KEY[12])] == 1 && leds[HB_LED_KEY(STEP_KEY[0])] == 0, "the step keys light SD's steps 5 and 13 (%u %u %u, cur %u on %04x)", leds[HB_LED_KEY(STEP_KEY[4])], leds[HB_LED_KEY(STEP_KEY[12])], leds[HB_LED_KEY(STEP_KEY[0])], S.cur, S.pat[S.cur].on[1]);
    CHECK(leds[HB_LED_KEY(TRACK_KEY[1])] == 1, "the SD key lit");

    printf("save\n");
    S.pat[5].on[7] = 0xBEEFu; S.tempo = 99;
    btn(HB_BTN_SAVE);
    CHECK(bank_has, "SAVE writes the store");
    S.pat[5].on[7] = 0; S.tempo = 120;
    hb_module.init(&HOST);
    CHECK(S.pat[5].on[7] == 0xBEEFu && S.tempo == 99 && S.preset[2] == 1, "a restart loads the kit and the patterns");
    hb_module.draw(1);

    printf("mix\n");
    {
        uint8_t l0[NT]; uint16_t on0 = S.pat[S.cur].on[0], pg = page; int32_t spread;
        mix = 0; sel = 0; btn(HB_BTN_ENV);
        for (k = 0; k < NT; k++) { S.preset[k] = TPRESET[k]; S.p[k] = SY_PRESET[TPRESET[k]]; l0[k] = S.p[k].level; }
        CHECK(mix == 1, "ENV: the MIX screen");
        key(STEP_KEY[15]);
        CHECK(S.p[0].level == 127 && S.pat[S.cur].on[0] == on0, "lower key 16: BD at 127, no step touched");
        hb_module.draw(0);
        CHECK(leds[HB_LED_KEY(STEP_KEY[15])] == 1 && leds[HB_BTN_ENV] == 1, "all 16 lower keys lit, and ENV");
        key(STEP_KEY[7]); hb_module.draw(0);
        CHECK(S.p[0].level == 64 && leds[HB_LED_KEY(STEP_KEY[7])] == 1 && leds[HB_LED_KEY(STEP_KEY[8])] == 0, "lower key 8: half, 8 keys lit");
        for (i = 0, k = 0; k < NS; k++) { key(STEP_KEY[k]); i += mix_keys(S.p[0].level) == k + 1u; }
        CHECK(i == NS, "each lower key lights itself and those before it (%u)", (unsigned)i);
        encoder(HB_ENC_KNOB3, -2);
        for (i = 0, k = 1; k < NT; k++) i += S.p[k].level == l0[k] - 2;
        CHECK(i == NT - 1u && S.p[0].level == 127, "KNOB3: the other eight down by 2, BD as it was");
        spread = S.p[1].level - S.p[5].level;
        for (k = 0; k < 90; k++) encoder(HB_ENC_KNOB3, -3);
        for (i = 0, k = 1; k < NT; k++) i += S.p[k].level >= 1;
        CHECK(i == NT - 1u && S.p[1].level - S.p[5].level == spread, "KNOB3 all the way down: none silent, their balance kept");
        for (k = 0; k < 90; k++) encoder(HB_ENC_KNOB3, 3);
        for (i = 0, k = 1; k < NT; k++) i += S.p[k].level == 127;
        CHECK(i >= 1u && S.p[1].level - S.p[5].level == spread, "KNOB3 all the way up: the loudest at 127, their balance kept");
        encoder(HB_ENC_KNOB4, -2);
        CHECK(S.p[0].level == 125, "KNOB4: BD's LEVEL");
        S.p[0].level = 100; encoder(HB_ENC_PRESETS, 1); encoder(HB_ENC_PRESETS, -1);
        CHECK(S.preset[0] == TPRESET[0] && S.p[0].level == 100, "PRESETS there and back: BD's volume as it was set");
        S.p[0].level = 0; encoder(HB_ENC_PRESETS, 1);
        CHECK(S.p[0].level == 0, "PRESETS on a silent track: still silent");
        {   /* what is heard: BD against SD, each struck on its own */
            int32_t pk[4] = {0, 0, 0, 0}, c;
            static const uint8_t LV[4][2] = {{0, 127}, {0, 64}, {1, 105}, {1, 53}};
            S.p[0] = SY_PRESET[TPRESET[0]]; S.p[1] = SY_PRESET[TPRESET[1]];
            for (i = 0; i < 4u; i++) {
                quiet(); S.p[LV[i][0]].level = LV[i][1]; queue_hit(LV[i][0], 0, 100u);
                for (k = 0; k < SR / 4u / CH; k++) if ((c = chunk()) > pk[i]) pk[i] = c;
            }
            quiet();
            CHECK(pk[1] * 100 / pk[0] >= 46 && pk[1] * 100 / pk[0] <= 55, "BD at half LEVEL: half the output (%d of %d)", pk[1], pk[0]);
            CHECK(pk[3] * 100 / pk[2] >= 42 && pk[3] * 100 / pk[2] <= 60, "SD too (%d of %d)", pk[3], pk[2]);
            printf("  BD at 127 peaks at %d, SD at 53 at %d\n", pk[0], pk[3]);
        }
        btn(HB_BTN_EDIT);
        CHECK(mix == 0 && page == pg, "EDIT: back to the page before");
        key(STEP_KEY[3]);
        CHECK(S.pat[S.cur].on[0] == (on0 ^ 8u), "the lower keys are steps again");
        key(STEP_KEY[3]); kit_defaults();
        hb_module.draw(1);
    }

    printf("sine\n");
    {
        sy_patch_t was = S.p[0], *p = &S.p[0];
        double a1, a2, a3; uint32_t m;
        btn(HB_BTN_HOME);
        CHECK(p->eng == 1 && p->mtune == was.note + 7, "HOME: BD is a SINE voice, OSC2 a fifth up at first");
        adv(256); quiet();
        {
            sy_patch_t a = *p, b = *p; uint32_t g;
            page = 0; enc(HB_ENC_SELECT, 1); enc(HB_ENC_KNOB4, 1); hb_module.draw(0);
            b.mtune++; b.mlevel++;
            CHECK(!memcmp(p, &b, sizeof b) && strstr(info_shown[1], "MOD TUN") && strstr(info_shown[3], "MOD LVL"), "SINE, page 1: SELECT MOD TUNE, KNOB4 MOD LEVEL, and nothing else moves");
            *p = a; b = a; page = 2;
            for (g = HB_ENC_KNOB1; g <= HB_ENC_KNOB4; g++) enc(g, 1);
            enc(HB_ENC_SELECT, 1); hb_module.draw(0);
            b.strike++; b.hold++; b.level++; b.fine++;
            CHECK(!memcmp(p, &b, sizeof b) && strstr(info_shown[2], "STRIKE") && strstr(info_shown[3], "LEVEL"), "SINE, MOD page: STRIKE, HOLD, LEVEL, FINE");
            *p = a; page = 0; hb_module.draw(0);
        }
        btn(HB_BTN_HOME); quiet();
        hb_module.draw(0); { sy_patch_t a = *p; enc(HB_ENC_SELECT, 1); enc(HB_ENC_KNOB4, 1); hb_module.draw(0);
          CHECK(p->fine == a.fine + 1 && p->level == a.level + 1 && p->mtune == a.mtune && strstr(info_shown[1], "FINE") && strstr(info_shown[3], "|LEVEL"), "SY-1, page 1: FINE and LEVEL as ever"); *p = a; }
        p->mtune = was.mtune; p->mlevel = was.mlevel; p->strike = was.strike;
        CHECK(!memcmp(p, &was, sizeof was), "HOME again: the SY-1 sound as it was");
        /* what each mode sounds: OSC1 at A4 (440 Hz), OSC2 at A5 + a fifth (1319 Hz), wide open, no strike */
        btn(HB_BTN_HOME); quiet();
        p->note = 69; p->mtune = 88; p->fine = 0; p->decay = 127; p->width = 127; p->sw_dir = 0; p->lfo_wave = 0; p->hold = 0; p->strike = 0; p->level = 100;
#define TONES(md, lv) do { p->mode = md; p->mlevel = lv; quiet(); queue_hit(0, 0, 100u); adv(2048); tone_run(); } while (0)
        TONES(0, 127); a1 = tone(440); a2 = tone(1318.5); a3 = tone(880);
        CHECK(a1 > 1000 && a2 > a1 / 2 && a3 < a1 / 30, "A: both sines, nothing else (%.0f %.0f, %.0f between)", a1, a2, a3);
        TONES(0, 0); a1 = tone(440); a2 = tone(1318.5);
        CHECK(a2 < a1 / 100, "A, MOD LEVEL 0: OSC1 alone (%.0f %.0f)", a1, a2);
        TONES(1, 127); a1 = tone(1 / (1 / 440. + 1 / 1318.5));
        CHECK(a1 > 500 , "B: a cycle of each in turn, repeating at 330 Hz (%.0f)", a1);
        TONES(2, 0); a1 = tone(440); a2 = tone(440 + 1318.5);
        CHECK(a1 > 1000 && a2 < a1 / 100, "C, MOD LEVEL 0: a plain sine (%.0f %.0f)", a1, a2);
        TONES(2, 40); a2 = tone(440 + 1318.5); a3 = tone(1318.5 - 440);
        CHECK(a2 > 300 && a3 > 300, "C: FM sidebands either side, the lower one through zero (%.0f %.0f)", a2, a3);
        p->mtune = 57; TONES(3, 0); a1 = tone(220); a2 = tone(330);
        CHECK(a2 < (a1 + tone(440)) / 30, "D: OSC1 locked to OSC2's 220 Hz (%.0f, %.0f at 330)", a1, a2);
        p->note = 76; TONES(3, 0); a1 = tone(220) + tone(440) + tone(660) + tone(880); a2 = tone(330) + tone(550);
        CHECK(a1 > 1000 && a2 < a1 / 20, "D: tuned away from it, still locked (%.0f, %.0f between)", a1, a2);
        p->note = 69; p->mtune = 88; TONES(4, 0); a1 = tone(1318.5 - 440); a2 = tone(1318.5 + 440); a3 = tone(440) + tone(1318.5);
        CHECK(a1 > 500 && a2 > 500 && a3 < a1 / 20, "E: the sum and the difference, not the two (%.0f %.0f, %.0f)", a1, a2, a3);
        TONES(5, 0); CHECK(tone_rms() < 2, "F, MOD LEVEL 0: silent");
        TONES(5, 127); a1 = tone_rms();
        CHECK(a1 > 500 && tone(440) < a1 / 3, "F: noise, no tone (rms %.0f)", a1);
        /* the filter: four poles. OSC1 an octave apart, far above the cutoff */
        p->width = 10; p->note = 84; p->mtune = 96; TONES(0, 127); a1 = tone(1046.5); a2 = tone(2093);
        CHECK(a1 / a2 > 10 && a1 / a2 < 18, "the filter falls ~24 dB an octave (x%.1f)", a1 / a2);
        /* STRIKE: up at the hit, at its pitch in a few ms */
        p->width = 127; p->note = 45; p->strike = 127; p->mode = 0; p->mlevel = 0;
        quiet(); queue_hit(0, 0, 100u); m = zero_cross(220); i = zero_cross(882);
        CHECK(m > 10 && i <= 6, "STRIKE: %u crossings in the first 5 ms, %u in the 20 after", m, i);
        /* the LFO on the volume */
        p->strike = 0; p->note = 69; p->lfo_wave = 3; p->lfo_depth = 127; p->lfo_speed = 90; quiet(); queue_hit(0, 0, 100u); adv(2048);
        { int32_t hi = 0, lo = 1 << 30, c; for (k = 0; k < 400; k++) { for (i = 0, c = 0; i < 10; i++) { int32_t x = chunk(); if (x > c) c = x; } if (c > hi) hi = c; if (c < lo) lo = c; }
          CHECK(lo < hi / 20, "LFO on FLT: the volume goes up and down (%d..%d)", lo, hi); }
        btn(HB_BTN_HOME); CHECK(p->lfo_wave == 1, "back to SY-1: the LFO is an SY-1's again");
        /* any knob anywhere, switching while it rings: nothing out of range (the sanitizers watch) */
        for (k = 0; k < 3000u; k++) {
            uint32_t r = (uint32_t)rand();
            if (r % 7u == 0) btn(r % 2u ? HB_BTN_HOME : HB_BTN_EDIT); else enc(r % 6u, (int32_t)(r / 64u % 61u) - 30);
            if (k % 5u == 0) queue_hit(sel, (int32_t)(r / 4096u % 49u) - 24, 127u);
            adv(64); if (k % 50u == 0) hb_module.draw(1);
        }
        for (i = 0; page != 0u && i < 4u; i++) btn(HB_BTN_EDIT);
        quiet(); adv(SR * 4u); CHECK(nvoices() == 0, "random knobs and switching: every voice ends");
        kit_defaults(); sel = 0;
    }

    printf("a V06 or V07 save\n");
    {
        store2_t o; uint32_t ok = 1;
        memset(&o, 0, sizeof o); o.magic = STORE_MAGIC; o.version = 2;
        for (k = 0; k < NT; k++) {
            memcpy(&o.p[k], &SY_PRESET[k], sizeof o.p[k]); o.p[k].decay = (uint8_t)(40u + k); o.preset[k] = (uint8_t)k;
            for (i = 0; i < NPAT; i++) { o.pat[i].on[k] = (uint16_t)(i * 256u + k); o.pat[i].acc[k] = (uint16_t)k; }
        }
        o.tempo = 99; o.swing = 58; o.len = 14; o.voices = 5; o.mute = 0x102u; o.cur = 6;
        CHECK(sizeof o == 844u, "the record is 844 bytes, as V07 wrote it (%u)", (unsigned)sizeof o);
        memcpy(bank, &o, sizeof o); bank_n = sizeof o; bank_has = 1; memset(&S, 0xAA, sizeof S);
        hb_module.init(&HOST);
        for (k = 0; k < NT; k++) if (memcmp(&S.p[k], &o.p[k], sizeof o.p[k]) || S.p[k].eng || S.p[k].mtune || S.preset[k] != k) ok = 0;
        CHECK(ok && !memcmp(S.pat, o.pat, sizeof S.pat), "every sound and pattern back, all SY-1");
        CHECK(S.tempo == 99 && S.swing == 58 && S.len == 14 && S.voices == 5 && S.mute == 0x102u && S.cur == 6, "the settings too");
        sel = 2; btn(HB_BTN_HOME); S.p[2].mlevel = 77; btn(HB_BTN_SAVE); memset(&S, 0, sizeof S); hb_module.init(&HOST);
        CHECK(S.p[2].eng == 1 && S.p[2].mlevel == 77 && S.p[1].eng == 0, "SAVE: a SINE track stays one");
    }

    printf("a V05 save\n");                     /* eight tracks: each comes back under its own name, MT new and empty */
    {
        static const uint8_t to[NT1] = {0, 1, 2, 4, 5, 6, 7, 8};
        store1_t o; uint32_t ok = 1;
        memset(&o, 0, sizeof o);
        o.magic = STORE_MAGIC; o.version = 1;
        for (k = 0; k < NT1; k++) {
            o.preset[k] = (uint8_t)k; memcpy(&o.p[k], &SY_PRESET[k], sizeof o.p[k]); o.p[k].decay = (uint8_t)(40u + k);
            for (i = 0; i < NPAT; i++) { o.pat[i].on[k] = (uint16_t)(i * 256u + k + 1u); o.pat[i].acc[k] = (uint16_t)(k + 1u); }
        }
        o.tempo = 133; o.swing = 60; o.len = 12; o.voices = 8; o.mute = 0x84u; o.cur = 3;
        CHECK(sizeof o == 752u && sizeof o != sizeof(store_t), "V05's record is 752 bytes (%u)", (unsigned)sizeof o);
        memcpy(bank, &o, sizeof o); bank_n = sizeof o; bank_has = 1;
        hb_module.init(&HOST);
        for (k = 0; k < NT1; k++) {
            if (S.preset[to[k]] != k || memcmp(&S.p[to[k]], &o.p[k], sizeof(patch_old_t)) || S.p[to[k]].eng) ok = 0;
            for (i = 0; i < NPAT; i++) if (S.pat[i].on[to[k]] != o.pat[i].on[k] || S.pat[i].acc[to[k]] != o.pat[i].acc[k]) ok = 0;
        }
        CHECK(ok, "all eight sounds and all 16 patterns are back, each on its own track");
        for (i = 0, ok = 1; i < NPAT; i++) if (S.pat[i].on[T_MT] || S.pat[i].acc[T_MT]) ok = 0;
        CHECK(ok && S.preset[T_MT] == TPRESET[T_MT], "MT: MID TOM, no steps");
        CHECK(S.tempo == 133 && S.swing == 60 && S.len == 12 && S.cur == 3 && S.voices == NT, "the settings too, VOICES at all of them");
        CHECK(S.mute == 0x104u, "LT and ZAP still muted (%x)", S.mute);
        btn(HB_BTN_SAVE); S.tempo = 50; hb_module.init(&HOST);
        CHECK(bank_n == sizeof(store_t) && S.tempo == 133, "SAVE: kept in the new form from here on");
    }

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
