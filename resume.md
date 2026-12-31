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

## Where things stand
Done: data readers, drawing, walking, doors, levers, plates, items, containers, worn gear, magic,
the character panel, map, saves, Modern/Classic switch, monsters and fighting.

**Git state:** the last commit is `9ed689e` (magic). **Monsters and combat, and these documents, are
not committed yet**: `src/monsters.c`, `src/monsters.h` and changes across `src/` and `tests/`.
Run `git status` to see whether that is still so. The builds on the owner's other machines are
also from before combat.

**Do this first:** on 2026-12-31 the owner was shown the mockup and asked: commit combat and these
documents, push them to the private MeteorMessGames/resummoning repository, and put the new build on
the Windows desktop and the laptop? The answer was "after i clear gonna clear now", so it was left for
the next chat. Nothing of it has been done. When the owner says to go on, do all of it (steps in
`work/local-notes.md`), then replace this paragraph.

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

## Next steps, in order
1. Commit, push and deliver combat, as above.
2. Try on screen what has only been tested as rules or not at all: bows, throwing, attack spells and
   wands on monsters, monsters that cast, a kill and its loot, dying in Classic. The Windows
   build fights fine under Wine; it has not been tried on real Windows since combat went in.
3. **Conversations** (`INTERACT`, `KEYWORDS`, people): not started, file formats not decoded.
   Until then clicking a person says talking is not in yet, and the Kano Parchment that Otto gives
   lies on the floor in front of them (`magic_give_kano` in `src/magic.c`; remove it then).
4. Character creation (now everyone starts as the same beginning sorcerer).
5. Loading the original's saves, sound and music, intro, ending, then MT-32. See `docs/plan.md`.

## Known gaps
- Powers of enchanted worn gear (amulets, Boots of Speed and so on, effects 128 and up) do nothing
  apart from their armour value.
- WarMonger does not grow further after it appears.
- Gaze attacks (creature flag 0x800) are missing.
- Starting with skill 1 in blades is a guess; character creation will settle it.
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
level 1 row 22 column 27 is beside Isadore.

## Working habits that paid off
- Take rules, numbers and timing from the original's code, never from memory. Early guesses about
  item effects were wrong. `docs/architecture.md` says how to look things up.
- Look at real frames before calling something done; a still-looking fight turned out to be a run
  of misses that Modern did not show.
- Commit as MeteorMessGames with the no-reply address already set in this repository. Another
  account is the active `gh` login, so push with
  `GH_TOKEN=$(gh auth token --user MeteorMessGames) git push`.
