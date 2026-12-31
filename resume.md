# Resume here

Everything a new chat needs to carry on with this project. Read this first, then the
files it points to when they matter. Last updated 2026-12-31.

## What this is
**Resummoning**: a native port of *The Summoning* (Event Horizon / SSI, 1992, v1.2) in C11 and
SDL2, rebuilt from the original's code. The player supplies their own game folder. It should
play like the original but feel right today: **Modern** mode is the default, **Classic** is a
switch that puts the original's behaviour back.

| File | What it holds |
|---|---|
| `README.md` | For players: status, controls, how to build |
| `docs/plan.md` | The steps, what is done, what is left |
| `docs/architecture.md` | How the source is laid out, how to test and debug |
| `docs/original-rules.md` | How the original behaves, taken from its code: fighting, creatures, timing |
| `docs/formats.md` | The original's data files |
| `work/local-notes.md` | This computer only, not in git: the other machines, delivery steps, MT-32 ROMs, mockup link |

## Rules from the owner (do not break these)
1. **No game data in git or in the program.** No art, text, saves, manual, decompiler output or
   MT-32 ROMs. Everything is read from the player's copy at run time. `SUMMON/` is never changed.
2. **Mockups first.** Before adding or changing anything the player sees, make an artifact mockup
   and let the owner look. A mockup is **exactly what would ship**: real screenshots of the port
   running with the real game files, never sketches or stand-in art. Build it locally, capture it,
   show it, and commit or deliver only after a yes.
3. **Every feature has both modes.** Classic does what the original did, checked against its code.
   Modern adds conveniences on top. The game's rules are the same in both.
4. **Some form of the original stone panel stays in both modes.**
5. Windows first, then Linux. The repository is private, under MeteorMessGames.
6. MT-32 music is offered if the player supplies the ROMs.
7. Old saves must keep loading (ours, and in the end the original's).
8. Say plainly what does not work yet.
9. **Everything moves at the original's speed, by the stats.** No running for players; only `TEST_BUILD` has it.

## Where things stand
Done: data readers, drawing, walking, doors, levers, plates, items, containers, worn gear, magic,
the character panel, map, saves, the original's saves, Modern/Classic switch, monsters and fighting, conversations.

**Git state:** everything up to character creation is committed and pushed. Conversations and Classic's Y/N question were
the last delivered, to the Windows desktop and the laptop on 2026-12-31. It has not been started there yet; the older builds are kept beside it.
No mockup is waiting for an answer.

The mockup (link in `work/local-notes.md`) has seven real frames. The owner asked for the roll text in
Modern too; it is in.

What the combat visuals are:
- Both modes: the original's red star with the damage; roll text on the panel; the hero drawn with
  the gear they wear; sword on the panel turns red as health falls; attack buttons darken while
  recovering; health, armour and level title on the blue gem; the green gem steps through
  attributes, magic skills and weapon skills.
- Modern only: name and health bar over the target, "miss" above a missed monster, names on hover,
  click a monster to walk up and keep fighting it (right-click for the second attack), hold Space
  to hit the closest, autosave every two minutes when safe.
- Both modes: keys 1 to 3 right hand, 4 to 6 left hand; the death box loads the newest save.

Since then: enemies glide between their moves in Modern with halfway walking pictures (mockup approved), the hero's
speed comes from the original's formula, spell bolts fly at the original's speed (they were half), and Shift to run is gone.
The panel's agility includes what the load does to it, as in the original (approved). A lowered attribute is red and a
raised one blue, with its normal value after it, as in the original. In Modern, pointing at one says why (approved).

Controls (approved): Modern fights with the mouse, aims throws with Q, has quick slots and shows keys on the gems; Classic
has exactly the original's keys. Code: `on_key`, `og_key`, `pack_key`, `on_button`, `fight_on`, `draw_aim`, `draw_keys` in
`src/main.c`. Quick slots are kept in the settings, by item type. Skulls speak in the original's large lettering (approved).

The port's own screens use the original's art and lettering (`src/frame.c`, approved): the menu is a paragraph with
underlined choices in Classic and a list in Modern, first letters work in both; the saves list, death box, parchment map,
labels, hints and quick slots follow the same style. The map no longer marks levers and keyholes, as in the original.

The original's saves load from the menu (`src/ogsave.c`, approved). Not carried over: boulders,
gateways, spells in the air. Writing the original's format is not planned.

Conversations (approved): `src/talk.c` runs the player's scripts, `World.talk` is the window to show and `World.story` what is
remembered and saved. Classic has the original's windows and word list. Modern keeps the last speech up with the topics, a line
to type on and Goodbye under it. A click on a person or C talks, in Modern also E beside them. Escape in Classic loses what
was still to be given, as in the original; Modern hands it over. The Rusted Blade, WarMonger and the Decanter speak by
themselves. In Classic, New game asks "Start a new game (Y/N) ?" in the original's red bar (approved).

Not tried on real Windows: Alt+F4 no longer closing the game, and the Sticky Keys question staying away.

## Next steps, in order
1. Fighting was tried on screen on Linux (bows, throwing, attack spells, wands, casters, loot, death in both modes).
   Not tried on real Windows since combat went in.
2. Left over from conversations (`src/talk.c`, the "Conversations" part of `src/main.c`; look approved): the pictures of the
   effects people cast (action 29), the ending, and talks that start by themselves other than the swords' and the Decanter's
   (palimpsest, Shadow Weaver, Guardian Swords, gear put on).
3. **Character creation: done**, approved by the owner on 2026-12-31. Not yet on the owner's computers.
   Classic is the original's council story and its Select Character sheet; Modern is one sheet. Same rules in both (`src/create.c`).
   Left out: the scenes that only play by themselves (the fortress before the council, ambush, battle, farewell, Watch Opening).

## Known gaps
- Powers of enchanted worn gear (amulets and so on, effects 128 and up) do nothing apart from their armour
  value and the speed that footwear and the Shield of Swiftness give.
- Gaze attacks (creature flag 0x800, kills unless the Mirror's power protects) are missing.
- Boulders and gateways are missing. Level scripts 5 to 9, which need them, do nothing.
- Starting skills are settled: 1 in the chosen weapon and 1 in the chosen magic, nothing else (CODE.2 1f74:5d88).
- An effect that swaps the hero to their second face and sex (1f74:6492) is missing; saves already hold both faces.
- In both modes the roll text names the damage before the hero's armour, so it can be higher than
  the number in the star.

## Quick start
```
cmake -S . -B build-linux && cmake --build build-linux
./build-linux/test_world SUMMON /tmp/t.save      # plays the rules, about 10 s; ends "all rules ok"
./build-linux/resummoning SUMMON                 # --classic, --at LEVEL ROW COL for testing
cmake --build build-win                          # Windows; first set-up is in README.md
```
`SUMMON/`, `tools/` (Ghidra, REA, JDK, Node, Windows SDL2) and `work/` (decompiled code, helper
scripts, DOSBox reference) are on this computer only and ignored by git. A fresh clone has none of
them: it needs a game folder to run or test, and the tools again to read more of the original.

Real screenshots for a mockup, from the project folder:
```
printf 'wait .3\nclick 705 320\nwait 3\nshot 1\n' | bash work/helpers/fight.sh m 83 k 3 15 51 1
```
That is mode (m or c), display number, name, level, row, column, wear armour (1 or 0) and
optionally health. Pictures go to `work/shots/`. Level 3 row 15 column 51 has three skeletons;
level 1 row 22 column 27 is beside Isadore. For any other place, creature, gear or conversation use the tools described in
`work/helpers/lab/README.md`.

## Working habits that paid off
- Take rules, numbers and timing from the original's code, never from memory. Early guesses about
  item effects were wrong. `docs/architecture.md` says how to look things up.
- Look at real frames before calling something done; a still-looking fight turned out to be a run
  of misses that Modern did not show.
- Commit as MeteorMessGames with the no-reply address already set in this repository. Another
  account is the active `gh` login, so push with
  `GH_TOKEN=$(gh auth token --user MeteorMessGames) git push`.
