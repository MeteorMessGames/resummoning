# Resummoning

A native port of *The Summoning* (Event Horizon Software / SSI, 1992), with
modern controls and interface. Windows first, then Linux.

This repository contains no game data. You need your own copy of the original
game (v1.2); the port reads its files directly.

Status: early. You can walk around the original dungeon levels. There are no
items, monsters, doors, combat, magic, saves or sound yet.

## Controls
- Move: WASD, arrow keys or numpad, or click (or hold) on the floor. Hold Shift to run.
- Zoom: mouse wheel. Map: Tab or M. Full screen: F11 or Alt+Enter. Quit: Esc
- Page Up / Page Down: preview other levels (temporary)

## Build
Needs CMake and SDL2. For Windows, from Linux with MinGW-w64 and the SDL2 MinGW
development files in `tools/sdl2-win`:

    cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/mingw64.cmake
    cmake --build build-win

Put `SDL2.dll` beside `resummoning.exe`. It uses a `SUMMON` folder
beside it if there is one, and otherwise asks for your game folder once.
