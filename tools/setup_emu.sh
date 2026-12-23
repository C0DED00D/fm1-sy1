#!/bin/bash
# One-time setup of the emulator, in WSL: bash tools/setup_emu.sh
# Puts fm1-emu, at the version SY1 is tested with, in ~/work/fm1-emu-sy1 (tools/emu_suite.py and tools/emu_test.sh
# use it) and its fm1-live for Windows in emu/ (play.cmd uses that). Needs Rust and libasound2-dev etc. (see
# fm1-emu's README); for the Windows build gcc-mingw-w64-x86-64 and `rustup target add x86_64-pc-windows-gnu`.
set -e
REV=80943d6
PROJ=$(cd "$(dirname "$0")/.." && pwd)
EMU=$HOME/work/fm1-emu-sy1
[ -f ~/.cargo/env ] && . ~/.cargo/env
mkdir -p ~/work "$PROJ/emu" "$PROJ/out"
[ -d "$EMU" ] || git clone -q https://github.com/joakimeriksson/fm1-emu.git "$EMU"
cd "$EMU"
git cat-file -e "$REV^{commit}" 2>/dev/null || git fetch -q origin
git checkout -q "$REV"
# both builds at once, each with its own target folder (cargo locks it)
cargo build -q --release -p fm1-live -p fm1-emu & linux=$!
CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=x86_64-w64-mingw32-gcc \
    cargo build -q --release -p fm1-live --target x86_64-pc-windows-gnu --target-dir target-win & win=$!
ok=0; wait $linux || ok=1; wait $win || ok=1
[ $ok = 0 ] || { echo "a build failed"; exit 1; }
cp target-win/x86_64-pc-windows-gnu/release/fm1-live.exe "$PROJ/emu/fm1-live.exe.new"
mv -f "$PROJ/emu/fm1-live.exe.new" "$PROJ/emu/fm1-live.exe" \
    || { echo "close the running emulator, then run this again"; exit 1; }
echo "emulator ready: $EMU/target/release and emu/fm1-live.exe"
