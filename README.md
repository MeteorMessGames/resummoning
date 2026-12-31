# Resummoning

A native port of *The Summoning* (Event Horizon Software / SSI, 1992), with
modern controls and interface. Windows first, then Linux.

This repository contains no game data. You need your own copy of the original
game (v1.2); the port reads its files directly.

Status: early. You can explore the dungeon: archways, ladders, pits, gates,
levers, pressure plates, key slots, signs, items and containers work, and the
game saves. There are no monsters, characters, combat, magic, equipment or
sound yet. Things that monsters should carry lie on the floor for now.

## Controls
- Move: WASD, arrow keys or numpad, or click (or hold) on the floor. Hold Shift to run.
- Use or pick up: click it, or E for the nearest thing. Hold Alt to label everything in view.
- Pack: I. Drag to rearrange, drag onto a container to put away, drag outside to
  drop, right-click a container to empty it.
- Save: F5. Load: F9. The game also saves when you change level or quit.
- Zoom: mouse wheel. Map: Tab or M. Full screen: F11 or Alt+Enter. Menu: Esc

The menu switches between **Modern** and **Classic**. Classic moves in the
original's 8-pixel steps with its camera, shows as much of the dungeon as the original did, and
has no running, zoom, map or labels.

Saves and settings are kept in your user folder (`%APPDATA%\Resummoning` on
Windows, `~/.local/share/Resummoning` on Linux). Your game folder is never changed.

## Build
Needs CMake and SDL2. For Windows, from Linux with MinGW-w64 and the SDL2 MinGW
development files in `tools/sdl2-win`:

    cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/mingw64.cmake
    cmake --build build-win

Put `SDL2.dll` beside `resummoning.exe`. It uses a `SUMMON` folder
beside it if there is one, and otherwise asks for your game folder once.

The interface font is DejaVu Sans Bold; its licence is in `assets/DEJAVU-LICENSE.txt`.

Tests: `test_world <game folder>` plays the rules without a window, and
`test_archive <game folder>` reads every picture and text.
