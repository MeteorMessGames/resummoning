# Original data formats (v1.2)

**Rule: nothing from the game ships with this project.** The player supplies
their own game folder. That covers the data files, and also text and tables
held inside `CODE.1` and `CODE.2`, which are read from the player's copy at
run time. MT-32 ROMs are supplied by the player too.

All numbers are little-endian.

## RESOURCE, TEXT
`u32 count`, `u32 offset[count]`, then the entries. An entry ends where the
next begins.

**TEXT** entries are NUL-terminated, each byte XOR 0xDA.

**RESOURCE** entries: `"EH"`, `u8 type`, `u16 header_size`, header, body.

| type | header | content |
|---|---|---|
| 1 | 7 bytes | images |
| 2 | 0x87 bytes | fonts: 128 character widths, then an image header; one frame per character |
| 3 | 0x18 bytes | not decoded yet |

Image header: `u16 frames`, `u8 height`, `u8 width/8`, `u8 transparent colour`
(0xFF = opaque), `u8 encoding`, `u8 0`. Pixels are 8-bit, frame after frame.
Full screens are stored as 200 frames of 320x1, or 160 tiles of 8x50.

Encodings (`CODE.2` 1b78:238c):
- 0: raw
- 1: PackBits-style runs. `n >= 0`: copy n+1 bytes; `n < 0`: repeat next byte 1-n times
- 3: LZSS, 4 KB window filled with 0xFE, first write at 0xFEE. Flag bits LSB
  first, 1 = literal. A match is `lo`, `hi<<4 | len-3`

## COLORS
One byte (0x80), then eight 256-colour palettes of 6-bit RGB. The game uses the first.

## LEVELS
Same archive layout; 41 levels. Each level:
- `u8 height`, `u8 width`, then 32 `u16` art numbers. The first six are walls,
  floor, stairs/pits, gates, plates and doorways, relative to the tile art base
  from INIT. Words 6-9 are the wall decoration sets.
- `height * width` tile bytes. 0x00-0x0E walls, 0x17-0x28 floor kinds, 0xFF rock.
- Square records until row or column is 0xFF: `row, col, n, n item bytes, flag (1: a pillar stands here),
  type`, then 0-5 bytes by type (table in `src/level.c`).
- Two blocks, each `u16 length` + data: sign texts (NUL-separated), then scripts
  (each a count, then that many 5-byte commands).

All 41 levels parse to the last byte.

### Square records
An item that follows a container goes inside it if it fits, else it is lost.

| type | meaning | extra bytes |
|---|---|---|
| 1 | wall decoration | picture set and frame as decimal digits |
| 2 | rune | not used |
| 3 | portal (tile 0x24) | flags (0x80 active, 4 second target), row step x2, column step x2 |
| 4 | gate | state: bits 0-2 position (4 open), 8 opening, 0x10 moving, 0x20 Kano opens it, 0x40 along columns |
| 6 | boulder | state (0 at rest, 1 rolls until it hits something, 2 rolls to and fro), direction 0-3 |
| 7 | mechanism | kind, inactive, wanted item or weight, script on, script off |
| 8 | way to another level | look (0 ladder up, 1 ladder down, 2 closed pit, 3 pit, 4 archway), level, row, column |
| 9 | character or monster | id |
| 10 | altar | 1 byte |
| 11 | sign | text number |

Mechanism tiles: 0x17/0x18 key/coin slot, 0x19/0x1A lever, 0x1F/0x20 pressure
plate up/down. The hero, monsters and boulders weigh 100 on a plate.

### Script commands
`op, row, col, a, b`. 0 on, 1 off, 2 toggle (gates, portals, pits, mechanisms);
3 set script a of a mechanism to b; 4 change sign text; 5-7 boulders, named by the square they started on (5 roll to and fro, 6 roll once, 7 stop; a is a facing); 8 shoot an
item (no level uses it); 9 cast spell a in direction b; 10 set a mechanism's wanted value; 11 create item a. Script 255 is none.

## OBJECTS
`u16 count`, `u16 first name in TEXT`, then 15 bytes each: 0 size (low 4 bits),
1 name, 2 weight in half kilograms, 4-5 what each attack does, 6-7 damage, 3 container (low 4 bits + 1 slots, high 4 bits largest size),
8 recovery after each attack (high 4 bits first, low 4 second), 9 uses, 10 icon, 11 picture when worn or held (low 7 bits), 12 effect when used, 13 kind (0x40 weapon, 0x80 two-handed; low 6 bits: 0 head, 1 body,
2 feet, 3 gloves, 4 quiver, 5 neck, 7 arrow), 14 parchment page. Pictures are the INIT
bases in words 3 (pack) and 5 (floor) plus the icon number.

## NPC
`u16 count` (127), then 16 bytes for each kind of creature or person:

| byte | meaning |
|---|---|
| 0 | 0 for a kind ("a skeleton"), else somebody with a name |
| 2, 3 | health: byte 2 x 4, plus byte 3 ten-sided dice |
| 4 | armour |
| 5 | added to its attack roll |
| 6 | way it faces at first |
| 7 | picture, added to the INIT base for NPCs |
| 8 | how it is animated; 100 to 104 only stand there (people) |
| 9 | damage dice |
| 10 | agility |
| 11 | clock ticks between turns |
| 12 | spell |
| 13 | weapon class it is weak to |
| 14-15 | flags: 4 peaceful, 0x10 leaves a body, 0x40 poisons, 0x80 bumps, 0x100 hostile, 0x200 flies, 0x400 immune, 0x800 gaze, 0x1000 never leaves, 0x2000 fireproof, 0x4000 grounded, 0x8000 cannot be poisoned |

Byte 0 is also the number of the script in INTERACT, byte 1 the portrait; flag 8 can be talked to.
The original changes flags in memory: 1 met before, 2 dead, and clears 8 for those who turn hostile.

## KEYWORDS
`u16 count` (254), `u16` offsets, then words ending in 0, sorted. The last is only an end mark.
The hero's question for word k is TEXT entry (count of TEXT - 2 - k); it may be empty.

## INTERACT
`u16 count` (84), `u16` TEXT number of line 0 (370), `u32` offsets. Each entry: name (20 bytes), `u16` size, then `i16` codes.
A rule is -2, test, numbers, -4, -3, actions, -4. The script ends with -1. The first rule that holds is followed.
Tests: 4 first meeting, 5 start, 6 one of these words, 7 stop looking, 8 has these items, 9 variable a > b, 10 a = b, 11 a < b,
12 creature kind dead, 13 health full, 14 at least n coins, 15 slot empty, 16 slot holds item type, 17 always.
Actions: 18 say, 19 offer a word, 20 take an item, 21 end, 22 set variable, 23 add one, 24 give, 25 this person vanishes, 26 heal,
27 clear the words, 28 printer, 29 effect (6: then travel to level 37), 30 turn hostile, 31 run a script of the level, 33 the ending,
34 to 37 and 45, 46 the disk menu's, 38 picture, 39 say with another portrait, 40 go to rule n, 41 give a container with up to 5 things,
42 travel back, 43 show a spell's signs (200 and up: one sign), 44 new portrait.
In a line `@` is the hero's name, `*` marks a word to ask about, `!` first turns the portrait into picture 49.

## INIT (3210 bytes)
Starts with `u16` art bases (word 3 pack icons, 4 worn gear, 5 floor items, 6 portraits,
8 parchment pages, 9 hero, 11 tiles, 12 NPC, 13 decorations). At 0x1D: y, x on the figure for each worn picture.
At 0x1EF: 254 shades for the marbled gems.
At 0x44F: 4 x 96 x 4 bytes, where held things go: layer, frame, dy, dx. The block is (hand, + 2 if the picture number
is over 0xB) ^ 1, the entry in it the hero's frame.
Spells are numbered class * 10 + n (wizardry, sorcery, enchantry, healing). At 0xA4F: 40 costs.
At 0xA77: 40 x 3 dice (count, sides, sides per skill). At 0xAEF: 40 x 9 letters, the hand signs.
The last 51 bytes: 16 direction steps, 11 unknown, 20 wall edge flags, then
start level, row, column, and one unused byte.

## SAVES/D2nn.SAV
The original's saves; read by `src/ogsave.c`, never written. Pieces of the game's memory, one after the other:

| what | size |
|---|---|
| text header | 0x100 |
| name of the save | 0x32 |
| `u16` levels visited + 1, then for each: `u16` level, `u32` length, memory 0x2347-0x6D28 for that level; ends with 0xFFFF | 18920 each |
| memory 0x1832-0x6D28: the present, with the level the hero is on (newer than its copy above) | 0x54F7 |
| memory 0x6D29-0x704E: the hero | 0x326 |
| items: 2000 x type, `u16` first thing inside or uses left, `u16` next item; type 0xFF is free | 10000 |

Main addresses: 0x183E `u32` time played (109 clock ticks each), 0x1842 timers of spells and runes, 0x1863 conversation variables (98 bytes), 0x18C9 NPC records, 0x20F1 where to travel back to, 0x6D29 the hero's name, 0x2131 things falling to
other levels (5 bytes: item, level, row, column), 0x2325 the hero and 0x2347 up to 99 creatures (0x22 bytes: x, y, +8 items, +10 what it is:
2 creature, 3 flying, 4 boulder, 5 pillar, 6 ladder, 7 sign, 8 magic wall, 9 gateway; +0x12 flags, +0x16 frame, +0x17 direction, +0x18 kind,
+0x1E health), 0x306D their number, 0x306E squares (hash table, 647 x row, column, flags, first item, value), 0x3F98 level,
0x3F99 tiles, 0x4F99 light (0x80 seen before), 0x5FDC mechanisms, 0x6154 gates, 0x6362 links, 0x6D47 magic skills,
0x6D4B weapon skills, 0x6D4F experience level from 0, 0x6D70 experience, 0x6D78 health and points, 0x6D82 attributes,
0x6D95 40 spells of 14 bytes (memorised, cost, 3 dice, signs), 0x6FD3 pack (20 shelves, figure, then an open container), 0x7026 row, column.

## Tables inside CODE.2
DS:0 is at file offset 0x25660. Wall reshaping: DS:0578 (3x15), DS:05A5 (18x10),
DS:0659 (13).
DS:082E spell on each parchment page. DS:0758 Liquify pairs (item, potion).
DS:0ACE 12 x u16: hand signs that need a pause before the next.

## F: faces and ready-made heroes

`u16 faces` (42), `u16` first portrait (0), `u16` 49, `u16 ready` (3). Then 8 bytes for each face: looks the other way, four hair
colours (they replace 0xE0 to 0xE3 in the hero's pictures), the face after a change of shape, the face somebody else with this
portrait gets, woman. Then 35 bytes for each ready-made hero: name (26), face, six attributes, magic, weapon.
In a save the hero's are at 0x6FCB (face), 0x6FCD (second), 0x6FCF (somebody else's), 0x6FD1 (bit 0 turned, bit 1 woman) and
0x7037 (four colours, then the second face's four).
