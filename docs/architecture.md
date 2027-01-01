# How it is built

C11 and SDL2, no other libraries. The rules know nothing about windows, so they can be tested alone.

| File | Job |
|---|---|
| `src/archive.c` | RESOURCE and TEXT readers, image decoding |
| `src/level.c` | LEVELS reader, walkable squares |
| `src/game.c` | the player's game folder, drawing a level with the hero, creatures and items |
| `src/world.c` | rules: items, gates, plates, scripts, saves; `world_tick` is one step of the clock |
| `src/magic.c` | rules: spells, bolts, runes, potions |
| `src/monsters.c` | rules: creatures, fighting, armour, experience, missiles |
| `src/rocks.c` | rules: boulders and pillars, and the Gateway spell's gateway |
| `src/gear.c` | rules: what enchanted gear does while worn |
| `src/talk.c` | rules: runs the conversation scripts; `World.talk` is the window to show, `World.story` what is saved |
| `src/ogsave.c` | reads the original's saves (`docs/formats.md`) into a world |
| `src/saves.c` | the list of saves: `saveNN.sav`, `auto.sav`, `quick.sav` and the original's |
| `src/create.c` | making a hero: the rules, the story (both modes) and the sheet (Modern); draws and takes keys without a window |
| `src/tween.c` | halfway pictures for walking creatures, made from the player's art at run time (Modern) |
| `src/rules.h` | what the rules files share |
| `src/hud.c` | the original's stone panel, drawn into 320x200 pixels |
| `src/ui.c` | the item being carried, at any size |
| `src/letters.c` | the lettering of Modern's conversations: pen strokes drawn by hand after the original's, sharp at any size |
| `src/tall.c` | the large lettering, vines and pictures of the original's 320 by 400 screens, for `create.c` and `ending.c` |
| `src/ending.c` | the three endings and The End: each is worked out as a list of frames when it starts, then played |
| `src/effects.c` | the original's picture effects, drawn over the last view while the game waits: a fall, the altar, spheres, and what people do in conversations |
| `src/frame.c` | menus and boxes from the original's art: vine frame, black glass, blue outline |
| `src/main.c` | window, input, walking, routes, camera, menus, everything on screen |
| `tests/test_world.c` | plays the rules on the real levels, tests saves |
| `tests/test_archive.c` | reads every picture and text |
| `tests/shot.c`, `tests/match.c` | draw a level to a file; compare it with a DOSBox picture |

## Things to know
- `World` holds the whole game state and is what a save contains. The save format is `RESUM04`, with the
  seconds played, the size of `Story` and `Story` itself, then how many `Rock`s and the rocks (each missing in earlier 04 files);
  01 to 03 still load. Changing `World`, `Magic` or `Fight` needs a new version and an upgrade path,
  and `old_save` in the test makes old files to check it.
- The last 72 bytes of a save are its name and time (`SaveTail`); saves without them still load. `world_peek` reads only what a list shows.
- `Story` may grow at its end without a new version. `World.talk` is not saved: quitting ends the conversation first.
- `World.small_pack` is 1 in Classic. The rules use it where the modes differ.
- `World.say` is the message to show. `settle` in `main.c` passes it on; short ones go along the top
  of the panel, long ones in a box.
- `World.hx, hy` is the hero's exact place in the original's units; `stand` in `main.c` keeps it
  current. See Places in `original-rules.md`.
- Build for Windows too before calling a change done: its headers reserve names such as `near` and `far`.
- Modern slips round a wall's corner beside an opening (`round_corner` in `main.c`), up to half a square sideways; Classic stops.
- Classic moves in ticks; Modern moves smoothly with the same rules clock underneath. In `main.c`, `drawn` and `pose`
  give a creature's place and picture between its turns; the rules and hits use the real place.
- `world_tick` is two of the original's clock ticks. `hero_turn` runs every `hero_delay` clock ticks.
- `cmake -S . -B build-test -DTEST_BUILD=ON` makes a build where Shift runs. Never give that one to players.
- Text and tables held inside `CODE.1` and `CODE.2` are read from the player's copy, not typed in.

## Looking things up in the original
`work/re/clean1` and `clean2` hold the decompiled functions of `CODE.1` and `CODE.2`, one file per
function, named by linear address. In `work/helpers/`:

| Command | Does |
|---|---|
| `bash work/helpers/sq.sh a\|b OFFSET...` | prints functions; a is segment 0x48, b is segment 0xF74 |
| `bash work/helpers/xref.sh a\|b OFFSET` | lists who calls a function |
| `python3 work/helpers/dis.py seg48.txt START END` | assembly, for when the decompiler is wrong (`segf74.txt` for b) |
| `python3 work/helpers/sheet2.py out.png ID...` | shows pictures from RESOURCE by number |
| `bash work/helpers/fight.sh ...` | runs the port hidden, plays keys and clicks, saves screenshots |
| `bash work/dos/run_ref.sh OUTDIR` | the same for the original in DOSBox |

`work/helpers/lab/README.md` describes more: any scene on a hidden screen, scripts in words, saves, maps, DOSBox.

`work/helpers/manual.txt` is the text of the manual. Addresses: linear a is 0x10480 + offset, b is
0x1F740 + offset. In the `CODE.2` file, a is at 0x3880 + offset, b at 0x12B40 + offset, and data
DS:x at 0x25660 + x. Comments in the source such as `CODE.2 0048:362b` give the original function;
`1f74:` there is segment b.

## Memory checks
```
gcc -g -O1 -Wall -Wextra -fsanitize=address,undefined -o /tmp/tw tests/test_world.c \
  $(ls src/*.c | grep -v -e main.c -e ui.c) -lm && /tmp/tw SUMMON /tmp/t.save
```
