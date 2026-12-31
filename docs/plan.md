# Plan

| Step | State |
|---|---|
| 1. Private repository | done |
| 2. Game data kept out of git | done |
| 3. Tools: Node, JDK, Ghidra, REA in `tools/` | done |
| 4. Reference copy of the original in DOSBox | done |
| 5. Decompile and map the code | done as needed; `CODE.2` best known, `CODE.1` and `V` little |
| 6. Data readers | RESOURCE, TEXT, COLORS, LEVELS, OBJECTS, NPC, INIT done; INTERACT, KEYWORDS, saves, sounds left |
| 7. First playable on Windows | done |
| 8. Full game | see below |
| 9. Modern controls | mostly done; key rebinding left |
| 10. Modern interface | map, labels, menu, quick and auto saves done; resizable layout and more settings left |
| 11. MT-32 music through Munt (LGPL), if the player supplies the ROMs; AdLib otherwise | not started |

## Step 8
- [x] Objects, gates, plates, levers, containers, signs
- [x] Magic: parchments, memorising, casting, runes, potions
- [x] Monsters and combat: rules done and tested; see `resume.md` for what is left to try and approve
- [ ] Conversations and people
- [ ] Character creation
- [ ] Loading the original's saves (`*.SAV`)
- [ ] Sound and music
- [ ] Intro and ending

## Done means
The game can be finished from start to end in the Windows build, then in the Linux build.
Each system is compared with the original in DOSBox or its code.

## Decided
- Windows first, then Linux. Handhelds are not planned.
- Faithful rules, with conveniences as options; Modern is the default mode.
- New saves go in the user folder, never the game folder.
