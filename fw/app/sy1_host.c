/* SPDX-License-Identifier: GPL-3.0-only */
/* SY1 as the FM-1's own firmware, on M-VAVE's fm1_open SDK. The host is COWBELL's (fm1-cowbell), its sample
 * bank and upload taken out.
 *
 * sy1/sy1.c is the instrument (fm1-dock's module interface, hb_module.h). This file is the host it expects:
 * screen, LEDs, the patch store, MIDI, built on the SDK, and the SDK's application hooks (groove_*: the SDK's
 * control task calls them) in place of M-VAVE's groovebox UI:
 *   groove_screen_control()  the control loop: the panel into ui() events, MIDI into midi(), draw()
 *   sy1_block()              the audio interrupt (board/audio.c): render() into the 64-frame block
 *
 * The user partition of the flash (fm1_flash_*: 536,576 bytes):
 *   0x0000  the patch store, slot A (2 sectors)        0x2000  slot B: saves alternate, the newer valid one loads
 *   0x4000  the settings record (settings_log.h)
 * MIDI note ons on channels 1 and 2 go straight to the instrument from the MIDI task, each placed one audio block
 * after it arrived (cb_midi_fast: COWBELL V06's timing). */
#include <stdint.h>
#include <string.h>
#include "fm1.h"
#include "fm1_device.h"
#include "fm1_engine_control.h"
#include "instrument.h"
#include "fm_patch.h"
#include "hb_module.h"
#include "clock_source.h"
#include "fm1_audio.h"                          /* FM1_DMA_FRAMES: the audio interrupt's block */
typedef struct {                                /* fm1-dock's font format (tools/gen_font.py): proportional */
    uint8_t h, pad, first, last;
    const uint8_t *adv, *bw;
    const uint16_t *off;
    const uint8_t *data;
} felucca_font_t;
#include "felucca_font.h"

#define STORE_AT   0x0000u                      /* two slots of 0x2000 */
#define STORE_SLOT 0x2000u
#define SECTOR     FM1_FLASH_SECTOR_BYTES

extern const hb_module_t hb_module;            /* sy1/sy1.c */

/* ================================================================ small helpers */

static uint32_t crc32_upd(uint32_t crc, const uint8_t *p, uint32_t n)
{
    uint32_t k;
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (k = 0; k < 8u; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}
static uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

/* the flash, from the control task: BUSY is retried for a while */
static int fl_read(uint32_t at, void *p, uint32_t n)
{
    int r, k;
    for (k = 0; k < 200; k++) { if ((r = fm1_flash_read(at, p, n)) != FM1_FLASH_BUSY) return r; fm1_device_delay(1); }
    return FM1_FLASH_BUSY;
}
static int fl_write(uint32_t at, const void *p, uint32_t n)
{
    int r, k;
    for (k = 0; k < 200; k++) { if ((r = fm1_flash_write(at, p, n)) != FM1_FLASH_BUSY) return r; fm1_device_delay(1); }
    return FM1_FLASH_BUSY;
}
static int fl_erase(uint32_t at)
{
    int r, k;
    for (k = 0; k < 200; k++) { if ((r = fm1_flash_erase(at)) != FM1_FLASH_BUSY) return r; fm1_device_delay(1); }
    return FM1_FLASH_BUSY;
}

#include "settings_log.h"

/* ================================================================ the patch store */

#define ST_MAGIC 0x54535953u                    /* "SYST" */
static int st_newest(uint32_t n, uint32_t *slot, uint32_t *gen)
{
    uint32_t k, h[4], best = 0xFFFFFFFFu, bg = 0;
    for (k = 0; k < 2u; k++) {
        if (fl_read(STORE_AT + k * STORE_SLOT, h, sizeof h) || h[0] != ST_MAGIC || (n && h[2] != n) ||
            h[2] > STORE_SLOT - 16u)
            continue;
        if (best == 0xFFFFFFFFu || h[1] > bg) { best = k; bg = h[1]; }
    }
    *slot = best; *gen = bg;
    return best == 0xFFFFFFFFu ? -1 : 0;
}
static int h_bank_load(void *p, uint32_t n)
{
    uint32_t slot, gen, h[4], k;
    for (k = 0; k < 2u; k++) {                  /* the newest valid one; if it is damaged, the other */
        if (st_newest(n, &slot, &gen))
            return -1;
        if (k) slot ^= 1u;
        if (fl_read(STORE_AT + slot * STORE_SLOT, h, sizeof h) || h[0] != ST_MAGIC || h[2] != n)
            continue;
        if (!fl_read(STORE_AT + slot * STORE_SLOT + 16u, p, n) && crc32_upd(0, p, n) == h[3])
            return 0;
    }
    return -1;
}
static int h_bank_save(const void *p, uint32_t n)
{
    uint32_t slot, gen = 0, h[4], at, s;
    if (n > STORE_SLOT - 16u)
        return -1;
    slot = st_newest(n, &slot, &gen) ? 0u : slot ^ 1u;   /* the older slot: the newer stays good */
    at = STORE_AT + slot * STORE_SLOT;
    for (s = 0; s < STORE_SLOT; s += SECTOR)
        if (fl_erase(at + s)) return -2;
    h[0] = ST_MAGIC; h[1] = gen + 1u; h[2] = n; h[3] = crc32_upd(0, p, n);
    if (fl_write(at + 16u, p, n)) return -3;
    return fl_write(at, h, sizeof h) ? -4 : 0;  /* the header last: a cut save stays invalid */
}

/* ================================================================ the screen */

static void h_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 240) w = 240 - x;
    if (y + h > 240) h = 240 - y;
    if (w > 0 && h > 0)
        fm1_screen_fill((unsigned)x, (unsigned)y, (unsigned)w, (unsigned)h, c);
}
/* the module hands its pixels high byte first (fm1-dock's panel order): back to native, in place */
static void h_blit(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *px)
{
    uint16_t *q = (uint16_t *)px;
    uint32_t i, n = (uint32_t)(w * h);
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 240 || y + h > 240)
        return;
    for (i = 0; i < n; i++) q[i] = (uint16_t)(q[i] >> 8 | q[i] << 8);
    fm1_screen_blit((unsigned)x, (unsigned)y, (unsigned)w, (unsigned)h, q, n);
}

/* a small canvas for text on a ground (fm1-dock's gfx.c, native pixel order) */
#define CV_MAX (240u * 32u)
static uint16_t cv_px[CV_MAX];
static uint32_t cv_w, cv_h;
static void h_cv_begin(int32_t w, int32_t h, uint16_t bg)
{
    uint32_t i;
    if (w < 1) w = 1;
    if (w > 240) w = 240;
    if (h < 1) h = 1;
    if ((uint32_t)(w * h) > CV_MAX) h = (int32_t)(CV_MAX / (uint32_t)w);
    cv_w = (uint32_t)w; cv_h = (uint32_t)h;
    for (i = 0; i < cv_w * cv_h; i++) cv_px[i] = bg;
}
static void cv_pset(int32_t x, int32_t y, uint16_t c)
{
    if ((uint32_t)x < cv_w && (uint32_t)y < cv_h) cv_px[(uint32_t)y * cv_w + (uint32_t)x] = c;
}
static void h_cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t i, j;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++) cv_pset(i, j, c);
}
static void h_cv_pixel(int32_t x, int32_t y, uint16_t c) { cv_pset(x, y, c); }
static uint32_t glyph(const felucca_font_t *f, uint32_t ch)
{
    if (ch >= 'a' && ch <= 'z' && f->last < 'a') ch -= 32u;
    if (ch < f->first || ch > f->last) ch = '?';
    return ch - f->first;
}
static void h_cv_text(int32_t x, int32_t y, uint32_t big, const char *s, uint16_t c)
{
    const felucca_font_t *f = big ? &FONT_L : &FONT_S;
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s), gx, gy, w = f->bw[gi], bpr = (w + 7u) / 8u;
        const uint8_t *gd = f->data + f->off[gi];
        for (gy = 0; gy < f->h; gy++)
            for (gx = 0; gx < w; gx++)
                if (gd[gy * bpr + gx / 8u] >> (7u - (gx & 7u)) & 1u)
                    cv_pset(x - f->pad + (int32_t)gx, y + (int32_t)gy, c);
        x += f->adv[gi];
    }
}
static int32_t h_text_w(uint32_t big, const char *s)
{
    const felucca_font_t *f = big ? &FONT_L : &FONT_S;
    int32_t w = 0;
    for (; *s; s++) w += f->adv[glyph(f, (uint8_t)*s)];
    return w;
}
static void h_cv_blit(int32_t x, int32_t y)
{
    if (x >= 0 && y >= 0 && x + (int32_t)cv_w <= 240 && y + (int32_t)cv_h <= 240)
        fm1_screen_blit((unsigned)x, (unsigned)y, cv_w, cv_h, cv_px, cv_w * cv_h);
}
static void h_text(int32_t x, int32_t y, int32_t w, uint32_t big, const char *s, uint16_t fg, uint32_t center)
{
    int32_t tw = h_text_w(big, s);
    h_cv_begin(w, big ? 32 : 16, 0);
    h_cv_text(center && tw < w ? (w - tw) / 2 : 0, 0, big, s, fg);
    h_cv_blit(x, y);
}

/* ================================================================ LEDs: 0 off, anything else on (as fm1-dock) */

static uint8_t led_want[41], led_is[41];
static void h_led(uint32_t id, uint32_t on) { if (id < 41u) led_want[id] = (uint8_t)(on != 0); }
static void leds_update(uint32_t now)
{
    uint32_t i;
    (void)now;
    for (i = 0; i < 41u; i++) {
        uint8_t v = led_want[i];
        if (v != led_is[i]) { led_is[i] = v; fm1_led_set(i, v); }
    }
}

/* ================================================================ the rest of the host */

static uint32_t ev_ticks, in_midi;

/* ---- the audio blocks' times, for MIDI notes in (cb_midi_fast). TIMER4 (board/device.c): free-running, read
 * straight from its register (safe in the audio interrupt, which runs during Flash writes); its rate is measured
 * here against the blocks, not assumed */
#define T4_COUNT (*(volatile uint32_t *)0x10804U)
volatile uint32_t cb_frame;                     /* hb_module.h: the frame the block being rendered starts at */
static volatile uint32_t ab_n, ab_t;            /* the latest block: its number (cb_frame / FM1_DMA_FRAMES) and
                                                 * start tick */
static volatile uint32_t ab_tpb;                /* TIMER4 ticks a block, measured over 256 blocks; 0: not yet */
static uint32_t ab_rn, ab_rt;                   /* the measure's start */
static volatile uint32_t mn_fast;               /* MIDI notes that took this path */
static uint8_t state;                           /* 0 starting, 2 playing */
static FM1_AUDIO_CODE void block_time(void)
{
    uint32_t t = T4_COUNT, n = ab_n + 1u, tpb = ab_tpb;
    if (tpb && t - ab_t > tpb + (tpb >> 2)) { ab_rn = n; ab_rt = t; }   /* a gap (muted): measure afresh */
    else if (n - ab_rn == 256u) { ab_tpb = (t - ab_rt) >> 8; ab_rn = n; ab_rt = t; }
    ab_t = t;
    __asm__ volatile("" ::: "memory");
    ab_n = n;
    cb_frame = n * FM1_DMA_FRAMES;
}
/* the frame a note arriving now starts at: as far into the next block as it came into this one, so every note
 * is one block (64 frames: 1.45 ms) late, the same for all. Without a measure, or with the audio stopped: the
 * next block */
static uint32_t note_due(void)
{
    uint32_t n, t, tpb = ab_tpb, e;
    do { n = ab_n; t = ab_t; __asm__ volatile("" ::: "memory"); } while (n != ab_n);
    e = T4_COUNT - t;
    if (!tpb || e >= tpb + (tpb >> 3)) return (n + 1u) * FM1_DMA_FRAMES;
    if (e >= tpb) e = tpb - 1u;
    return (n + 1u) * FM1_DMA_FRAMES + (uint32_t)((uint64_t)e * FM1_DMA_FRAMES / tpb);
}

static uint32_t h_ms(void) { return fm1_millis(); }
static uint32_t h_ticks(void) { return in_midi ? ev_ticks : fm1_device_ticks(); }   /* a MIDI byte's arrival */
static void h_log(const char *s) { (void)s; }
static void h_log_u32(const char *s, uint32_t v) { (void)s; (void)v; }
static uint32_t rnd = 0x1234567u;
static uint32_t h_rand(void) { rnd = rnd * 1664525u + 1013904223u; return rnd; }
static int h_load(void *p, uint32_t n) { return settings_load(p, n); }
static void h_save(const void *p, uint32_t n) { (void)settings_save(p, n); }
static void h_midi_send(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint8_t m[3] = {(uint8_t)st, (uint8_t)(d1 & 127u), (uint8_t)(d2 & 127u)};
    uint32_t k = st & 0xF0u, n = st >= 0xF8u ? 1u : (k == 0xC0u || k == 0xD0u) ? 2u : 3u;
    (void)fm1_midi_send(m, n);
}
static uint32_t h_master(void) { return 4096u; }

static const hb_host_t HOST = {
    .abi = HB_ABI, .size = sizeof(hb_host_t),
    .ms = h_ms, .ticks = h_ticks, .log = h_log, .log_u32 = h_log_u32,
    .fill = h_fill, .text = h_text,
    .cv_begin = h_cv_begin, .cv_rect = h_cv_rect, .cv_pixel = h_cv_pixel, .cv_text = h_cv_text, .cv_blit = h_cv_blit,
    .led = h_led, .rand = h_rand, .load = h_load, .save = h_save, .midi_send = h_midi_send, .master = h_master,
    .blit = h_blit, .text_w = h_text_w, .bank_load = h_bank_load, .bank_save = h_bank_save,
};

/* ================================================================ MIDI in: routing task -> control task */

/* Bluetooth: on at power-on (the SDK's own default: MIDI and audio); the module's setting says otherwise. The SDK
 * may be busy, so bt_poll() asks again until it takes it; what comes in over Bluetooth is dropped at once */
static volatile uint8_t bt_want = 1;
static uint8_t bt_is = 1;
void cb_bluetooth(unsigned on) { bt_want = on != 0; }
static void bt_poll(void)
{
    uint8_t want = bt_want;
    if (want != bt_is && !fm1_bluetooth_configure(want ? FM1_BT_AUDIO | FM1_BT_MIDI : 0)) bt_is = want;
}

#define MQ 64u
static struct { uint32_t t; uint8_t m[3], n; } mq[MQ];
static volatile uint32_t mq_w, mq_r;
static clock_src_t clk_src = {0, CLOCK_NONE, {0, 0, 0}};
static volatile uint32_t f8_in[3], last_note;     /* for the CLOCK answer: what came in, before any filter */
void fm1_app_midi_received(unsigned source, const uint8_t *m, size_t n)
{
    uint32_t w = mq_w, i;
    if (source == FM1_MIDI_BLE && !bt_want) return;
    if (m && n == 1u && m[0] == 0xF8u && source < 3u) f8_in[source]++;
    if (m && n == 3u && (m[0] & 0xF0u) == 0x90u && m[2]) {
        last_note = source << 8 | m[0];
        if (state == 2u && cb_midi_fast(m[0], m[1], m[2], note_due())) { mn_fast++; return; }
    }
    if (!m || !n || n > 3u || !clock_accept(&clk_src, source, m[0], fm1_millis())) return;
    /* the clock, Start, Continue, Stop of the source followed: into the sequencer now, with the frame a step on
     * this clock starts at (one block after it came, as a note's), not after the control loop's wait */
    if (state == 2u && n == 1u && cb_clock_fast(m[0], T4_COUNT, note_due())) return;
    if (w - mq_r >= MQ) return;
    mq[w % MQ].t = T4_COUNT;                    /* TIMER4: 24 MHz (the CLOCK report's audio block confirms it); the
                                                 * system's ms would put each clock up to 1 ms out */
    for (i = 0; i < 3u; i++) mq[w % MQ].m[i] = i < n ? m[i] : 0;
    mq[w % MQ].n = (uint8_t)n;
    __asm__ volatile("" ::: "memory");
    mq_w = w + 1u;
    /* no fm1_control_request(): the control task takes these at its own turn, as the stock firmware's do (V05
     * woke it for every message: a load stock never has) */
}

/* SysEx: nothing to take (SY1 has no upload) */
void fm1_app_sysex(const uint8_t *m, size_t n) { (void)m; (void)n; }

/* ================================================================ the SDK's application hooks */

static uint32_t prev_keys, prev_buttons;
volatile uint32_t cb_dbg[8];
#ifdef CB_DEBUG
#define MARK(k) fm1_screen_fill(6u * (k), 204, 5, 8, 0x07E0u)
#else
#define MARK(k) ((void)0)
#endif                    /* debugging: control calls, keys, buttons, blocks, state */

void groove_screen_init(void)
{
    fm1_controls_init();                        /* the panel scan (board/panel.c) and the screen: the app starts them */
    fm1_screen_init();
    state = 0;
}

void groove_screen_control(void)
{
    struct fm1_controls c;
    uint32_t now = fm1_millis(), k, ch;
    fm1_controls_read(&c);
    cb_dbg[0]++; cb_dbg[1] |= c.keys; cb_dbg[2] |= c.buttons; cb_dbg[4] = state; cb_dbg[5] += (uint32_t)(c.encoders[0] != 0);
    (void)groove_master_update(c.knob);         /* MASTER: the output level the mixer applies */

    bt_poll();
    if (state == 0u) {                          /* the first pass: the instrument */
        hb_module.init(&HOST);
        state = 2;
        hb_module.draw(1);
    }
    if (state != 2u) {
        mq_r = mq_w;                            /* nothing to play yet */
        prev_keys = c.keys; prev_buttons = c.buttons;
        return;
    }

    MARK(3);
    ch = c.buttons ^ prev_buttons;              /* the panel, as events (fm1-dock's ids are the SDK's) */
    for (k = 0; k < 14u; k++)
        if (ch >> k & 1u)
            hb_module.ui((c.buttons >> k & 1u ? HB_EV_BTN_DOWN : HB_EV_BTN_UP) | k, 0);
    ch = c.keys ^ prev_keys;
    for (k = 0; k < 27u; k++)
        if (ch >> k & 1u)
            hb_module.ui((c.keys >> k & 1u ? HB_EV_KEY_DOWN : HB_EV_KEY_UP) | k, 0);
    for (k = 0; k < 7u; k++)
        if (c.encoders[k])
            hb_module.ui(HB_EV_ENC | k, c.encoders[k]);
    prev_keys = c.keys; prev_buttons = c.buttons;

    while (mq_r != mq_w) {                      /* MIDI in, with each byte's arrival time */
        uint32_t i = mq_r % MQ;
        ev_ticks = mq[i].t; in_midi = 1;
        hb_module.midi(mq[i].m[0], mq[i].m[1], mq[i].m[2]);
        in_midi = 0;
        mq_r++;
    }
    MARK(4);
    hb_module.draw(0);
    MARK(5);
    leds_update(now);
    MARK(6);
#ifdef CB_DEBUG
    {   /* the counters, bottom left: control calls, keys / buttons seen, audio blocks */
        static uint32_t last;
        if (now - last > 300u) {
            char t[40]; uint32_t i, v[4] = {cb_dbg[0], cb_dbg[1], cb_dbg[2], cb_dbg[3]}; char *q = t;
            last = now;
            for (i = 0; i < 4u; i++) { int sh; *q++ = "CKBA"[i]; for (sh = 20; sh >= 0; sh -= 4) *q++ = "0123456789ABCDEF"[v[i] >> sh & 15u]; *q++ = ' '; }
            *q = 0;
            h_cv_begin(240, 16, 0); h_cv_text(0, 0, 0, t, 0xFFFFu); h_cv_blit(0, 222);
        }
    }
#endif
}

/* the audio interrupt (board/audio.c): one FM1_DMA_FRAMES block, signed Q23 */
static int32_t blk[FM1_DMA_WORDS];
FM1_AUDIO_CODE int sy1_block(int32_t *out)
{
    uint32_t i;
    cb_dbg[3]++;
    block_time();
    for (i = 0; i < FM1_DMA_WORDS; i++) { blk[i] = 0; __asm__ volatile("" ::: "memory"); }
    if (state == 2u)
        hb_module.render(blk, FM1_DMA_FRAMES);
    for (i = 0; i < FM1_DMA_WORDS; i++) out[i] = blk[i] * 256;   /* Q15 -> Q23 */
    return 0;
}

/* the groovebox's hooks: SY1 has none of its projects, sample slots, DX7 voices or tracks */
static struct groove_project scratch;
void groove_project_init(void) {}
void groove_project_poll(void) {}
struct groove_project *groove_project_scratch(void) { return &scratch; }
void groove_project_metadata(const struct groove_project *p) { (void)p; }
void groove_project_name(char name[13]) { memcpy(name, "SY1         ", 13); }
void groove_samples_init(void) {}
void groove_samples_poll(void) {}
void groove_transfer_init(void) {}
void groove_transfer_poll(void) {}
void groove_fm_library_init(void) {}
FM1_DSP_CODE void groove_fm_program(uint8_t p[156], unsigned program)
{
    unsigned i;
    (void)program;
    for (i = 0; i < 156u; i++) { p[i] = 0; __asm__ volatile("" ::: "memory"); }
}
void groove_midi_init(void) {}
void groove_midi_clock_reset(void) {}
void groove_midi_poll(void) {}
void groove_midi_panic(void) {}
FM1_DSP_CODE unsigned groove_midi_mode(unsigned track) { (void)track; return 0; }
FM1_DSP_CODE void groove_midi_note(unsigned track, unsigned note, unsigned velocity) { (void)track; (void)note; (void)velocity; }
FM1_DSP_CODE void groove_midi_track_reset(unsigned track) { (void)track; }
FM1_DSP_CODE void groove_midi_transport(unsigned owner, uint8_t status) { (void)owner; (void)status; }
FM1_DSP_CODE void groove_midi_clock(unsigned owner, unsigned tempo) { (void)owner; (void)tempo; }
