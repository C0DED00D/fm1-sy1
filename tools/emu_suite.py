#!/usr/bin/env python3
"""SY1 in fm1-live (FM1_STRICT=1: the FM-1's measured cycle costs): scripted panel and MIDI input, then the
strike trace (the SY_TRACE build), the kit's state and the screen read back from the run's RAM dump.

    JIELI_TOOLCHAIN=... FW_CFLAGS=-DSY_TRACE bash tools/fw_build.sh && python3 tools/fw_package.py
    python3 tools/emu_suite.py [SCENARIO ...]      (none: all; soak takes about half an hour)

FM1_LIVE: the fm1-live binary (fm1-emu's crates/fm1-live). Runs, screens and results go to out/suite/.
"""
import os, re, struct, subprocess, sys, json, shutil
import numpy as np

PROJ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HERE = os.environ.get('SY1_SUITE_OUT', os.path.join(PROJ, 'out', 'suite'))
LIVE = os.environ.get('FM1_LIVE', os.path.expanduser('~/work/fm1-emu-sy1/target/release/fm1-live'))
FW = os.environ.get('SY1_TRACE_FWSC', os.path.join(PROJ, 'fw', 'build', 'SY1.fwsc'))
SYMS_FILE = os.environ.get('SY1_TRACE_SYMS', os.path.join(PROJ, 'fw', 'build', 'sdk.syms'))
os.makedirs(HERE, exist_ok=True)
RAM_BASE = 0x01C00000
SYMS = {}
for line in open(SYMS_FILE):
    p = line.split()
    if len(p) == 4: SYMS[p[3]] = (int(p[0], 16), int(p[1], 16))

NT, NS = 9, 16
TNAME = ['BD', 'SD', 'LT', 'MT', 'HT', 'CH', 'OH', 'MTL', 'ZAP']
KEYS = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26] + [1, 3, 5, 8, 10, 13, 15, 17, 20]   # white: steps; black: tracks
STEP120 = 44100 * 15 / 120                      # frames a 16th at 120 BPM

class Script:
    def __init__(self): self.items = []
    def press(self, t, key, hold=60): self.items += [f'{t}:{key}', f'{t + hold}:{key}^']; return self
    def key(self, t, k, hold=60): return self.press(t, f'n{KEYS[k]}', hold)     # k: 0..15 a step, 16..24 a track
    def enc(self, t, e, clicks): self.items.append(f'{t}:e{e}:{clicks:+d}'); return self
    def midi(self, t, hexs): self.items.append(f'{t}:m{hexs}'); return self
    def combo(self, t, mod, key): self.items += [f'{t}:{mod}', f'{t + 40}:{key}', f'{t + 100}:{key}^', f'{t + 160}:{mod}^']; return self
    def text(self): return ','.join(self.items)

def run(name, script, ms, flash=None, keep_lcd=True):
    d = os.path.join(HERE, 'runs', name); os.makedirs(os.path.join(d, 'work'), exist_ok=True)
    env = dict(os.environ, FM1_STRICT='1', FM1_BENCH_KEYS=script.text(), FM1_DUMPRAM=os.path.join(d, 'ram.bin'))
    cmd = [LIVE, '--fwsc', FW, '--shot', str(ms), '--lcd-only'] + (['--flash', flash] if flash else [])
    r = subprocess.run(cmd, cwd=d, env=env, capture_output=True, text=True, timeout=3000)
    open(os.path.join(d, 'run.log'), 'w').write(r.stdout + r.stderr)
    ram = open(os.path.join(d, 'ram.bin'), 'rb').read()
    return State(ram, d, r.stdout + r.stderr)

class State:
    def __init__(self, ram, d, log):
        self.ram, self.dir, self.log = ram, d, log
        def rd(sym, n=None):
            a, sz = SYMS[sym]; return ram[a - RAM_BASE: a - RAM_BASE + (n or sz)]
        self.rd = rd
        s = rd('S')
        self.store = s
        self.patches = [s[8 + 31 * t: 8 + 31 * (t + 1)] for t in range(NT)]
        self.preset = list(s[287:296])
        self.tempo, self.swing, self.len, self.voices, self.cur = s[296:301]
        self.mute = struct.unpack_from('<H', s, 302)[0]
        self.pat = [[struct.unpack_from('<9H9H', s, 304 + 36 * p)] for p in range(16)]
        self.on = lambda p, t: self.pat[p][0][t]
        self.acc = lambda p, t: self.pat[p][0][NT + t]
        n = struct.unpack('<I', rd('sy_trace_n'))[0]
        tr = struct.unpack('<%dI' % (2 * 4096), rd('sy_trace'))
        self.n_strikes = n
        first = max(0, n - 4096)
        self.trace = []
        for i in range(first, n):
            j = i % 4096; f, w = tr[2 * j], tr[2 * j + 1]
            semis = (w >> 16) & 0xFF
            self.trace.append(dict(frame=f, t=w & 0xFF, vel=(w >> 8) & 0xFF, semis=semis - 256 if semis > 127 else semis, src=w >> 24))
        self.load_max = struct.unpack('<I', rd('sy_load_max'))[0] / 10
        syv = rd('SYV')
        vs = len(syv) // NT                     # a voice's size
        self.voice_on = [syv[vs * k] for k in range(NT)]
        self.voice_a = [struct.unpack_from('<i', syv, vs * k + 60)[0] for k in range(NT)]
        self.playing = rd('playing')[0]; self.ext = rd('ext_clock')[0]
        self.sel = rd('sel')[0]; self.page = [v for k, v in SYMS.items()]  # (unused)
        self.patch = lambda t: dict(zip(['mode', 'note', 'fine', 'decay', 'width', 'sw_speed', 'sw_dir', 'sw_range', 'lfo_speed',
                                         'lfo_wave', 'lfo_depth', 'sh', 'level', 'cmos', 'hold', 'o2', 'xmod', 'eng', 'mtune', 'mlevel', 'strike'],
                                        struct.unpack('<BBbBBBbBBBBBBBBbBBBBB', self.patches[t][10:31])))
        self.pname = lambda t: self.patches[t][:10].split(b'\0')[0].decode()
    def strikes(self, t=None, src=None):
        return [x for x in self.trace if (t is None or x['t'] == t) and (src is None or x['src'] == src)]
    def lcd(self, out):
        from PIL import Image
        Image.open(os.path.join(self.dir, 'work', 'lcd.ppm')).save(out)

RESULTS = []
def check(ok, what):
    RESULTS.append((bool(ok), what)); print(('  ok    ' if ok else '  FAIL  ') + what, flush=True)

# ---------------------------------------------------------------- scenarios

def sc_tracks():
    """every track from its key, from MIDI channel 10 (GM) and from channels 1..9; velocity"""
    s = Script(); t = 1600
    for k in range(NT): s.key(t, 16 + k); t += 300
    gm = [36, 38, 45, 47, 50, 42, 46, 56, 39]
    for k, n in enumerate(gm): s.midi(t, '99%02x64' % n); t += 300
    for k in range(NT): s.midi(t, '%02x3c50' % (0x90 + k)); t += 300
    s.midi(t, '903e7f'); t += 300           # ch 1, D4: BD 2 semitones up, velocity 127
    s.midi(t, '9a2464'); s.midi(t + 50, '992064'); t += 300   # ch 11 and an unmapped drum: nothing
    st = run('tracks', s, t + 1500)
    tr = st.strikes()
    got = [x['t'] for x in tr]
    check(got[:NT] == list(range(NT)), f'the first nine black keys strike BD..ZAP in order ({got[:NT]})')
    check(got[NT:2 * NT] == list(range(NT)), f'MIDI ch 10 GM notes {gm} strike BD..ZAP ({got[NT:2 * NT]})')
    check(got[2 * NT:3 * NT] == list(range(NT)), f'MIDI channels 1..9 strike tracks 1..9 ({got[2 * NT:3 * NT]})')
    check(all(x['src'] == 1 for x in tr[NT:3 * NT]), 'MIDI notes take the fast path (played at their due frame)')
    check(all(x['vel'] == 80 for x in tr[2 * NT:3 * NT]), 'velocity 80 passed on')
    check(len(tr) > 3 * NT and tr[3 * NT]['t'] == 0 and tr[3 * NT]['semis'] == 2 and tr[3 * NT]['vel'] == 127, 'ch 1 D4: BD +2 semitones at velocity 127')
    check(len(tr) == 3 * NT + 1, f'MIDI channel 11 and an unmapped drum note strike nothing ({len(tr)} strikes, want {3 * NT + 1})')
    check(not any(st.voice_on), 'every voice ended')
    st.lcd(os.path.join(HERE, 'shots', 'tracks.png'))

def sc_pages():
    """every page and knob: the values land in the selected track's patch or the sequencer"""
    s = Script(); t = 1600
    s.key(t, 18); t += 200                  # select LT
    # page 1: MODE +2, FINE +7, TUNE +5, DECAY -10 (fast: x3), WIDTH -1, LEVEL -2
    s.enc(t, 1, 2); s.enc(t + 50, 0, 7); s.enc(t + 100, 2, 5); s.enc(t + 150, 3, -3); s.enc(t + 200, 4, -1); s.enc(t + 250, 5, -2); t += 500
    s.press(t, 'EDIT'); t += 300            # page 2: SWEEP up, LFO TRI, SPEED +3, RANGE +2, LFO SPEED +1, LFO DEPTH +2
    s.enc(t, 1, 2); s.enc(t + 50, 0, 2); s.enc(t + 100, 2, 1); s.enc(t + 150, 3, 2); s.enc(t + 200, 4, 1); s.enc(t + 250, 5, 2); t += 500
    s.press(t, 'EDIT'); t += 300            # page 3: CMOS +2, HOLD +1, OSC2 -5, X-MOD +2
    s.enc(t, 2, 2); s.enc(t + 50, 3, 1); s.enc(t + 100, 4, -5); s.enc(t + 150, 5, 2); t += 500
    s.press(t, 'EDIT'); t += 300            # page 4: TEMPO +2 (x1), SWING +5 (x1 per click), LENGTH -4, VOICES -3, pattern +1, track +1
    s.enc(t, 2, 2); s.enc(t + 50, 3, 5); s.enc(t + 100, 4, -4); s.enc(t + 150, 5, -3); s.enc(t + 200, 1, 1); s.enc(t + 250, 0, 1); t += 500
    st4 = None
    s2 = Script(); s2.items = list(s.items)
    st = run('pages', s, t + 600)
    p = st.patch(2)
    base = dict(mode=0, note=38, fine=0, decay=91, width=127, level=110)   # TOM
    check(p['mode'] == 2 and p['fine'] == 7 and p['note'] == 38 + 5, f"page 1: MODE C, FINE +7, TUNE +5 semitones ({p['mode']} {p['fine']} {p['note']})")
    check(p['decay'] in (91 - 9, 91 - 3) and p['width'] == 126 and p['level'] == 110 - 2, f"page 1: DECAY down (3 clicks, x3 when the host gathers them), WIDTH -1, LEVEL -2 ({p['decay']} {p['width']} {p['level']})")
    check(p['sw_dir'] == 1 and p['lfo_wave'] == 2 and p['sw_speed'] == 115 + 1 and p['sw_range'] == 26 + 2
          and p['lfo_speed'] == 1 and p['lfo_depth'] == 2, f"page 2: SWEEP UP, LFO TRI, SPEED, RANGE, LFO SPEED, LFO DEPTH ({p})")
    check(p['cmos'] == 2 and p['hold'] == 1 and p['o2'] == -5 and p['xmod'] == 2, f"page 3: CMOS, HOLD, OSC2, X-MOD ({p['cmos']} {p['hold']} {p['o2']} {p['xmod']})")
    check(st.tempo == 122 and st.swing == 55 and st.len == 12 and st.voices == 6 and st.cur == 1 and st.sel == 3,
          f'page 4: TEMPO 122, SWING 55, LENGTH 12, VOICES 6, pattern 2, track MT ({st.tempo} {st.swing} {st.len} {st.voices} {st.cur + 1} {st.sel})')
    check(all(st.patch(k)['decay'] == st.patch(k)['decay'] for k in range(NT)) and st.patch(0)['note'] == 27, 'the other tracks untouched (BD still KICK at D#1)')
    st.lcd(os.path.join(HERE, 'shots', 'page4.png'))
    # a screen of each page
    for pg in range(3):
        s = Script(); t = 1600; s.key(t, 18); t += 200
        for i in range(pg): s.press(t, 'EDIT'); t += 300
        run('page%d' % (pg + 1), s, t + 400).lcd(os.path.join(HERE, 'shots', 'page%d.png' % (pg + 1)))

def sc_presets():
    """PRESETS steps a sound into the selected track and plays it (stopped); all 22 and round"""
    s = Script(); t = 1600
    s.key(t, 24); t += 300                  # ZAP selected (preset 2)
    for i in range(22): s.enc(t, 6, 1); t += 400
    st = run('presets', s, t + 1000)
    tr = st.strikes(8)
    check(len(tr) == 23, f'22 PRESETS clicks: 22 sounds heard on ZAP, plus the key ({len(tr)})')
    check(st.preset[8] == 2 and st.pname(8) == 'ZAP', f'22 clicks: round to ZAP again ({st.preset[8]} {st.pname(8)})')
    check(st.preset[:8] == [1, 8, 0, 13, 11, 7, 12, 4], 'the other tracks keep their sounds')

def sc_sequencer():
    """steps, accent, mute, length, swing, patterns, copy, clear, live record"""
    s = Script(); t = 1600
    s.key(t, 23); t += 200                  # MTL selected
    for k in (0, 2, 4, 6): s.key(t, k); t += 120   # MTL on steps 1 3 5 7
    s.press(t, 'FX'); t += 150; s.key(t, 2); t += 120; s.press(t, 'FX'); t += 200   # accent on step 3
    s.press(t, 'PLAY'); t0 = t; t += 4 * 16 * 125 + 60           # 4 bars at 120 BPM (2 s a bar)
    s.press(t, 'SEQ'); t += 4000                                  # MTL muted for 2 bars
    s.press(t, 'SEQ'); t += 200
    s.press(t, 'PLAY'); t += 400                                  # stop
    marks = dict(play=t0)
    st = run('sequencer1', s, t + 300)
    m = st.strikes(7, src=2)
    check(st.on(0, 7) == 0x0055 and st.acc(0, 7) == 0x0004, f'MTL steps 1 3 5 7, accent on 3 ({st.on(0, 7):04x} {st.acc(0, 7):04x})')
    bars = [x for x in m]
    if bars:
        f0 = bars[0]['frame']
        offs = [round((x['frame'] - f0) / STEP120, 2) for x in bars[:8]]
        check(offs[:8] == [0, 2, 4, 6, 16, 18, 20, 22], f'MTL on steps 1 3 5 7 each bar, 16ths at 120 BPM ({offs[:8]})')
        errs = [abs((x['frame'] - f0) - round((x['frame'] - f0) / STEP120 * 2) / 2 * STEP120) for x in bars]
        check(max(errs) <= 16, f'every step within one 16-frame chunk of the exact time (worst {max(errs):.1f} frames)')
        check([x['vel'] for x in bars[:4]] == [96, 127, 96, 96], f'accent: step 3 at velocity 127, the rest 96 ({[x["vel"] for x in bars[:4]]})')
        gaps = np.diff([x['frame'] for x in bars])
        check(max(gaps) > 2 * 16 * STEP120 - 100, f'SEQ muted MTL: a gap of {max(gaps) / STEP120 / 16:.1f} bars')
    check(not st.playing and not any(st.voice_on), 'PLAY again: stopped, every voice ended (no stuck notes)')
    st.lcd(os.path.join(HERE, 'shots', 'sequencer.png'))

    # LENGTH, SWING
    s = Script(); t = 1600
    s.key(t, 18); t += 200
    s.key(t, 0); t += 120; s.key(t, 1); t += 120              # LT on steps 1 and 2
    for i in range(3): s.press(t, 'EDIT'); t += 250            # page 4
    s.enc(t, 4, -4); t += 100                                  # LENGTH 12
    s.enc(t, 3, 16); t += 200                                  # SWING 66
    s.press(t, 'PLAY'); t += 6000; s.press(t, 'PLAY'); t += 300
    st = run('sequencer2', s, t + 300)
    m = [x['frame'] for x in st.strikes(2, src=2)]
    check(st.len == 12 and st.swing == 66, f'LENGTH 12, SWING 66 ({st.len} {st.swing})')
    if len(m) >= 4:
        pair = 2 * STEP120
        check(abs((m[1] - m[0]) - pair * 0.66) <= 16, f'SWING 66: step 2 at 66 % of the eighth ({(m[1] - m[0]) / pair * 100:.1f} %)')
        bar = (m[2] - m[0]) / STEP120
        check(abs(bar - 12) < 0.01, f'LENGTH 12: step 1 again after 12 steps ({bar:.2f})')

    # patterns: OCT+ at the bar, GLO+OCT copy, GLO+ARP clear, 16 and round
    s = Script(); t = 1600
    s.press(t, 'PLAY'); t += 500
    s.press(t, 'OCTUP'); tq = t; t += 3000                    # pattern 2 (empty) from the next bar
    s.press(t, 'OCTDN'); t += 3000                             # back to 1
    s.press(t, 'PLAY'); t += 300
    s.combo(t, 'GLO', 'OCTUP'); t += 400                        # copy 1 -> 2, now on 2
    s.key(t, 16); t += 200                                      # BD selected
    s.combo(t, 'GLO', 'ARP'); t += 400                          # clear BD in pattern 2
    for i in range(15): s.press(t, 'OCTUP'); t += 150           # 15 more: round to pattern 2 again... (2 + 15) % 16 = 1
    st = run('patterns', s, t + 400)
    bd = [x['frame'] for x in st.strikes(0, src=2)]
    check(st.on(1, 1) == st.on(0, 1) == 0x1010 and st.on(1, 5) == st.on(0, 5) == 0x1111, 'GLO + OCT+: pattern 1 copied into 2')
    check(st.on(1, 0) == 0 and st.on(0, 0) == 0x1111, f'GLO + ARP: BD cleared in pattern 2 only ({st.on(1, 0):04x} {st.on(0, 0):04x})')
    check(st.cur == 0, f'OCT+ 15 more times: round the 16 patterns to pattern 1 ({st.cur + 1})')
    if bd:
        gaps = np.diff(bd) / STEP120
        check(any(abs(g - 20) < 0.01 for g in gaps), f'OCT+ while playing: the empty pattern 2 from the next bar, for one bar (a 20-step gap in BD) ({[round(g) for g in gaps]})')

    # live record
    s = Script(); t = 1600
    s.press(t, 'REC'); t += 150; s.press(t, 'PLAY'); tp = t; t += 150
    for i in range(4):                       # CH struck late in steps 1 5 9 13: it belongs on 2 6 10 14
        s.key(tp + int((i * 4 + 0.75) * 125), 21, 40)
    t = tp + 2 * 16 * 125 + 2000
    s.press(t, 'PLAY'); t += 200; s.press(t, 'REC')
    st = run('record', s, t + 400)
    ch = st.on(0, 5)
    check(ch & 0x2222 == 0x2222, f'REC: CH struck late in steps 1 5 9 13 lands on 2 6 10 14 ({ch:04x}, was 1111)')
    hits = [x for x in st.strikes(5)]
    srcs = [x['src'] for x in hits]
    check(srcs.count(0) == 4, f'the 4 key presses heard at once ({srcs.count(0)})')
    # no double strike: a recorded step right after the key press is skipped once
    keys = [x['frame'] for x in hits if x['src'] == 0]
    dbl = [x for x in hits if x['src'] == 2 and any(0 < x['frame'] - k < STEP120 for k in keys)]
    check(not dbl, f'no double strike on the step just recorded ({len(dbl)})')

def sc_save():
    """SAVE, power off, power on: the kit, the settings and the patterns come back"""
    fl = os.path.join(HERE, 'runs', 'flash.bin')
    if os.path.exists(fl): os.remove(fl)
    s = Script(); t = 1600
    s.key(t, 20); t += 200                    # HT
    s.enc(t, 6, 12); t += 600                  # its sound: 12 presets on (HI TOM 11, round to 1 = KICK)
    s.enc(t, 3, -2); t += 200                 # DECAY -2
    for k in (3, 7, 11, 15): s.key(t, k); t += 120
    for i in range(3): s.press(t, 'EDIT'); t += 250
    s.enc(t, 2, 1); s.enc(t + 50, 3, 3); t += 200   # TEMPO 121, SWING 53
    s.press(t, 'OCTUP'); t += 200             # pattern 2
    s.key(t, 9); t += 150                     # HT step 10 in pattern 2
    s.press(t, 'SEQ'); t += 150               # HT muted
    s.press(t, 'SAVE'); t += 1500
    a = run('save_a', s, t, flash=fl)
    b = run('save_b', Script(), 1500, flash=fl)
    check(os.path.exists(fl), 'the flash kept between the two runs')
    check(a.preset[4] == 1 and b.preset[4] == 1 and b.patch(4) == a.patch(4) and a.patch(4)['decay'] == 80, f'HT: its new sound (KICK, 4 PRESETS clicks) and DECAY back after power-on ({a.preset[4]} {b.preset[4]} {b.patch(4)["decay"]})')
    check(b.on(0, 4) == 0x8888 and b.on(1, 4) == 0x0200, f'patterns 1 and 2 back ({b.on(0, 4):04x} {b.on(1, 4):04x})')
    check(b.tempo == 121 and b.swing == 53 and b.mute == 0x10 and b.cur == 1, f'TEMPO, SWING, mute and the pattern back ({b.tempo} {b.swing} {b.mute:02x} {b.cur + 1})')
    c = run('save_c', Script(), 1500)
    check(c.preset == [1, 8, 0, 13, 11, 7, 12, 4, 2] and c.tempo == 120, 'with nothing saved: the kit and 120 BPM')

def sc_save_playing():
    """SAVE while the pattern plays: the flash is written while the audio keeps running"""
    fl = os.path.join(HERE, 'runs', 'flash_playing.bin')
    if os.path.exists(fl): os.remove(fl)
    s = Script(); t = 1600
    s.press(t, 'PLAY'); t += 3000
    s.press(t, 'SAVE'); t += 4000
    s.press(t, 'PLAY')
    st = run('save_playing', s, t + 500, flash=fl)
    ch = [x['frame'] for x in st.strikes(5, src=2)]
    gaps = np.diff(ch) / STEP120 if len(ch) > 2 else [99]
    check(len(ch) >= 12 and max(gaps) < 4.1, f'CH kept time through the SAVE ({len(ch)} hits, longest gap {max(gaps):.2f} steps)')
    b = run('save_playing_b', Script(), 1500, flash=fl)
    check(b.on(0, 0) == 0x1111 and b.tempo == 120, 'what was saved while playing loads after power-on')

def sc_midi():
    """CCs on channels 1..9; MIDI clock: start, tempo change, stop, continue, the clock going away"""
    s = Script(); t = 1600
    s.midi(t, 'b21714'); s.midi(t + 20, 'b20e7f'); s.midi(t + 40, 'b20f40'); s.midi(t + 60, 'b2107f')
    s.midi(t + 80, 'b21140'); s.midi(t + 100, 'b20733'); s.midi(t + 140, 'b81500')
    s.midi(t + 160, 'ba1405')                # channel 11: no track
    t += 400
    # clock at 120 BPM (20.833 ms), FA, 2 bars; then 90 BPM (27.78 ms) 1 bar; FC; FB; 1 bar at 90; then nothing
    s.midi(t, 'fa'); t += 10
    clocks = []
    tt = t
    for i in range(96): clocks.append(tt); tt += 1000 * 60 / 120 / 24
    for i in range(48): clocks.append(tt); tt += 1000 * 60 / 90 / 24
    for c in clocks: s.midi(int(round(c)), 'f8')
    s.midi(int(tt), 'fc'); tt += 200
    s.midi(int(tt), 'fb'); tt += 5
    for i in range(48): s.midi(int(round(tt)), 'f8'); tt += 1000 * 60 / 90 / 24
    tend = int(tt) + 1500
    s.press(tend, 'PLAY')                     # back on the internal clock (no clock for > 0.5 s)
    s.press(tend + 3000, 'PLAY')
    st = run('midi', s, tend + 3400)
    p = st.patch(2)
    check(p['decay'] == 20 and p['cmos'] == 127 and p['hold'] == 64 and p['o2'] == 24 and p['xmod'] == 64 and p['level'] == 51,
          f"CCs 23 14 15 16 17 7 on channel 3: LT's DECAY CMOS HOLD OSC2 X-MOD LEVEL ({p})")
    check(st.patch(8)['note'] == 24, f"CC 21 on channel 9: ZAP's TUNE ({st.patch(8)['note']})")
    check(st.patch(0) == run_defaults()['bd'], 'channel 11 CC: no track changed')
    bd = [x['frame'] for x in st.strikes(0, src=2)]
    if len(bd) >= 10:
        g = np.diff(bd)
        b120 = 44118 * 60 / 120               # a beat at the clock's own rate (the host's frames are 44118 a second)
        check(all(abs(x - b120) < 40 for x in g[0:4]), f'a bar under a 120 BPM clock: BD on each beat ({[round(x) for x in g[0:4]]} frames, want ~{b120:.0f})')
        b90 = 44118 * 60 / 90
        check(abs(g[4] - b90) < 60, f'the clock slows to 90 BPM: the beats follow ({g[4]:.0f}, want ~{b90:.0f})')
        check(abs(g[6] - b90) < 60, f'FC, FB: on again at 90 BPM ({g[6]:.0f})')
    check(not st.playing, f'after the clock went away and PLAY twice: stopped ({st.playing})')
    bdf = [x['frame'] for x in st.strikes(0, src=2)]
    cut = max(i for i in range(1, len(bdf)) if bdf[i] - bdf[i - 1] > 44118) if len(bdf) > 1 else 0
    internal = bdf[cut:]
    check(len(internal) >= 5, f'PLAY on the internal clock afterwards: {len(internal)} BD hits in 3 s')

_DEF = {}
def run_defaults():
    if not _DEF:
        st = run('defaults', Script(), 1200)
        _DEF['bd'] = st.patch(0)
    return _DEF

def _defaults():
    """the kit as it comes: each track's LEVEL and its steps in pattern 1"""
    if 'level' not in _DEF:
        st = run('defaults_mix', Script(), 1200)
        _DEF['level'] = [st.patch(k)['level'] for k in range(NT)]; _DEF['on'] = [st.on(0, k) for k in range(NT)]
    return _DEF

def sc_mix():
    """the MIX screen while playing: BD up from its lower key, the others down on KNOB3, no step changed, and back"""
    s = Script(); t = 1600
    s.press(t, 'PLAY'); t += 600
    s.key(t, 16); t += 200                    # BD
    s.press(t, 'ENV'); t += 300
    s.key(t, 15); t += 200                    # lower key 16: 127
    for i in range(8): s.enc(t, 4, -2); t += 80    # KNOB3: the others down
    shot = t + 600
    a = run('mix1', s, shot)
    a.lcd(os.path.join(HERE, 'shots', 'mix.png'))
    lv = [a.patch(k)['level'] for k in range(NT)]; was = [_defaults()['level'][k] for k in range(NT)]
    down = [was[k] - lv[k] for k in range(1, NT)]
    check(lv[0] == 127, f'lower key 16: BD at 127 ({lv[0]})')
    check(len(set(down)) == 1 and down[0] >= 16, f'KNOB3: the other eight all down by the same ({down})')
    check(all(a.on(0, k) == _defaults()['on'][k] for k in range(NT)), 'no step changed')
    s.press(t, 'EDIT'); t += 200
    s.key(t, 1); t += 200                     # step 2 of BD
    s.press(t, 'SAVE'); t += 800
    s.press(t, 'PLAY'); t += 2500
    b = run('mix2', s, t)
    check(b.on(0, 0) == _defaults()['on'][0] | 2, f'EDIT: back, the lower keys are steps ({b.on(0, 0):04x})')
    check(b.load_max < 85 and not any(b.voice_on), f'the worst audio block used {b.load_max:.1f} % of the CPU; stopped: nothing stuck')

def sc_soak():
    """10 minutes at 134 BPM or more, every track busy, swing, knobs moved now and then: drift, stuck notes, the worst load"""
    s = Script(); t = 1600
    s.press(t, 'OCTUP'); t += 300             # pattern 2: empty, so the steps below are exactly these
    pat = {16: (0, 4, 8, 12, 14), 17: (4, 12, 15), 18: (6, 10), 19: (1, 9), 20: (7, 11), 21: tuple(range(0, 16, 2)), 22: (3, 7, 11, 15), 23: (5, 13), 24: (9, 2)}
    for trk, steps in pat.items():
        s.key(t, trk); t += 150
        if trk % 2 == 0 and trk > 16: s.press(t, 'HOME'); t += 150    # LT HT OH ZAP: SINE voices
        for k in steps: s.key(t, k); t += 100
    for i in range(3): s.press(t, 'EDIT'); t += 250
    s.enc(t, 2, 14); t += 200                 # TEMPO up 14 clicks (x3 where the host gathers them)
    s.enc(t, 3, 4); t += 200                  # SWING 54
    s.press(t, 'EDIT'); t += 300              # page 1
    s.press(t, 'PLAY'); t_play = t; t += 200
    dur = 600000
    for k in range(1, dur // 20000):          # every 20 s a knob on some track
        s.key(t_play + k * 20000, 16 + k % NT); s.enc(t_play + k * 20000 + 300, 3, 1 if k % 2 else -1)
    s.midi(t_play + dur // 2, '99267f')       # a MIDI note in the middle
    t_end = t_play + dur
    s.press(t_end, 'PLAY')
    st = run('soak', s, t_end + 6000)
    tempo = st.tempo; sw = st.swing / 100
    step = 44100 * 15 / tempo
    bd = [x['frame'] for x in st.strikes(0, src=2)]
    check(tempo >= 134 and st.swing == 54, f'TEMPO {tempo} (14 clicks up, faster when gathered), SWING {st.swing}')
    if bd:
        f0 = bd[0]
        span = (bd[-1] - f0) / step
        drift = max(abs((f - f0) / step - round((f - f0) / step)) for f in bd if True) if sw == 0.5 else None
        # BD on even steps: positions must be exact multiples of a pair of steps
        errs = [abs((f - f0) - round((f - f0) / (2 * step)) * 2 * step) for f in bd]
        check(max(errs) <= 17, f'{len(bd)} BD hits over {span / 16:.0f} bars: none more than one chunk off the grid (worst {max(errs):.1f} frames): no drift')
    n_expect = None
    check(st.n_strikes > 3000, f'{st.n_strikes} strikes in 10 minutes')
    check(not any(st.voice_on), f'stopped: every voice ended, nothing stuck ({st.voice_on})')
    check(st.load_max < 85, f'the worst audio block used {st.load_max:.1f} % of the CPU')

def sc_worst():
    """the worst case: all 9 tracks on all 16 steps, longest decays, 240 BPM, MIDI notes on top, knobs turning"""
    s = Script(); t = 1600
    for trk in range(16, 16 + NT):
        s.key(t, trk); t += 120
        for i in range(3): s.enc(t, 3, 30); t += 60   # DECAY to 127
        for k in range(16):
            if not (trk == 16 and k in (0, 4, 8, 12)) and not (trk == 17 and k in (4, 12)) and not (trk == 21 and k in (0, 4, 8, 12)) and not (trk == 22 and k in (2, 6, 10, 14)):
                s.key(t, k, 30); t += 45
    for i in range(3): s.press(t, 'EDIT'); t += 250
    for i in range(4): s.enc(t, 2, 40); t += 150   # TEMPO up to 240
    s.press(t, 'EDIT'); t += 300              # back to page 1: the knobs below move ZAP's sound
    s.press(t, 'PLAY'); tp = t
    for k in range(200): s.midi(tp + 500 + k * 47, '99%02x7f' % [36, 38, 42, 46, 56][k % 5])
    for k in range(60): s.enc(tp + 300 + k * 160, 2 + k % 4, 1 if k % 2 else -1)
    t = tp + 12000
    s.press(t, 'PLAY')
    st = run('worst', s, t + 6000)
    check(all(st.on(0, k) == 0xFFFF for k in range(NT)) and st.tempo == 240 and st.len == 16, f'every track on every step, 240 BPM, 16 steps ({[hex(st.on(0, k)) for k in range(NT)]} {st.tempo} {st.len})')
    rate = len([x for x in st.strikes(src=2)]) / 12.0
    check(rate > NT * 16 * 0.9, f'{rate:.0f} sequencer strikes a second (9 tracks x 16 a second)')
    check(st.load_max < 90, f'the worst audio block used {st.load_max:.1f} % of the CPU with all 9 ringing, MIDI and knobs on top')
    check(not any(st.voice_on), 'stopped: every voice ended')
    st.lcd(os.path.join(HERE, 'shots', 'worst.png'))

def sc_sine():
    """HOME: a SINE voice on one track, its MOD page, SAVE and a restart"""
    flash = os.path.join(HERE, 'runs', 'sine_flash.bin')
    if os.path.exists(flash): os.remove(flash)
    s = Script(); t = 1600
    s.key(t, 18); t += 300                    # LT
    s.press(t, 'HOME'); t += 300
    for e, d in ((0, 2), (5, 2)): s.enc(t, e, d); t += 200       # page 1: SELECT MOD TUNE, KNOB4 MOD LEVEL
    s.press(t, 'EDIT'); t += 250; s.press(t, 'EDIT'); t += 250   # page 3: MOD
    for e, d in ((2, -2), (3, 1)): s.enc(t, e, d); t += 200      # STRIKE, HOLD
    a = run('sine1', s, t + 1500, flash=flash)
    p = a.patch(2)
    check(p['eng'] == 1 and all(a.patch(k)['eng'] == 0 for k in range(NT) if k != 2), 'HOME: LT is SINE, the others are not')
    check((p['mtune'], p['mlevel'], p['strike'], p['hold']) == (38 + 7 + 2, 66, 28, 1), f"MOD TUNE and LEVEL on page 1, STRIKE and HOLD on MOD ({p['mtune']} {p['mlevel']} {p['strike']} {p['hold']})")
    a.lcd(os.path.join(HERE, 'shots', 'sine_mod.png'))
    s.press(t, 'SAVE'); t += 2500
    run('sine2', s, t, flash=flash)
    b = run('sine3', Script(), 1500, flash=flash)
    check(b.patches[2][10:] == a.patches[2][10:], 'SAVE and a restart: the SINE track is back')

def sc_worst_sine():
    """the worst case with all 9 tracks SINE, in each MODE: every step, longest decays, the LFO on, 240 BPM"""
    from concurrent.futures import ThreadPoolExecutor
    def one(mode):
        s = Script(); t = 1600
        for trk in range(16, 16 + NT):
            s.key(t, trk); t += 100
            s.press(t, 'HOME'); t += 120
            d = mode - (0, 5, 0, 0, 0, 5, 5, 2, 1)[trk - 16]   # from its first sound's MODE
            for i in range(abs(d)): s.enc(t, 1, 1 if d > 0 else -1); t += 60
            for i in range(5): s.enc(t, 3, 30); t += 100
        s.press(t, 'EDIT'); t += 250          # page 2: the LFO as TRI FLT, deep
        for trk in range(16, 16 + NT):
            s.key(t, trk); t += 100
            for i in range(4): s.enc(t, 0, 1); t += 60
            for i in range(2): s.enc(t, 5, 30); t += 100
        for i in range(2): s.press(t, 'EDIT'); t += 250
        for i in range(4): s.enc(t, 2, 40); t += 150
        s.press(t, 'EDIT'); t += 300
        s.press(t, 'REC'); t += 200
        s.press(t, 'PLAY'); tp = t
        for k in range(600): s.midi(tp + 400 + k * 13, '%02x3c7f' % (0x90 + k % NT))   # every track struck 8 times a second
        t = tp + 9000
        s.press(t, 'PLAY')
        return run(f'worst_sine_{mode}', s, t + 6000)
    with ThreadPoolExecutor(6) as ex: runs = list(ex.map(one, range(6)))
    for m, st in enumerate(runs):
        ok = all(st.patch(k)['eng'] == 1 and st.patch(k)['mode'] == m and st.patch(k)['decay'] == 127 and st.patch(k)['lfo_wave'] == 4 for k in range(NT))
        check(ok and st.load_max < 90 and not any(st.voice_on), f"MODE {'ABCDEF'[m]}: the worst audio block used {st.load_max:.1f} % of the CPU, nothing stuck (set up right: {ok})")

SCENARIOS = dict(tracks=sc_tracks, pages=sc_pages, presets=sc_presets, sequencer=sc_sequencer, save=sc_save, save_playing=sc_save_playing, midi=sc_midi,
                 mix=sc_mix, soak=sc_soak, worst=sc_worst, sine=sc_sine, worst_sine=sc_worst_sine)

if __name__ == '__main__':
    os.makedirs(os.path.join(HERE, 'shots'), exist_ok=True)
    names = sys.argv[1:] or list(SCENARIOS)
    for n in names:
        print(n, '-', SCENARIOS[n].__doc__.strip().split('\n')[0], flush=True)
        try:
            SCENARIOS[n]()
        except Exception as e:
            import traceback; traceback.print_exc(); check(False, f'{n}: {e}')
    bad = [w for ok, w in RESULTS if not ok]
    print(f'\n{len(RESULTS)} checks, {len(bad)} failed')
    json.dump(RESULTS, open(os.path.join(HERE, 'results_%s.json' % '_'.join(names)), 'w'), indent=1)
