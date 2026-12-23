@echo off
rem Play SY1 (fw\build\SY1.fwsc) in the FM-1 emulator, natively on Windows. SAVE is kept in out\play_flash.bin
rem between runs; "play.cmd fresh" forgets it. tools\setup_emu.sh (in WSL) puts the emulator in emu\.
cd /d "%~dp0"
if not exist emu\fm1-live.exe (echo No emu\fm1-live.exe: run  wsl -- bash tools/setup_emu.sh & pause & exit /b 1)
if not exist fw\build\SY1.fwsc (echo No fw\build\SY1.fwsc: build it first, see README.md & pause & exit /b 1)
if not exist out mkdir out
if "%1"=="fresh" del out\play_flash.bin 2>nul
rem a new build goes into the flash file, with what SAVE kept
python tools\emu_flash.py
if errorlevel 1 (pause & exit /b 1)
echo.
echo  SY1 on the emulated FM-1 (close the window or press Esc to quit)
echo  Space plays / stops. Mouse: click keys and buttons; drag or scroll a knob. MASTER is the volume.
echo.
emu\fm1-live.exe --fwsc fw\build\SY1.fwsc --flash out\play_flash.bin
if errorlevel 1 pause
