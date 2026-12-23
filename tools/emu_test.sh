#!/bin/bash
# Run the built SY1 package in fm1-emu (headless) and record what it does:
#   bash tools/emu_test.sh [PACKAGE.fwsc]      (default fw/build/SY1.fwsc; FM1_EMU: the fm1-emu binary)
# Boots (screen 1: the kit), PLAY runs pattern 1 for 1.5 s (screen 2), MIDI channel 10 note 38 (SD) and
# channel 1 C4 (BD), CC 23 on channel 3 (LT's DECAY), key A#4 selects SD and step key 1 adds its first step,
# EDIT three times to the sequencer page (screen 3), then MIDI start and 72 clocks at 120 BPM (screen 4: under
# MIDI clock) and stop. Writes out/emu/sy1.wav and out/emu/lcd_*.bmp. The emulator interprets, about 40x slower
# than the FM-1: the 7.5 s of FM-1 time take several minutes.
set -e
PROJ=$(cd "$(dirname "$0")/.." && pwd)
PKG=${1:-$PROJ/fw/build/SY1.fwsc}
EMU=${FM1_EMU:-$HOME/work/fm1-emu-sy1/target/release/fm1-emu}
mkdir -p "$PROJ/out/emu/work"
cd "$PROJ/out/emu"
"$EMU" --fwsc "$PKG" --ms ${MS:-7500} --quiet --wav sy1.wav --snap 1900,3000,5400,6800 --keys \
'2000:PLAY,3500:PLAY,3700:midi:992664,3900:midi:903c64,4100:midi:b21714,4300:n17,4500:n0,4700:EDIT,4950:EDIT,5200:EDIT,5500:midi:fa,5600:midi:f8,5620:midi:f8,5641:midi:f8,5662:midi:f8,5683:midi:f8,5704:midi:f8,5724:midi:f8,5745:midi:f8,5766:midi:f8,5787:midi:f8,5808:midi:f8,5829:midi:f8,5849:midi:f8,5870:midi:f8,5891:midi:f8,5912:midi:f8,5933:midi:f8,5954:midi:f8,5974:midi:f8,5995:midi:f8,6016:midi:f8,6037:midi:f8,6058:midi:f8,6079:midi:f8,6099:midi:f8,6120:midi:f8,6141:midi:f8,6162:midi:f8,6183:midi:f8,6204:midi:f8,6224:midi:f8,6245:midi:f8,6266:midi:f8,6287:midi:f8,6308:midi:f8,6329:midi:f8,6349:midi:f8,6370:midi:f8,6391:midi:f8,6412:midi:f8,6433:midi:f8,6454:midi:f8,6474:midi:f8,6495:midi:f8,6516:midi:f8,6537:midi:f8,6558:midi:f8,6579:midi:f8,6599:midi:f8,6620:midi:f8,6641:midi:f8,6662:midi:f8,6683:midi:f8,6704:midi:f8,6724:midi:f8,6745:midi:f8,6766:midi:f8,6787:midi:f8,6808:midi:f8,6829:midi:f8,6849:midi:f8,6870:midi:f8,6891:midi:f8,6912:midi:f8,6933:midi:f8,6954:midi:f8,6974:midi:f8,6995:midi:f8,7016:midi:f8,7037:midi:f8,7058:midi:f8,7079:midi:f8,7200:midi:fc'
mv work/lcd_*.bmp . 2>/dev/null || true
ls -la sy1.wav lcd_*.bmp
