# SY1 manual

SY1 is a drum machine for the FM-1: nine drums, a 16-step sequencer and 16 patterns. To install or update it, use the
[install page](https://c0ded00d.github.io/fm1-sy1/).

**The whole idea:** pick a drum on the **upper keys**, place its hits on the **lower keys**, and shape its sound with the
**knobs**.

![Upper keys: the nine drums BD, SD, LT, MT, HT, CH, OH, MTL, ZAP. Lower keys: steps 1 to 16](docs/keys.svg)

1. [The kit](#1-the-kit)
2. [Make a beat](#2-make-a-beat)
3. [Shape a drum's sound](#3-shape-a-drums-sound)
4. [Set the volumes](#4-set-the-volumes)
5. [Work with patterns](#5-work-with-patterns)
6. [Go deeper into the sound](#6-go-deeper-into-the-sound)
7. [The other voice: SINE](#7-the-other-voice-sine)
8. [Reference](#8-reference)

## 1. The kit

The kit is nine drums, on the first nine upper keys from the left. Press one to hear it.

| Upper key | On screen | Drum |
| --- | --- | --- |
| 1 | **BD** | Bass drum (kick) |
| 2 | **SD** | Snare drum |
| 3 | **LT** | Low tom |
| 4 | **MT** | Mid tom |
| 5 | **HT** | High tom |
| 6 | **CH** | Closed hi-hat |
| 7 | **OH** | Open hi-hat |
| 8 | **MTL** | Metal: a clangy bell |
| 9 | **ZAP** | Zap: a falling laser sound |

The last two upper keys do nothing. The closed hat cuts the open hat short, as on a real drum kit.

**The drum you pressed last is the selected drum.** Its row is highlighted on the screen, and the lower keys and the knobs
now work on that drum only.

## 2. Make a beat

![SY1 playing, with the snare selected](docs/panel.png)

1. Press **PLAY**. A beat is already there. PLAY again stops it.
2. Press an **upper key**, say SD.
3. Press **lower keys** to add hits. A lit key is a hit; press it again to take the hit away. You can do this while the beat
   plays.
4. Pick another drum and do the same.
5. Press **SAVE** to keep it. Without SAVE, changes are lost when you turn the FM-1 off.

On the screen, each drum has a row and each step a square. Dark squares are hits, red squares are louder hits, and the red
mark underneath shows where the beat is.

**To start with an empty beat,** press **OCT+** to go to pattern 2. Then try this:

| Drum | Lower keys to press |
| --- | --- |
| BD | 1, 5, 9, 13 |
| SD | 5, 13 |
| CH | 1, 3, 5, 7, 9, 11, 13, 15 |

**To make some hits louder,** press **FX**, then the lower keys you want louder. Press FX again when you are done.

**To play it in live,** press **REC**, then **PLAY**, and play the upper keys. Each hit lands on the nearest step. Press REC
again to stop recording.

## 3. Shape a drum's sound

![The screen's bottom lines: the drum BD, its sound KICK, and its settings](docs/sound.png)

The bottom of the screen shows the selected drum, its sound and its settings. Here: BD, playing the sound KICK.

**First, pick a starting sound.** Select a drum and turn **PRESETS**. Any drum can use any sound:

| Type | Sounds |
| --- | --- |
| Drums | KICK, SNARE, TOM, MID TOM, HI TOM |
| Hats and metal | HAT, OPEN HAT, METAL |
| Effects | ZAP, BOING, DROP, LASER, RANDOM, UFO |
| SINE drums | SUB (kick), PUNCH (kick), GRIT (snare), TICK (hat), CLANK, BELL |
| SINE effects | BRRP, SNARL |

Turning PRESETS replaces the changes you made to that drum's sound. Its hits stay, and so does how loud you set it.

These sounds are SY1's own. The Pearl SY-1 it is modelled on had only knobs, no presets. KICK, SNARE, TOM, HAT, METAL, ZAP
and DROP were matched to recordings of a real SY-1; the others were set by ear. What SINE means is in
[section 7](#7-the-other-voice-sine).

**Then adjust it** with KNOB1 to KNOB4. For most sounds, these are all you need:

| Knob | Name | Turn it up for |
| --- | --- | --- |
| KNOB1 | TUNE | A higher pitch |
| KNOB2 | DECAY | A longer sound |
| KNOB3 | WIDTH | A brighter sound |
| KNOB4 | LEVEL | A louder drum |

If the bottom of the screen looks different, press **EDIT** until it says **SOUND**.

### Try these

| To get | Do this |
| --- | --- |
| A deep, long kick | Select BD. TUNE down a little, DECAY up |
| A short, tight kick | Select BD. DECAY down |
| A tighter snare | Select SD. DECAY down |
| A softer hat | Select CH. WIDTH down, LEVEL down |
| A longer open hat | Select OH. DECAY up |
| A low, short clank | Select MTL. TUNE down, DECAY down |

## 4. Set the volumes

![The MIX screen: a volume bar for each drum, with BD at full](docs/mix.png)

Press **ENV** for the MIX screen. Every drum's row becomes a volume bar. Press ENV again to go back to the steps.

| To | Do this |
| --- | --- |
| Set a drum's volume | Press its **upper key**, then a **lower key**: 1 is quiet, 16 is full |
| Adjust it finely | Turn **KNOB4** |
| Turn all the *other* drums up or down together | Turn **KNOB3** |

**To make the kick stand out:** press **ENV**, then **BD**, then lower key **16**. Then turn **KNOB3** down until the balance
is right.

You can do this while the beat plays. On this screen the lower keys set volume, so they do not change your hits. Press
**SAVE** to keep the volumes.

## 5. Work with patterns

A pattern is one beat. There are 16; P01 at the top of the screen means you are on the first.

| To | Do this |
| --- | --- |
| Go to the next or previous pattern | Press **OCT+** or **OCT-**. While playing, it changes at the end of the bar |
| Make a variation | Hold **GLO** and press **OCT+**. This copies the beat to the next pattern, **replacing what was there** |
| Clear one drum's hits | Select it, hold **GLO** and press **ARP** |
| Silence a drum for now | Select it and press **SEQ**. Press SEQ again to bring it back |
| Change the tempo | Press **EDIT** until the screen says **SEQ**, then turn **KNOB1** |

All the patterns share the same nine drum sounds, volumes, tempo and swing.

## 6. Go deeper into the sound

**EDIT** switches the knobs between four pages. The page's name is on the right of the screen: **SOUND**, **SWEEP**,
**CMOS**, **SEQ**. The first three change the selected drum.

### SOUND: two more knobs

- **ALGORITHM** picks the MODE, the raw sound the drum is made from:

  | MODE | Raw sound | Good for |
  | --- | --- | --- |
  | A | A plain tone | Kicks, toms |
  | B | A tone bent by another | Zaps, boings |
  | C | Two clashing tones | Metal, bells |
  | D | As C, with a falling start | Drops |
  | E | As B, but buzzier | Lasers |
  | F | Noise | Snares, hats |

- **SELECT** is FINE, for small tuning changes.

### SWEEP: make the pitch move

![The SWEEP page](docs/sweep.png)

A sweep slides the pitch on each hit. It is what gives a kick its punch.

| Knob | Name | What it does |
| --- | --- | --- |
| ALGORITHM | SWEEP | Slides DOWN, UP or OFF |
| KNOB1 | SPEED | How long the slide takes. **Higher is slower** |
| KNOB2 | RANGE | How far it slides |

The LFO makes the pitch wobble.

| Knob | Name | What it does |
| --- | --- | --- |
| SELECT | LFO | OFF, SQR (jumps) or TRI (smooth) |
| KNOB3 | LFO SPD | How fast it wobbles |
| KNOB4 | LFO DEP | How much it wobbles |

**Try it:** select BD and turn RANGE up for more punch, or down for a plain thud.

### CMOS: make it rougher

| Knob | Name | What it does |
| --- | --- | --- |
| KNOB1 | CMOS | A harder, richer tone (not in MODE F) |
| KNOB2 | HOLD | The hit stays loud, then stops short |
| KNOB3 | OSC2 | The pitch of the second tone (MODEs B to E) |
| KNOB4 | X-MOD | How much one tone bends the other: rougher, more metallic (MODEs B to E) |

ALGORITHM and SELECT do the same as on the SOUND page.

### SEQ: the beat's settings

| Knob | Name | What it does |
| --- | --- | --- |
| KNOB1 | TEMPO | 40 to 240 BPM |
| KNOB2 | SWING | 50 % is straight. Higher has more shuffle |
| KNOB3 | LENGTH | How many steps before the beat repeats, 1 to 16 |
| KNOB4 | VOICES | How many drums can sound at once. Leave it at 9 |

ALGORITHM changes the pattern and SELECT the drum.

## 7. The other voice: SINE

Each drum can use one of two kinds of voice. **SY-1** is the warm analog style described so far. **SINE** is cleaner, and it
goes from deep and pure to harsh and metallic.

**To try it:** pick a drum and press **HOME**. The screen says SINE next to the drum's sound, and HOME lights up. Press HOME
again to go back. Both share the same knob settings, so a change to TUNE or MODE in one is heard in the other too. You can
mix both kinds in one kit.

The quickest way in is **PRESETS**: the eight SINE sounds come after MID TOM, and picking one switches the drum to SINE for
you.

### What changes

TUNE, DECAY, WIDTH and the sweep work as before. Three things are different.

![The SOUND page of a SINE drum](docs/sine.png)

**ALGORITHM picks from six other MODEs,** each with two sine tones:

| MODE | What you hear | What MOD LVL does | Good for |
| --- | --- | --- | --- |
| A | Both tones together | Volume of the second tone | Deep kicks, toms |
| B | The tones taking turns, very fast | Volume of the second tone | Growls, burps |
| C | The second tone bends the first | How far it bends | Bells, snarls |
| D | The first tone forced into step with the second | Distortion | Hard kicks, leads |
| E | The tones multiplied together | Distortion | Clanks, gongs |
| F | Noise. TUNE sets how coarse it is | Volume of the noise | Snares, hats |

**Two knobs on the SOUND page shape the second tone:**

| Knob | Name | What it does |
| --- | --- | --- |
| SELECT | MOD TUN | The second tone's pitch |
| KNOB4 | MOD LVL | Depends on the MODE, as above |

**The CMOS page becomes the MOD page:**

![The MOD page of a SINE drum](docs/mod.png)

| Knob | Name | What it does |
| --- | --- | --- |
| KNOB1 | STRIKE | A very short, high click at the start of the hit |
| KNOB2 | HOLD | The hit stays loud, then stops short |
| KNOB4 | LEVEL | How loud the drum is. **ENV** (MIX) sets this too |
| SELECT | FINE | Small tuning changes |

On the SWEEP page, SELECT has two more LFO choices. SQR FLT and TRI FLT make the brightness and volume pulse instead of the
pitch.

**Try it:** put SNARL on LT, then turn SELECT (MOD TUN) slowly while it plays.

SINE is inspired by the BRAP SY1 from [Subconscious Communications](https://www.subcontoy.com/brapsy1/brap-sy1). It was made
from their published description and set by ear, so it is not a copy, and they have no part in it.

## 8. Reference

### Every button

| Button | What it does |
| --- | --- |
| **PLAY** | Start or stop |
| **REC** | Live recording on or off |
| **SAVE** | Keep the sounds, settings and all patterns |
| **HOME** | Switch the selected drum between SY-1 and SINE |
| **ENV** | The volumes (MIX), on or off |
| **EDIT** | Next knob page |
| **FX** | The lower keys set louder hits, on or off |
| **SEQ** | Mute the selected drum, on or off |
| **SEL** | Select the next drum without playing it. GLO + SEL: the one before |
| **OCT- / OCT+** | Previous or next pattern. With GLO: copy this pattern there |
| **GLO + ARP** | Clear the selected drum's hits |

For GLO, hold it and press the other button. LFO does nothing; its light blinks on the beat.

### If something seems wrong

| What happens | Try |
| --- | --- |
| A drum makes no sound in the beat | If the screen says MUTE, press SEQ. Otherwise press ENV and turn KNOB4 up |
| The lower keys do not add hits | The MIX screen is open: press ENV |
| The lower keys turn squares red | Louder hits are on: press FX |
| Upper keys add hits you did not want | Recording is on: press REC |
| The beat went silent after OCT+ | That pattern is empty: press OCT- |
| PLAY only shows MIDI CLOCK | Another device is controlling the tempo: start it there, or stop its clock |

### Playing it over MIDI

- **MIDI channel 10** plays the kit from standard drum notes: 36 is the bass drum, 38 the snare, 42 the closed hat, 46 the
  open hat.
- **MIDI channels 1 to 9** play drums 1 to 9 at different pitches. C4 is the drum's own pitch.
- **MIDI clock:** SY1 follows another device's tempo, start and stop.

Every note and controller number is in the [README](README.md#midi).

### Updating from an older version

V07 moved the steps to the lower keys and the drums to the upper keys, and added the MIX screen. V08 added
SINE. Kits saved by V05 or later load as they were.
