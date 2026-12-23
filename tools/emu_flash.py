#!/usr/bin/env python3
"""The emulator's flash file for play.cmd: the current build in it, and what SAVE kept, as an update leaves an FM-1.

    python tools/emu_flash.py [FLASH.bin [PACKAGE.fwsc]]      (default out/play_flash.bin, fw/build/SY1.fwsc)

A --flash file holds the firmware too, and fm1-live boots that one, not the package: after a new build the file
is made again and the old one's user partition (the saved kit) is copied in. FLASH.bin.build has the build's hash."""
import hashlib, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
USER, USER_END = 0x7C000, 0xFF000               # the user partition (536576 bytes, fw_build.sh's fm1_layout)
flash = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'out', 'play_flash.bin'))
fwsc = os.path.abspath(sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, 'fw', 'build', 'SY1.fwsc'))
live = os.environ.get('FM1_LIVE', os.path.join(ROOT, 'emu', 'fm1-live.exe'))
build = hashlib.sha256(open(fwsc, 'rb').read()).hexdigest()
stamp = flash + '.build'
if os.path.exists(flash) and os.path.exists(stamp) and open(stamp).read().strip() == build:
    sys.exit(0)
os.makedirs(os.path.dirname(flash), exist_ok=True)
with tempfile.TemporaryDirectory() as d:
    new = os.path.join(d, 'new.bin')
    subprocess.run([live, '--fwsc', fwsc, '--flash', new, '--bench', '1500'], cwd=d, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    image = bytearray(open(new, 'rb').read())
kept = os.path.exists(flash)
if kept:
    old = open(flash, 'rb').read()
    if len(old) != len(image): sys.exit(f'{flash}: {len(old)} bytes, not a flash file of this FM-1')
    image[USER:USER_END] = old[USER:USER_END]
open(flash + '.new', 'wb').write(image)
os.replace(flash + '.new', flash)
open(stamp, 'w').write(build + '\n')
print('the new build is in' + (', your saved kit kept' if kept else ''))
