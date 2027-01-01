# Resummoning

A native port of *The Summoning* (Event Horizon Software / SSI, 1992), with
modern controls and interface. Windows first, then Linux.

This repository contains no game data. You need your own copy of the original
game (v1.2); the port reads its files directly.

Status: early. You can explore the dungeon: archways, ladders, pits, gates, levers, pressure
plates, key slots, signs, items, containers, boulders and worn gear work. Magic works, monsters fight and
can be fought, people talk, and the game saves. A new game starts by making a hero, and the
story can be brought to its end. There is no sound or intro yet.

## Controls
- Move: WASD (Modern), arrow keys or numpad, or click (or hold) on the floor. How fast you go depends on your
  agility, load, tiredness and footwear, as in the original.
- Use or pick up: click it, or E for the nearest thing. Hold Alt to label everything in view.
- Boulders: walk into one along the passage to send it rolling; in Modern also a click, or E beside it. Pillars slide when you
  walk against them with the keys.
- Spheres: throw an activated one at its barrier. Seals: stand on the altar and drop them; in Modern a click on it, or E beside it,
  sets all you carry. Esc, Space, Enter or a click skips the original's short scenes.
- Talk: click somebody, or C for the nearest person or sign in view (in Modern also E beside them). Any key or a click
  goes on; click a red word to ask about it, or press its first letter (Shift in Classic). Pick a topic with the arrows and
  Enter or the mouse, or type any word. Esc or the right button ends it; in Modern you still get what was being given.
- Character panel: `-` raises it, `+` lowers it, with Shift all the way; I or a click
  on the portrait does both. `[` raises it all the way and `]` lowers it; again puts it back. Its top edge can be dragged.
- Fight (Modern): hold the left button on a monster to walk up and keep hitting it, or the right button for the
  weapon's second attack; Space hits the closest. The middle button or R casts your last spell at the mouse.
  Hold Q to aim a throw from the right hand, Shift+Q from the left, and let go to throw; the right button cancels.
  A gold outline means you can hit it from here, "not in line" that a shot would miss. The gems show their keys.
- Quick slots (Modern): drag a potion, rune, food or weapon onto 7, 8, 9 or 0, then press the key. Right-click empties one.
- Keys 1 to 3 are the right hand's gold gems and 4 to 6
  the left hand's: two attacks and a throw. They work in both modes, as does clicking the gems.
- Classic has the original's keys: A, W and S change the green gem, the middle button is the right hand's first
  attack, the right button picks up, and Space lets the arrows, Enter and D work on the pack. Load from the menu.
- Items: drag them, or click to pick up and click to put down. Drop them on the
  figure to wear them, or outside the panel to leave them. Right-click wears, takes
  off, or empties a container. T takes what you stand on. The wheel shows more shelves.
- Spells: look at a parchment in your pack to learn its hand signs. F10 opens the
  memorising screen: make the signs (A to L, or click) and press Enter. In Modern you can
  just click a spell you know. F1 to F4 or a blue gem casts; Alt+F1 to F4 (or Shift in Modern) or right-click
  picks another spell. Click the green gem for your magic
  skills, and again for weapon skills.
- Runes, potions and food: right-click to use (Modern), or hold one and click its gold gem.
- `?` shows health, magic, load and armour; V the version; Alt+T the time; Ctrl+T how long you have played.
  Alt+A opens the menu at New game, Alt+Q at Save and quit.
- In the menu, letters work: in Classic those of the underlined words; in Modern L load, M mode, F fullscreen, N new game, Q quit,
  R resume. In Modern, W and S move up and down, and N only picks New game: press Enter to start it.
- Save and load: in the menu, as many named saves as the original (100). Modern shows each one's hero, level, time played and date, and can
  rename (R) and delete (Del) there. Classic has the original's disk options menu: S save, R restore, D delete, C change a name; like the
  original it replaces and deletes without asking.
- Quick save: F5. Quick load: F9 (Modern). The game also saves by itself when you change level or quit ("Autosave" in the list).
- Your saves from the original are at the end of the restore list. They are only read, never changed.
- Zoom: mouse wheel. Map: Tab or M. Full screen: F11 or Alt+Enter. Menu: Esc, O or the disk

The menu switches between **Modern** and **Classic**. Classic moves in the
original's 8-pixel steps with its camera, shows as much of the dungeon as the original did, and
has no zoom, map or labels. Its spell points
come back at the original's pace, a quarter of Modern's.

Saves and settings are kept in your user folder (`%APPDATA%\Resummoning` on
Windows, `~/.local/share/Resummoning` on Linux). Your game folder is never changed.

## Build
Needs CMake and SDL2. For Windows, from Linux with MinGW-w64 and the SDL2 MinGW
development files in `tools/sdl2-win`:

    cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/mingw64.cmake
    cmake --build build-win

Put `SDL2.dll` beside `resummoning.exe`. It uses a `SUMMON` folder
beside it if there is one, and otherwise asks for your game folder once.

In Modern, conversations can show your own portraits: put square 32-bit BMP pictures with
transparency in a `portraits` folder beside the program, `00.bmp` to `89.bmp`, 384 x 384 or larger.
The original's portrait is used wherever one is missing. No portraits come with this project.

The council story before a new hero can have painted pictures in the same way: a `story` folder beside the program with
`council.bmp`, `hall.bmp`, `arrive.bmp`, `offer.bmp`, `oath.bmp`, `khail.bmp` and `jairus.bmp`. They are used when all seven and the
portraits are there; otherwise the original's pictures are shown. Classic always shows the original's.

The stone panel, what the hero carries and wears, climbing and falling, the other framed story pictures and the endings can be
painted too: a `pictures` folder beside the program with 32-bit BMPs named `NUMBER-FRAME.bmp` after the original's pictures, 8
pixels to one of the original's. The panel is painted once its wall, `3-0.bmp`, is there, and an ending once every picture in it
is there; other single pictures that are missing show the original's. Classic always shows the original's. No pictures come with this project.
`sheet.bmp` in the same folder, 1920 x 1200, is the frame, glass and arrows of Modern's hero sheet; without it the original's are drawn.
`frame.bmp` and `saves.bmp`, 1920 x 1200 too, are the frames of Modern's menu and its list of saves.

Tests: `test_world <game folder>` plays the rules without a window, and
`test_archive <game folder>` reads every picture and text.

Working on it: start with `docs/architecture.md`.
