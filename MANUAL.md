# SY1 manual

SY1 turns the FM-1 into a drum machine: nine analog-style drums, a 16-step sequencer and 16 patterns. This guide
is for playing it on the FM-1. To install or update it, use the [install page](https://c0ded00d.github.io/fm1-sy1/).

![SY1 on the FM-1's panel, playing pattern 1](docs/panel.png)

## Your first beat

1. Press **PLAY**. A beat is already in pattern 1. Press **PLAY** again to stop.
2. Press a **drum key** (the red ones below). You hear that drum, and its row is highlighted on the screen.
3. Press **step keys** (the white and dark ones) to switch that drum's hits on and off. You can do this while it
   plays. The keys light up where the drum has a hit.
4. Turn **PRESETS** to give the drum a different sound.
5. Press **SAVE** to keep it all. The screen says SAVED.

![The keys: the first 16 are the steps, the next 9 are the drums BD, SD, LT, MT, HT, CH, OH, MTL and ZAP](docs/keys.svg)

Count every key from the left, black and white. The first 16 (F3 to G#4) are the steps and the next 9 (A4 to F5) are
the drums. The last two do nothing.

## The screen

![The screen, with the snare selected and an accent on step 13](docs/accent.png)

- **Top line:** the pattern (P01), the tempo, and PLAY, STOP or REC.
- **Grid:** a row for each drum and a column for each step. Dark is a hit and red is an accented (louder) hit. The
  selected drum's row is highlighted.
- **Red mark under the grid:** the step playing now.
- **Below the grid:** the selected drum, its sound, the knob page (here SOUND) and that page's settings.

## The drums

| Key | Name | Drum | First sound |
| --- | --- | --- | --- |
| A4 | BD | Bass drum | KICK |
| A#4 | SD | Snare drum | SNARE |
| B4 | LT | Low tom | TOM |
| C5 | MT | Mid tom | MID TOM |
| C#5 | HT | High tom | HI TOM |
| D5 | CH | Closed hat | HAT |
| D#5 | OH | Open hat | OPEN HAT |
| E5 | MTL | Metal | METAL |
| F5 | ZAP | Zap | ZAP |

Any drum can have any of the 14 sounds: TOM, KICK, ZAP, BOING, METAL, DROP, LASER, HAT, SNARE, RANDOM, UFO, HI TOM,
OPEN HAT and MID TOM. The closed hat cuts off the open hat, as on a real drum kit.

Turning PRESETS replaces the drum's knob settings with the new sound's.

## The buttons

| Button | What it does |
| --- | --- |
| **PLAY** | Start or stop |
| **REC** | Live recording on or off |
| **EDIT** | The next knob page: SOUND, SWEEP, CMOS, SEQ |
| **FX** | Accent mode on or off: the step keys set accents |
| **SEQ** | Mute or unmute the selected drum |
| **SEL** | Select the next drum without playing it |
| **GLO + SEL** | Select the drum before |
| **OCT- / OCT+** | The pattern before / after |
| **GLO + OCT- / OCT+** | Copy this pattern to the one before / after, and go there |
| **GLO + ARP** | Clear the selected drum's steps in this pattern |
| **SAVE** | Keep all the sounds, settings and patterns through power-off |

For the GLO combinations, hold GLO and press the other button. HOME, ENV and LFO do nothing. The LFO button's light
flashes on the beat.

## How to

**Record live.** Press REC, then PLAY, and play the drum keys. Each hit goes onto the nearest step. Press REC again to
keep playing along without recording.

**Add accents.** Press FX, then a step key: the hit turns red and plays louder. Press the step again to remove the
accent. Press FX again to go back to normal steps.

**Make a variation.** Hold GLO and press OCT+: the pattern is copied to the next one and you move there, so you can
change it and still have the first. **This replaces what was in that pattern.**

**Change patterns while playing.** Press OCT- or OCT+. The new pattern starts at the next bar; until then the top line
shows both, such as `P01 > 02`. Patterns 2 to 16 are empty at first.

**Change the tempo.** Press EDIT until the page says SEQ, then turn KNOB1.

**Start a drum again.** Select it, hold GLO and press ARP.

SAVE keeps everything in one go. Changes you have not saved are lost at power-off, and there is no undo.

## The knobs

EDIT steps through four pages. The first three shape the selected drum; the last one is for the sequencer. PRESETS
always changes the sound.

### SOUND

![The SOUND page](docs/sound.png)

| Knob | Setting | What you hear |
| --- | --- | --- |
| ALGORITHM | MODE | The basic type of sound, A to F (below) |
| SELECT | FINE | Fine tuning, up to half a semitone either way |
| KNOB1 | TUNE | The pitch, a semitone a click |
| KNOB2 | DECAY | How long the drum rings |
| KNOB3 | WIDTH | The brightness: lower is duller |
| KNOB4 | LEVEL | The drum's volume |

| MODE | Sound | Good for |
| --- | --- | --- |
| A | One oscillator, a plain tone | Kicks, toms |
| B | One oscillator bent by another | Zaps, boings |
| C | Two oscillators, out of tune with each other | Metal, bells |
| D | As C, with a pitch drop at the start of the hit | Drops |
| E | As B, sharper and buzzier | Lasers |
| F | Noise | Snares, hats |

### SWEEP

![The SWEEP page](docs/sweep.png)

The sweep slides the pitch at each hit. The LFO wobbles it.

| Knob | Setting | What you hear |
| --- | --- | --- |
| ALGORITHM | SWEEP | DOWN, OFF or UP |
| SELECT | LFO | OFF, SQR (jumps between two pitches) or TRI (a smooth wobble) |
| KNOB1 | SPEED | How long the sweep takes: a **higher number is slower** |
| KNOB2 | RANGE | How far the pitch slides |
| KNOB3 | LFO SPD | How fast it wobbles |
| KNOB4 | LFO DEP | How much it wobbles |

### CMOS

![The CMOS page](docs/cmos.png)

| Knob | Setting | What you hear |
| --- | --- | --- |
| ALGORITHM | MODE | As on the SOUND page |
| SELECT | FINE | As on the SOUND page |
| KNOB1 | CMOS | A harder, richer tone |
| KNOB2 | HOLD | The hit stays up, then stops short instead of fading |
| KNOB3 | OSC2 | The second oscillator's pitch, 24 semitones either way |
| KNOB4 | X-MOD | How much the first oscillator bends the second: rougher and more metallic |

OSC2 and X-MOD only do something in MODEs B, C, D and E. CMOS does nothing in MODE F.

### SEQ

![The SEQ page](docs/seq.png)

| Knob | Setting | What it does |
| --- | --- | --- |
| ALGORITHM | PATTERN | Pattern 1 to 16 |
| SELECT | | The selected drum |
| KNOB1 | TEMPO | 40 to 240 BPM |
| KNOB2 | SWING | 50 % is straight, 75 % the most swing |
| KNOB3 | LENGTH | 1 to 16 steps |
| KNOB4 | VOICES | How many drums can sound at once: leave it at 9 unless the sound breaks up |

KEYS on this page shows what the step keys do: STEPS, or ACCENT when FX is on. TEMPO, SWING and LENGTH are shared by
all the patterns.

## Playing it over MIDI

- **MIDI channel 10** plays the drums from the usual General MIDI drum notes: 36 is the bass drum, 38 the snare, 42 the
  closed hat, 46 the open hat.
- **MIDI channels 1 to 9** play drums 1 to 9 as pitched sounds. C4 is the drum's own pitch.
- **MIDI clock:** SY1 follows another device's clock, start and stop. PLAY then only shows MIDI CLOCK; half a second
  after the clock goes away, PLAY works again.

Every note and controller number is in the [README](README.md#midi).

## Coming from V05

V06 added the mid tom. A kit saved by V05 loads with all its sounds and patterns, and MT empty. The drums from HT on have
moved one key to the right and one MIDI channel up, and General MIDI notes 47 and 48 now play MT instead of HT.

## If something seems wrong

| What happens | Try |
| --- | --- |
| A drum is silent in the pattern | If the screen says MUTE, press SEQ. Otherwise check its LEVEL |
| The step keys turn hits red | Accent mode is on: press FX |
| Drum keys write hits you did not want | Recording is on: press REC |
| The beat stopped after OCT+ | You are on an empty pattern: press OCT- |
| PLAY shows MIDI CLOCK | Another device is sending clock: start it there, or stop its clock |
