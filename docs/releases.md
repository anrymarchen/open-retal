# Which releases of the game work

Any program below with any `RETAL.00` and any `RETAL.01` below, mixed freely (C version, 2026-12-29).
Put the three files in `game/`. The program may be called `X.EXE` or `RETAL.EXE`.

| Program | Size | Notes |
|---|---|---|
| Floppy, `X.EXE` | 69,632 | the second DOS release; the one the notes' addresses are for |
| CD, `X.EXE` | 68,640 | the same build: 14 bytes differ, the rest of the length is filler |
| Floppy, April 1991, `X.EXE` | 68,640 | the same build again: 12 bytes differ from the CD's |
| March 1991, `RETAL.EXE` | 68,640 | an earlier build, everything moved; a copy changed to run from any folder also works |

| Data | `RETAL.00` | `RETAL.01` |
|---|---|---|
| Floppy and CD | 239,317 | 359,326 |
| March 1991 | 239,200 | 359,172 |

33 of the 35 entries in the data files are the same in both. The others:

- `RETAL.00` entry 15, the sound driver. In March 1991 it plays the effects on the PC speaker and
  only the music on the AdLib, and its commands have other numbers. The port follows whichever
  `RETAL.00` is there, so with the 1991 file the effects are beeps, as in that release.
- **The music is the same** (compared 2027-01-01: six songs, three minutes each, on AdLib and MT-32): every note, its start and its
  instrument. Two traces: the AdLib bass has vibrato only in the later one (41h for 01h, 1159), and in song 2 the MT-32's lead fades a little
  less at the end of the second part (18 notes, at most 4 steps of 127).
- `RETAL.01` entry 14, the Middle East: 22 pieces of scenery more in the later one. The missions'
  units are the same.

A data file with bytes added after its end (copied in whole disk blocks) works too. The 360,448 bytes
the owner's notes give for the CD's `RETAL.01` is most likely its size on disk: 359,326 in blocks of
4,096. The owner's own set (`BESTCOMB`) has it at 359,326.

The April 1991 floppy's data files are the same as the CD's, byte for byte, and so is the exoDOS copy's
March 1991 set. The `RETAL.01` with distorted end-of-game pictures in the owner's notes was most likely a
damaged copy; none of the supplied sets has it.

Most of the supplied programs had their copy protection removed (owner). Of the three copies of the later
build, the April 1991 one alone has a conditional jump at file offset 279h and a call at DDEFh that others
lack; nothing the port reads is near either.

### Garbled effects

Not a fault of the port. The effects depend only on entry 15 of `RETAL.00`, the sound driver, so the size
of that file tells which one a set has. The owner hears the same in DOSBox. The program and `RETAL.01` do not matter.

| `RETAL.00` | Effects | Sets in the owner's collection |
|---|---|---|
| 239,317 (April 1991 and later, CD) | AdLib, clean | `BESTCOMB`, `OLDGAMES1`, `OLDGAMES2`, `OLDGAMES3`, `GOOD-SFX`, `GOOD-SFX-2` |
| 239,200 (March 1991) | PC speaker, harsh | `EXODOS`, `RETAL`, `GARBLED-SFX`, `GARBLED-SFX-2` |

Best set: `BESTCOMB`, with `RETAL.00` of 239,317 bytes and `RETAL.01` of 359,326 (the fuller Middle East).
`CD` has only the program.

The good pair is byte for byte the same whether dated 22 March and 4 April 1991 or 10 August 1994, so go by size, not date.
`GARBLED-SFX-2` differs from `GARBLED-SFX` in 4 bytes of `RETAL.00` and 7 of `RETAL.01`; its sound driver is the same.

## Why the program is needed

The port does not run it. It reads from it what the data files do not hold: all words and the small
font, the missions' names, goals and war stages, vehicle routes, arming rules, best pilots, palettes,
and the flight and combat tables. These belong to the game, so we cannot ship them.

## How it is done

- `retal_known_directory` (`native/src/retal.c`): where the entries of a data file are. The original
  has this in its program, so there a program only reads its own files; we know both layouts.
- `retal_at` (same file): turns an address of the second release into the program's own.
- `native/src/sound/driver.c`: both sets of command numbers, and the speaker.
- `native/tests/test_releases.c` compares every mix. It needs the collection in
  `../*-originals/versions` and says so when it is not there.

To add a release: its data layout, its row of moved addresses, its SHA-256 in `files.c`, and a line
in the test.
