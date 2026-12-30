# OpenRetal

It's 1989. The jet is from the future. The soundtrack goes far harder than it has any right to.

OpenRetal is a new engine for a classic DOS combat flight sim, rebuilt from scratch in C with SDL3 by
studying how the DOS original really behaves. No emulator. Bring your own copy of the game and take off.

## What you get

- **The game as you remember it.** The four theatres, the campaign, Zulu Alert, all the cockpit displays, the original
  menus and the intro with its music.
- **Two looks, one key.** It starts in sharp full resolution with lit clouds, shadows and sunsets. Press **Tab** in
  flight to reach the chunky 320x200 original.
- **The real soundtrack.** The original music and sound effects are played from your own files.
- **Nice to have.** Mission hints, random Zulu Alert enemies, any phase of the war on demand, god mode. The cheats earn
  no score. Obviously.
- **Your files stay yours.** The game files are only read, never changed.

## Fly in one minute

1. Get the 0.7.1 package for your system, or build it (below), and unpack it.
2. Copy `X.EXE`, `RETAL.00` and `RETAL.01` from your own DOS copy of F-29 Retaliator into the `game` folder.
3. Start `openretal`.

**No game files are included, and we can't help you find them.**

| | |
|---|---|
| Windows | Played and tested. Has the launcher with all the settings. |
| macOS, Linux | Experimental: nobody has flown them yet. No launcher; options are on the command line (`openretal --help`). |

## Keys to survive with

| Key | Does | Key | Does |
|---|---|---|---|
| Arrows | stick | `=` `-` | throttle |
| Space | fire | Enter | next weapon |
| T | find a target | R | radar range |
| C, V | chaff, flare | E, S | jammer, stealth |
| F1 to F9 | views | 1 2 3 | cockpit displays |
| Tab | change the picture | O | mission hint, if turned on |
| P | pause | Esc | eject. Think first. |

## Not there yet

Joystick (planned for 0.8), two players, choosing a base, the war map between missions, and the original's
day-by-day progress of the war. The full list: [docs/missing-features.md](docs/missing-features.md).

## Build it

You need CMake, a C compiler and SDL3.

```
cmake -S native -B build/native -DCMAKE_BUILD_TYPE=Release
cmake --build build/native
```

Curious how a 1989 flight sim works inside? The findings are in [docs/](docs). An older JavaScript version is in `src/`.
You can replace pictures and sounds with your own: [docs/override.md](docs/override.md).

## Licence

Our code and documentation are under the GNU GPL, version 3 or later: see [LICENSE](LICENSE). There is no warranty.

The original game, its program, pictures, music and other data belong to their owners. None of it is included or covered
here. This is a fan project, not connected with or approved by the makers or owners of the original game.
