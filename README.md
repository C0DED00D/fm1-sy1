# SY1

A two-channel analog-style drum synth for the M-VAVE FM-1, after the Pearl Syncussion SY-1 (1979): its own
firmware, on M-VAVE's [fm1_open](https://github.com/m-vave/fm1_open) SDK, with the host from
[COWBELL](https://github.com/C0DED00D/fm1-cowbell).

Each channel is one SY-1 channel: two triangle VCOs, noise, MODE A to F, a two-pole filter (WIDTH), a decay
envelope, a pitch SWEEP up or down, an LFO and S&H, with each voice's own small component errors and a slow drift.
Page 3 adds four controls the SY-1 hides inside: CMOS (how hard the oscillators' CMOS stage is driven, from a
triangle towards a rounded square), HOLD (the VCA's cut-off: the hit holds, then stops), OSC2 (the second
oscillator's pitch against the first) and X-MOD (how far OSC1 bends OSC2's pitch).
How the sound is made: [sy1/voice.h](sy1/voice.h).

## The panel

EDIT steps through the three pages (lit on pages 2 and 3; the screen shows P1, P2 or P3).

| FM-1 | Page 1 | Page 2 | Page 3 |
| --- | --- | --- | --- |
| ALGORITHM | MODE A..F | SWEEP down / off / up | MODE A..F |
| SELECT | FINE tune, -50..+50 cents | LFO wave: off / square / triangle | FINE tune |
| KNOB1 | TUNE (C1..C7) | SWEEP SPEED | CMOS |
| KNOB2 | DECAY | SWEEP RANGE | HOLD |
| KNOB3 | WIDTH | LFO SPEED | OSC2, -24..+24 semitones |
| KNOB4 | LEVEL | LFO DEPTH | X-MOD |

OSC2 and X-MOD are heard in the MODEs that use the second oscillator (B, C, D, E).

- **PLAY / REC:** TRIGGER 1 and TRIGGER 2 (they light on each hit).
- **SEL:** which channel the knobs and keys work on (lit: channel 2).
- **Keys:** play the selected channel, C4 at its TUNE; OCT- / OCT+ shift them.
- **PRESETS:** loads the next preset into the selected channel and plays it.
- **FX:** S&H on / off. **LFO** blinks at the selected channel's LFO.
- **SAVE:** keeps both channels' settings through power-offs.

Presets: TOM, KICK, ZAP, BOING, METAL, DROP, LASER, HAT, SNARE, RANDOM, UFO. A first start has KICK on
channel 1 and SNARE on channel 2. Since V02, KICK, TOM, SNARE, HAT, ZAP, METAL and DROP are fitted to recordings of a
real Pearl SY-1 (the raw one-shots in MusicRadar's free retro drum machine pack, whose SY-1 settings are not
published), by their spectrum over the first half second; the rest are set by ear. V04 uses HOLD on SNARE, CMOS, HOLD and OSC2
on METAL, and OSC2 and X-MOD on DROP. Settings saved by V03 or earlier are not read by V04 (it starts from the presets).

## MIDI

MIDI channel 1 plays channel 1, MIDI channel 2 plays channel 2, chromatically, C4 at TUNE, with velocity. Note
ons go straight from the MIDI task to the sound, each one audio block (1.45 ms) after it arrives (COWBELL V06's
timing). Controllers on the same channels: 7 LEVEL, 20 MODE, 21 TUNE, 22 FINE, 23 DECAY, 24 WIDTH, 25 SWEEP SPEED,
26 SWEEP direction, 27 SWEEP RANGE, 28 LFO SPEED, 29 LFO wave, 30 LFO DEPTH, 31 S&H, 14 CMOS, 15 HOLD, 16 OSC2
(0 is -24, 127 is +24 semitones), 17 X-MOD.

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
on COWBELL v6), so no PowerShell or .NET is needed. Package identity: `FM-1_8005171` (fw/app/version.h).

Install `SY1.fwsc` like any fm1_open firmware (fm1-dock's `fm1_install.py --force`, or M-VAVE's workbench).

## Tests

`bash tests/run.sh` builds `sy1.c` natively with a fake host and checks MIDI timing, tuning, the panel, saving,
and that every preset sounds and ends; it writes each preset to `out/tests/*.wav`. `tools/emu_test.sh` runs the
built package in [fm1-emu](https://github.com/joakimeriksson/fm1-emu) and records its audio and screen.

## License

GPL-3.0-only, as COWBELL: see [LICENSING.md](LICENSING.md).
