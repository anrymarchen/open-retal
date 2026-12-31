# Amiga data files: could the port read them?

Researched 2026-12-31, from public notes only: we have had no Amiga files to look at. Nothing is built or decided.

## Known
From [Vesuri/whdload](https://github.com/Vesuri/whdload), its folder for this game (no licence found: facts only, no code):
- Four releases: two PAL ones on two disks, a Polish one, a US one on one disk. The program differs in each.
- Not normal Amiga files: each disk has a table at 2C00h (a hash of the name and a size per file), the files follow from 36A00h.
  Installed to a hard disk with WHDLoad they are single files, `gdata_` and the hash.
- The US release packs every file; the programs are partly encrypted on the disks, and disks are copy protected.
- The program is 68000 code with fixed addresses. Its flight steps 8 times a second; roll is in whole degrees.
- The Atari Falcon port (AnimaInCorpore/F030F29) uses the DOS files and has nothing on the Amiga ones.

## Not known
What is in the data files: pictures, models, maps, missions, sound. No public description found. Whether theatres, missions and
models are the same as in the DOS version.

## What the port needs
Not only `RETAL.00` and `RETAL.01`. From `X.EXE` it reads, by looking for DOS machine code: palettes, face colours, text, names, the font,
flight and combat tables, the mission list and campaign. Music and effects run the sound driver in `RETAL.00`, which is DOS code too.

## Ways, by effort
1. Amiga sound or pictures as an extra, the DOS files still needed: medium. Decode them once into what `override/` takes.
2. Amiga models and maps too: medium if the formats are close to the DOS ones, hard if not.
3. Amiga files alone: very hard, close to a second port. Every table must be found again in each release's program, and sound needs a new player.

First step for any of them: a look at one legally owned copy, to compare a model and a picture with the DOS ones.
