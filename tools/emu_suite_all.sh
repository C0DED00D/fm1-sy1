#!/bin/bash
# Every emulator scenario of tools/emu_suite.py, side by side (each is its own emulator process):
#   bash tools/emu_suite_all.sh [SCENARIO ...]     (in WSL / Linux; none: all; JOBS: how many at once, default 8)
# Makes the SY_TRACE build in out/trace/, away from the release build in fw/build/. The soak run is the
# longest, so it starts first. Logs: out/suite/log_SCENARIO.txt. Exits 1 if any check failed.
set -e
PROJ=$(cd "$(dirname "$0")/.." && pwd)
SRC=$PROJ/out/trace/src
rm -rf "$SRC"; mkdir -p "$SRC/fw" "$PROJ/out/suite"
cp -r "$PROJ/fw/app" "$SRC/fw/app"
cp -r "$PROJ/sy1" "$PROJ/tools" "$SRC/"
export FM1_OPEN=${FM1_OPEN:-$PROJ/third_party/fm1_open}
(cd "$SRC" && FW_CFLAGS=-DSY_TRACE bash tools/fw_build.sh && python3 tools/fw_package.py) > "$PROJ/out/trace/build.log" 2>&1 \
    || { tail -30 "$PROJ/out/trace/build.log"; exit 1; }
export SY1_TRACE_FWSC=$SRC/fw/build/SY1.fwsc SY1_TRACE_SYMS=$SRC/fw/build/sdk.syms
export SY1_SUITE_OUT=$PROJ/out/suite PROJ
[ $# -gt 0 ] || set -- soak worst_sine worst sequencer midi pages save save_playing presets tracks mix sine
rc=0
printf '%s\n' "$@" | xargs -P "${JOBS:-8}" -I{} bash -c '
    log=$SY1_SUITE_OUT/log_{}.txt; t=$SECONDS
    python3 "$PROJ/tools/emu_suite.py" {} > "$log" 2>&1 || echo "  FAIL  {}: exit $?" >> "$log"
    echo "{}: $(grep "checks," "$log" || echo "did not finish") ($((SECONDS - t)) s)"
    ! grep -E "^  FAIL" "$log"' || rc=1
exit $rc
