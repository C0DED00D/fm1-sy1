#!/bin/bash
# Run the built SY1 package in fm1-emu (headless) and record what it does:
#   bash tools/emu_test.sh [PACKAGE.fwsc]      (default fw/build/SY1.fwsc; FM1_EMU: the fm1-emu binary)
# Boots, then plays MIDI into the DIN jack: notes on channel 1 and 2, a CC, and TRIGGER 1 / 2 from the panel;
# then EDIT twice to page 3 and CCs 14 (CMOS) and 15 (HOLD), shown on the last screen.
# Writes out/emu/sy1.wav and out/emu/lcd_*.bmp (the screen). The emulator interprets, about 40x slower than
# the FM-1: the default 6 s of FM-1 time take a few minutes.
set -e
PROJ=$(cd "$(dirname "$0")/.." && pwd)
PKG=${1:-$PROJ/fw/build/SY1.fwsc}
EMU=${FM1_EMU:-$HOME/work/fm1-emu/target/release/fm1-emu}
mkdir -p "$PROJ/out/emu/work"
cd "$PROJ/out/emu"
"$EMU" --fwsc "$PKG" --ms ${MS:-6000} --quiet --wav sy1.wav --snap 1900,3900,5900 --keys \
'2000:midi:903c64,2600:midi:913c64,3200:midi:90437f,3800:midi:b01714,4200:PLAY,4800:REC,5000:EDIT,5300:EDIT,5500:midi:b00e30,5600:midi:b00f40'
mv work/lcd_*.bmp . 2>/dev/null || true
ls -la sy1.wav lcd_*.bmp
