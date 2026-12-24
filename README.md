# SY1

A nine-track analog-style drum machine for the M-VAVE FM-1: SY-1 sounds (after the Pearl Syncussion SY-1,
1979) on a TR-8S style 16-step sequencer. Its own firmware, on M-VAVE's
[fm1_open](https://github.com/m-vave/fm1_open) SDK.

Each track is one SY-1 channel with its own settings and its own voice: two triangle VCOs, noise, MODE A to F, a
two-pole filter (WIDTH), a decay envelope, a pitch SWEEP up or down, an LFO and S&H, with each voice's own small
component errors and a slow drift. Four controls the SY-1 hides inside are on page 3: CMOS (how hard the
oscillators' CMOS stage is driven, from a triangle towards a rounded square), HOLD (the VCA's cut-off: the hit
holds, then stops), OSC2 (the second oscillator's pitch against the first) and X-MOD (how far OSC1 bends OSC2's
pitch). How the sound is made: [sy1/voice.h](sy1/voice.h).

A track struck again restarts its own voice, as a real SY-1 channel does, so no track cuts another's tail. The
closed hat (CH) chokes the open hat (OH). All nine tracks ringing at once take about 69 % of the FM-1's CPU in
fm1-live's measured-cycle mode (`FM1_STRICT=1`); VOICES on page 4 can lower how many sound at once (the quietest
fades out for a new hit) if a real unit runs short.

Any track can switch to a second kind of voice, SINE: two separately tuned sine oscillators in six other modes (mixed,
alternating cycles, FM through zero, hard sync, multiplied, clocked noise) into a 24 dB filter, with a strike tone. It is
inspired by [Subconscious Communications' BRAP SY1](https://www.subcontoy.com/brapsy1/brap-sy1), made from its published
description and by ear; Subconscious Communications has no part in it.

**New to SY1? Start with the [manual](MANUAL.md).**

## Install

Plug the FM-1 in over USB and open **<https://c0ded00d.github.io/fm1-sy1/>** in Chrome or Edge on a computer. The page
installs SY1, and updates it later.

## The kit

| Track | BD | SD | LT | MT | HT | CH | OH | MTL | ZAP |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Sound at first | KICK | SNARE | TOM | MID TOM | HI TOM | HAT | OPEN HAT | METAL | ZAP |
| Upper key (select, strike) | F#3 | G#3 | A#3 | C#4 | D#4 | F#4 | G#4 | A#4 | C#5 |
| MIDI channel 10 (GM) | 35, 36 | 38, 40 | 41, 43, 45 | 47, 48 | 50 | 42, 44 | 46 | 49, 51, 56 | 37, 39 |

Sounds (PRESETS loads one into the selected track): TOM, KICK, ZAP, BOING, METAL, DROP, LASER, HAT, SNARE, RANDOM,
UFO, HI TOM, OPEN HAT, MID TOM, and with a SINE voice SUB, PUNCH, GRIT, TICK, CLANK, BELL, BRRP, SNARL. Since V02, KICK, TOM, SNARE, HAT, ZAP, METAL and DROP are fitted to recordings of a real
Pearl SY-1 (the raw one-shots in MusicRadar's free retro drum machine pack, whose SY-1 settings are not
published), by their spectrum over the first half second; the rest are set by ear.

## The panel

The screen shows all nine tracks with their 16 steps (black: on, red: accented), the playhead under them, and
below the selected track's sound and the four knobs of the page EDIT has chosen.

| FM-1 | SOUND (page 1) | SWEEP (page 2) | CMOS (page 3) | SEQ (page 4) |
| --- | --- | --- | --- | --- |
| ALGORITHM | MODE A..F | SWEEP down / off / up | MODE A..F | pattern 1..16 |
| SELECT | FINE, -50..+50 cents | LFO wave: off / square / triangle | FINE | track |
| KNOB1 | TUNE (C1..C7) | SWEEP SPEED | CMOS | TEMPO 40..240 |
| KNOB2 | DECAY | SWEEP RANGE | HOLD | SWING 50..75 % |
| KNOB3 | WIDTH | LFO SPEED | OSC2, -24..+24 semitones | LENGTH 1..16 |
| KNOB4 | LEVEL | LFO DEPTH | X-MOD | VOICES 1..9 |

- **Lower (white) keys, F3 to G5:** the 16 steps of the selected track (lit: on; the playhead lights an empty step dimly).
- **Upper (black) keys, F#3 to C#5:** the nine tracks: select one and strike it. The last two do nothing.
- **PLAY:** start / stop (under MIDI clock, the clock starts and stops it).
- **REC:** while playing, a track key also writes its hit onto the nearest step.
- **FX:** the step keys set accents.
- **SEL:** the next track (GLO + SEL: the one before). **SEQ:** mute the selected track.
- **OCT- / OCT+:** the pattern before or after (while playing, at the next bar). GLO + OCT: copy this pattern
  there first.
- **HOME:** the selected track's voice, SY-1 or SINE. On a SINE track, SELECT and KNOB4 of page 1
  are OSC2's note and MOD LEVEL, and page 3 is MOD: KNOB1 STRIKE, KNOB2 HOLD, KNOB4 LEVEL, SELECT FINE; its LFO can also move the filter and volume (SQR FLT, TRI FLT).
- **ENV:** MIX, every track's LEVEL as a bar. The lower keys set the selected track's, KNOB4 finely; KNOB3 moves all the
  others together. ENV or EDIT goes back.
- **GLO + ARP:** clear the selected track's steps in this pattern.
- **PRESETS:** a sound into the selected track (heard at once when stopped); how loud the track was set stays.
- **SAVE:** the kit, the settings and all 16 patterns, kept through power-offs.

OSC2 and X-MOD are heard in the MODEs that use the second oscillator (B, C, D, E). Settings saved by V04 or
earlier are not read (it starts from the kit above and pattern 1). A V06 or V07 save is, whole. A V05 save is too: its eight tracks come back round an
empty MT, new in V06, which moved HT to ZAP up a MIDI channel.

## MIDI

- **Notes:** MIDI channel 10 by the General MIDI drum map (the table above); channels 1 to 9 play tracks 1 to 9
  chromatically, C4 at TUNE, with velocity. Note ons go straight from the MIDI task to the sound, each one audio
  block (1.45 ms) after it arrives.
- **Clock:** F8 clock, FA start, FB continue (from the step after where FC stopped), FC stop: the sequencer
  follows them (6 clocks a step), SWING included. With no clock for half a second it goes back to its own TEMPO.
  Song Position Pointer is not used.
- **Controllers,** on channels 1 to 9 for that track: 7 LEVEL, 12 voice (64 and up: SINE), 13 STRIKE, 18 MOD TUNE, 19 MOD LEVEL, 14 CMOS, 15 HOLD, 16 OSC2 (0 is -24, 127 is +24
  semitones), 17 X-MOD, 20 MODE, 21 TUNE, 22 FINE, 23 DECAY, 24 WIDTH, 25 SWEEP SPEED, 26 SWEEP direction, 27 SWEEP
  RANGE, 28 LFO SPEED, 29 LFO wave, 30 LFO DEPTH, 31 S&H.

## Build

On Linux or WSL, with JieLi's PI32v2 toolchain in `~/.jieli/toolchain` (fm1-dock's `tools/get_toolchain.sh`
fetches it) and fm1_open:

```bash
git clone https://github.com/m-vave/fm1_open third_party/fm1_open
git -C third_party/fm1_open checkout 4c7496d
bash tools/fw_build.sh
python3 tools/fw_package.py            # fw/build/SY1.fwsc
```

`tools/fw_package.py` is fm1_open's `sdk/Package.cs` in Python: it makes the same package byte for byte (checked
against the original), so no PowerShell or .NET is needed. Package identity: `FM-1_8005171` (fw/app/version.h).

On Windows, run those in WSL from this folder (`wsl -- bash tools/fw_build.sh`).

Install your own `SY1.fwsc` like any fm1_open firmware, for example with fm1-dock's `fm1_install.py --force`.

The [install page](https://c0ded00d.github.io/fm1-sy1/) is `docs/` on `main`. `python3 tools/web_package.py` puts the
built package on it; it is live once that is pushed.

## Play it in the emulator

`bash tools/setup_emu.sh` (once, in WSL) builds [fm1-emu](https://github.com/joakimeriksson/fm1-emu) at the version
SY1 is tested with, in `~/work/fm1-emu-sy1`, and puts its Windows player in `emu/`. Then `play.cmd` plays
`fw/build/SY1.fwsc` in a window; after a new build it puts that in and keeps the saved kit, as an update
does on an FM-1 (`tools/emu_flash.py`). `play.cmd fresh` forgets what SAVE kept.

## Tests

`bash tests/run.sh` builds `sy1.c` natively with a fake host and checks MIDI timing and the drum map, tuning, the
kit (a voice a track, the hat choke, VOICES), the sequencer (tempo, swing, length, patterns, accents, mutes,
recording), MIDI clock, the panel and saving, and that every preset sounds and ends; it writes each preset to
`out/tests/*.wav` and pattern 1 to `out/tests/sy1_pattern1.wav`. `tools/emu_suite.py` runs a build made with `FW_CFLAGS=-DSY_TRACE`
in fm1-live with the FM-1's measured cycle costs, plays scripted panel presses and MIDI into it, and checks what
was struck and when (from a trace in RAM), the saved kit across a restart, MIDI clock, a 10-minute run for drift and
stuck notes, and the worst-case CPU load. `bash tools/emu_suite_all.sh` makes that build (in `out/trace/`) and runs
all the scenarios side by side. Building with `FW_CFLAGS=-DSY_STRESS` gives a
load test: every track on every step at the longest DECAY, playing from power-on, with render()'s share of the
CPU on the top line. `tools/emu_test.sh` runs the
built package in [fm1-emu](https://github.com/joakimeriksson/fm1-emu) and records its audio and screen.

`node tests/web_update_test.mjs` runs the install page's updater against a simulated FM-1: a full install over SY1, over
other firmware and over M-VAVE's original, a cable pulled halfway, and the devices and files it must refuse.

## License

GPL-3.0-only: see [LICENSING.md](LICENSING.md).
