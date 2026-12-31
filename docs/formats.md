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
| 2 | 0x87 bytes | fonts (not decoded yet) |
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
- Square records until row or column is 0xFF: `row, col, n, n item bytes, flag,
  type`, then 0-5 bytes by type (table in `src/level.c`).
- Two blocks, each `u16 length` + data. Not decoded yet.

All 41 levels parse to the last byte.

## INIT (3210 bytes)
Starts with `u16` art bases (word 9 hero, 11 tiles, 12 NPC, 13 decorations).
The last 51 bytes: 16 direction steps, 11 unknown, 20 wall edge flags, then
start level, row, column, and one unused byte.

## Tables inside CODE.2
DS:0 is at file offset 0x25660. Wall reshaping: DS:0578 (3x15), DS:05A5 (18x10),
DS:0659 (13).
