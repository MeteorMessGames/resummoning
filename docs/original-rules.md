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
becomes WarMonger (100) after 250 damage.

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

66 is not certain (it may open doors). 128 and up are powers of worn gear, not in the port yet.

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
