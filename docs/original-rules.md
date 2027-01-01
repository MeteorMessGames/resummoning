# How the original behaves

Taken from the code and data of v1.2 unless a line says otherwise. The port's own source is the
full account; this is what was hard to find.

## Places
32 units to a square, x down the rows, y along the columns. A thing at (x, y) is drawn with its
corner at screen (y - x + 16, (x + y) / 2). The hero in the middle of a square is at
(row * 32 + 8, col * 32 - 8). Creature positions were checked against DOSBox to the pixel.

## Time
- The rules clock (`world_tick`) runs 9 times a second. A "beat" is 109 clock ticks of the original,
  about six seconds. The original only notices death on a beat; Modern notices at once.
- The original's clock is the PC's own, 18.2 ticks a second. Everything that moves has a delay in those ticks:
  creatures NPC byte 11, spell bolts and thrown things 1, and the hero as follows (`hero_delay`, CODE.2 1f74:19bd):
  5; -1 with agility 15 or more, or + (10 - agility) under 10; -1 sandals, -2 boots, -2 Shield of Swiftness;
  -1 Swiftness; -1 battle rage; + (10 - endurance) / 2 + 1 with endurance under 10; never less than 1.
- Load: under strength in half kilograms gives agility +1. From strength * 5 kg up, n = 1 more for each further 10 kg:
  agility - n and delay + n + 1.
- The panel (CODE.2 1f74:6ec8) shows a changed attribute as now, dot, normal. The font has digits for raised from
  character 1 and for lowered from 11; the dot is '$'. DS:6d82 holds the values now, DS:6d88 the normal ones.
- The hero walks 8 pixels each turn. Attack recovery, casting and poison also go by the hero's turns.
- Checked: two of the original's saves hold 5, -2, -1 (delay 2), and filmed in DOSBox both take a step every 0.11 s.
- Classic gives back spell points at the original's pace, a quarter of Modern's.

## Creatures
- 1,350 placed in the 41 levels, at most 70 on one; 93 of them are bodies.
- NPC byte 8 of 100 to 104 marks people, who only stand and move a little: 100 still; 101 and 102 now and then; 103 swaps two
  pictures; 104 picks any of four.
- Kind 121 is the hero's reflection: hurting it hurts the hero. Kind 49 is only hurt by the full 3000.
- Kill message is TEXT 0xAA + kind, or a general one.

## Hitting
The hero needs 12 or more on:
(agility - creature's agility) / 2 + 1 + d20 + (accuracy - 12) / 2 + weapon skill - 1,
plus endurance - 10 when endurance is under 10, +1 enchanted weapons, +4 rage, +4 from behind.

Damage is the weapon's dice (2d2 bare hands), + skill, doubled from behind, half again in a rage,
a quarter more with the weapon class the creature is weak to, + strength - 10, less its armour.

- Recovery after a swing is 3 * (n + 3) of the hero's turns, n from OBJECTS byte 8 (high half first attack,
  low half second). Bare hands 6, throwing 15. Two-handed weapons tie up both hands.
- Swinging tires the hero by the weapon's weight / 8.
- Attack actions in OBJECTS bytes 4 and 5: 9 and 10 use the item up; 11 to 20 work its effect for a charge;
  110 thrust; 120 bow; others swing. 255 is no attack.

## Wear
New weapons last weight * 250 (kind 10: 6000), body armour 7500, others OBJECTS byte 9. Types 99, 100 and
191 last for ever (30000). Special weapons 114 to 123 hold spell charges. The Rusted Blade (99)
becomes WarMonger (100) after 250 damage. A hit takes three times its damage off (1f74:317a). The only text about it is 0x8A,
"Your %s breaks", on the one message line, so the next message takes its place; Modern holds it for its full time.

## Item effects (OBJECTS byte 12)
| Effect | Does |
|---|---|
| 18 | slay: 2000 damage to generic creatures close by |
| 20 | Odin: a random attribute up or down 1, or half the time a change of sex |
| 27 | any object |
| 29, 40, 70 | heal 6d6, 5d10, 4d20 |
| 33 | freeze creatures for 200 of the original's clock ticks (18 a second) |
| 68 | rest 1d3 |
| 69 | full health |
| 72 to 74 | weapon books |
| 77 | come back to life once |
| 92 | lightning, with the weapon's second dice |
| 93 | battle rage |

66 is not certain (it may open doors). 128 and up are powers of worn gear, below.

## Keys
CODE.2 0048:02e1, a jump for each key. What the port does with them is in `README.md`.
- Modifiers are looked up as 4 Alt, 3 Shift, 8 Ctrl. `/` character line, with Alt level, row, column. Alt+T the clock
  (12-hour, midnight is 0), Ctrl+T "Active for", which is kept in the save. Checked in DOSBox.
- `[` and `]` go all the way, and back to the last place when already there. `-` and `=` move 8 lines, with Shift all the way.
- A, S, W the green gem; with Alt, A ends the game and asks first; C talks to the nearest, Alt+C centres the view.
- Space swaps the arrows between the hero and the pack (0048:f130); Enter takes and puts down, D drops.
- Middle button is key 1. Right button (0048:eaea) picks up or stows, or picks another spell on a gem.
- The number of weapons with a second attack grows with skill: 13 for a beginner, 21 at skill 9.

## Conversations
CODE.2 0048:922b, checked in DOSBox. The script language is in `formats.md`; `src/talk.c` runs it.
- C or a click talks to the nearest person or sign in view, with no limit on distance. Time stands still meanwhile.
- First the rules for a start run, then the hero picks one of up to six words, or types any. Only the first four letters count.
- A red word clicked in a speech, or its capital letter, is asked at once. Only the last speech of an answer counts.
- Escape stops the answer where it is: what would have been given after it is lost. (Modern finishes it.)
- Somebody turned hostile, and everybody of their kind, no longer talks (0048:62bf).
- The Rusted Blade speaks at the first damage it does and changes at the first blow after 250; WarMonger then speaks and
  grows after every 1000, eight times (0048:b3ce, b481). Breaking the Decanter ends Balthazar on that level (0048:ce15).

## Skulls
CODE.2 0048:0831, checked in DOSBox. Font 0 (8x12), centred in 320, first line at 51, 13 apart, straight over the dungeon.
Lines are the length divided by (width / 320 + 1), stretched to the next space, or cut at the last one if too wide.

## Gateway
Read from the code, not compared in DOSBox. CODE.2 1f74:1226 (allowed?), 0e8a (cast), 0048:44f3 (walked into), c7c1 (pictures), 44d5 (back).
- Needs a tile 0x17 to 0x23 on the square ahead, else TEXT 0x6F and nothing is spent. Casting gives 5 sorcery practice, removes any
  older gateway, then fails with 0x6F if anybody, a body, a boulder, a sign or the like is in the way.
- It stands at (row * 32 - 8, col * 32 - 24), box { 42, 8, 10, 16 } in the terms of `src/rocks.c`. Picture 60, a step every 9 clock
  ticks: 0, 1, 2, 1. It does not wear off, but goes when the hero leaves the level.
- Walking into it keeps level, row and column as the place to be sent back to (`Story.home`) and leads to level 30, row 60, column 26.
  The way back is conversation action 42, which `src/talk.c` already does.

## Powers of worn gear
Read from the code, not compared in DOSBox. In the port (`src/gear.c`; 207 in `src/world.c`). CODE.2 1f74:1d06 puts on, 230e takes off (effect - 128).
Any of the figure's eight slots counts, the hands too (1f74:43c3). Flags are in DS:6fd1.

| Effect | Does |
|---|---|
| 140, 141 | damage to the hero less a quarter, less four tenths; before armour, at least 1 |
| 142 | creatures hit 4 worse, and for a quarter less unless they rolled 20 |
| 143 | levitation: no weight on plates, no pits, portals or harmful floors; drawn 4 pixels higher |
| 144, 159 | missile skill + 3, axe skill + 2 |
| 151, 204 | each of the hero's turns, 1 in 30: 2d2 health, 2d2 spell points |
| 176 to 193 | attribute (n - 176) / 3 up by (n - 176) % 3 + 1; the normal value stays |
| 195 | + 2 to hit and to damage |
| 199 | as the Invisibility spell; both leave only the feet drawn (1f74:2d13) |
| 207 | no harm from burning floors |
| 219 | protects from gazes |

Worn 139, 143, 150, 151, 176 to 193, 199 and 204 lose a use every beat and vanish at 0 (1f74:4086, TEXT 0x32); 0 to begin with lasts for ever.

## Gaze
CODE.2 0048:b8b5: when a creature with flag 0x800 (kind 84, all 22 on level 5) attacks, hit or miss, the hero dies at once without
effect 219. Coming back to life once does not help.

## Harmful floors
Read from the code, not compared in DOSBox. CODE.2 0048:4697 (each 8 units walked, for rows and columns apart) and 0c5c (each beat); the
kind of level is header word 11. Levitation keeps the hero from all of it.
- Kind 2 (level 28): tiles 0x1B to 0x1E burn for 2d2 at each step, and any square on each beat, unless effect 207. It is fire damage.
- Kind 1: tile 0x1D hurts for 1 at each step and creatures keep off it (levels 8, 9, 21, 24); 0x1E takes a spell point (15, 21).
- Sewage (floor picture 0x1B, levels 33 to 35): tiles 0x1B to 0x1E are 1 to 4 deep. The hero sinks by DS:0794 pixels and loses feet, legs, body
  and head from sight (1f74:2d13). From 3 on no weapon, throw or spell works, only bare hands (TEXT 0x70 to 0x73). At 4 one step in four and
  each beat hurt for 1. What falls in is lost, except on a plate; the hero may not drop things (0048:4b45, TEXT 0x72).
- Up a ladder (0048:4476) and down stairs the right way (47c4) a picture plays first (27b6:3803): 24 steps of 5 ticks, no hands if the hero is
  invisible.
- An open pit does 4d5 to whoever falls in. Stairs down (0x25) do too, unless the hero comes facing right, down and right, or down.

## Spheres and seals
Read from the code, not compared in DOSBox.
- Gate states 5, 6 and 7 are the barriers on level 16. Only a thrown sphere of its own kind, once activated (201, 203, 205), removes one; both are
  gone, with sparks (CODE.2 0048:2cee, 1f74:2bda). Any other sphere lands as usual.
- The altar (tile 0x28, level 5) uses up a seal (192 to 197) the hero drops on it and keeps a bit for each in the square's value. With all six the
  wall behind opens (end of 0048:4b45), with a picture (27b6:20bf).

## Boulders and pillars
CODE.2 0048:c5fe (rolling), c5a7 (start), c491 (the hero's push), aa1b (pillars), 45f8 (plates, portals, pits); pushing checked in DOSBox.
- A boulder moves 8 units every 4 clock ticks. Walking into one along a row or column sends it off; it stops at the first thing it
  meets and passes the push on to another boulder. Some roll to and fro for ever.
- What stops one takes 3d4. Walking against a rolling one takes 2d3. Kano starts one too; other spells and missiles are lost on it.
- Pillars (the level's flag byte) slide with the hero, 3 clock ticks slower a step, and tire them.
- Both weigh 100 on a plate, a boulder only once it has moved. Pits, ladders down, closing gates and a portal onto something destroy them.
- Trap spells (script command 9) do 6d10.

## Hero
- Level titles are TEXT 0x15 to 0x20, Wayfarer to Vanquisher. Level 2 needs 500 experience; a weapon
  skill's first goal is 10 points of practice.
- Pictures: attack steps 6, 7 and 8. Worn helmets and bodies are the hero picture base + OBJECTS byte 11;
  held things are picture 963 + byte 11 - 1, placed by a table in INIT (see `formats.md`).
- Missile pictures are 963 + 39 to 45 for types 103, 104, 117, 109, 153, 152 and 151; other thrown things
  use their floor picture. The picture for a direction is (direction + 1) & 7.

## Port decisions, not the original's
- "miss" over a monster, names and health bars, and the death box.
- Modern steps over bodies; Classic pushes them, as the original does.
- Creatures that carry quest items drop them.

## Pictures and talks begun by things
Read from the code, not compared in DOSBox. The pictures are 16 programs in segment 27b6; `src/effects.c` names each one's address.
- Conversation action 29 shows picture n over the person talking. 3 ghost, 4 Dunstan, 6 gates, 7 Steelsmiter, 10 Rukn, 11 Honorah, 13 Kern, 14 Murchad, 15 Padrake.
- 1f74:1a20: object effect 81 calls Rukn (the bottle goes once variable 19 says he has granted the wish), 82 WarMonger, 83 to 90 the skulls.
  The palimpsest (34) does nothing on level 19 and on levels 33 to 35 the hero only says so.
- 1f74:1034, spell 19: a half of the Staff (216, 217) in each hand becomes 218, with 20 sorcery practice, picture 9, variable 32 = 1; Shadow Weaver speaks.
- 1f74:225f, the Staff (94): needs in a hand 247 (variable 32 = 4, ending F), 100 (5, G) or 89 (3, E), else TEXT 0x8E. Shadow Weaver speaks, then 0048:000b
  leaves for the endings in CODE.1. After G the original comes back to CODE.2 as 'Z': what the hands held is gone, level script 0x27
  opens two ways out, objects 188, 189 and 41 lie at row 21, column 31, Shadow Weaver is gone, 600000 experience, variable 34 = 1, and the
  palimpsest speaks (125). From then on each arrival through a teleporter starts talk 126 (0048:c281). It wants 188 on the body, 189 on the
  head and 41 on the feet; then action 33 (1f74:6929) shows The End and never comes back. Otherwise variable 33 = 1, which nothing clears: that
  game can no longer be won.
- The endings (CODE.1 0048:bacf; E a01d, F ac34, G b4a2) use the eighth set of colours in COLORS. Their lettering is moved from colours 50 to c0
  first (5df4). The time meant for reading the line at the end of a battle (961a) never passes, a mistake. Steps: `src/ending.c`.
