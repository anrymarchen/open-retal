![OpenRetal, Classics Reloaded: the jet low over the desert at sunset](docs/images/cover.jpg)

# OpenRetal

It's 1989. The jet is from the future. The soundtrack goes far harder than it has any right to.

OpenRetal is a new engine for a classic DOS combat flight sim, rebuilt from scratch in C with SDL3 by
studying how the DOS original really behaves. No emulator. Bring your own copy of the game and take off.

## Then and now

The same place at the same moment, both from OpenRetal. Above: the 1991 look in 320x200, with all our enhancements off. Below: the
remastered look with everything on.

| Arizona, sunset | Pacific, morning |
|---|---|
| ![Arizona, sunset, the original look](docs/images/look-desert-original.jpg) | ![Pacific, morning, the original look](docs/images/look-pacific-original.jpg) |
| ![Arizona, sunset, remastered](docs/images/look-desert-remastered.jpg) | ![Pacific, morning, remastered](docs/images/look-pacific-remastered.jpg) |

| Middle East, sunset | Europe, sunset |
|---|---|
| ![Middle East, sunset, the original look](docs/images/look-middle-east-original.jpg) | ![Europe, sunset, the original look](docs/images/look-europe-original.jpg) |
| ![Middle East, sunset, remastered](docs/images/look-middle-east-remastered.jpg) | ![Europe, sunset, remastered](docs/images/look-europe-remastered.jpg) |

## What you get

- **The game as you remember it.** Two planes, four theatres, the campaign and its war, Zulu Alert, all the cockpit displays, the original
  menus and the intro with its music.
- **Planes with weight, planes that break.** New in 0.7.6 and on by default: a physics-based flight model, wings that
  come off, debris and crash sites. [Why I made it](#why-i-changed-the-flying-and-the-damage).
- **The 1991 game, untouched.** Choose the Original picture in the launcher: with "100% vanilla experience" ticked, all our
  enhancements are off.
- **Two looks, one key.** It starts in sharp full resolution with lit clouds, shadows and sunsets. Press **Tab** in
  flight to reach the chunky 320x200 original.
- **The real soundtrack.** The original music and sound effects are played from your own files. Have the ROM files of a Roland MT-32 or CM-32L? Put them in the `mt32` folder, choose
  yours in the launcher, and hear the music as the best sound card of 1991 played it.
- **Joystick or gamepad.** Choose it in the launcher, under Controls. Plug it in whenever you like.
- **Nice to have.** Mission hints, random Zulu Alert enemies, any phase of the war on demand, god mode. The cheats earn
  no score. Obviously.
- **Your files stay yours.** The game files are only read, never changed.

## Fly in one minute

1. Get the package for your system, or build it (below), and unpack it: 0.7.8 for Windows, 0.7.4 for macOS and Linux.
2. Copy `X.EXE`, `RETAL.00` and `RETAL.01` from your own DOS copy of F-29 Retaliator into the `game` folder.
3. Start `openretal`.

**No game files are included, and we can't help you find them.**

| | |
|---|---|
| Windows | Played and tested. Has the launcher with all the settings. |
| macOS, Linux | Experimental: nobody has flown them yet. The next packages come later; until then, 0.7.4 or your own build. No launcher, but the game starts with the same settings; see [From the terminal](#from-the-terminal). |

The new flight model and damage came with 0.7.6. On macOS and Linux, build it yourself to get them now.

## Why I changed the flying and the damage

*A personal note.*

Crashed planes were my very first thought when I played this game for the first time. I always wished it had them: debris
falling out of the sky, and a crash site left on the ground. So now it does.

| ![A missile hit tears a wing off an enemy jet](docs/images/damage-midair.jpg) | ![An enemy jet hits the ground and flies apart](docs/images/damage-crash.jpg) | ![The crash site: a burnt patch and the wreckage around it](docs/images/damage-site.jpg) |
|---|---|---|
| Hit in the air | Into the ground | What is left |

The flight model came from something else. As much as I love this game, it gets rather repetitive without more physics in
it. The hard part was making a model that feels and flies pretty much like the original, yet is based on physics, so that
a greater variety of things can happen. A lot of effort went into working out what makes it feel like the original, and
there were versions that simply felt wrong before this one felt right.

![The F-29 with its forward-swept wings in a climbing turn, and three arrows: thrust along the nose, momentum where the plane is still going, gravity straight down](docs/images/flight-three-forces.jpg)

Three things now pull at the plane at once. The stick turns the nose, the engine pushes that way, and the plane comes after it.

The variety matters even more for the network mode I want to add next: no two fights should go the same way.

All of it is on by default, and each part can be turned off on its own: in the launcher's Gameplay tab, under Enhancements,
untick "Plane damage and debris", or set the flight model back to Classic. And if you want the game exactly as it was, it is always
there: the Original picture, with "100% vanilla experience" ticked.

## Which game files to use

The game came out in several versions. All of those below work, in any mix, but **some sound much worse than others**.
Check the size in bytes: dates change when files are copied, sizes don't.

**Best set:** `RETAL.00` of 239,317 bytes, `RETAL.01` of 359,326 bytes, and any `X.EXE` below.

| File | Bytes | Dated | What you get |
|---|---|---|---|
| `RETAL.00` | **239,317** | 22 March 1991; 10 August 1994 on the CD | Full AdLib sound effects |
| `RETAL.00` | 239,200 | 19 March 1991 | Harsh, buzzing sound effects |
| `RETAL.01` | **359,326** | 4 April 1991; 10 August 1994 on the CD | More scenery in the Middle East |
| `RETAL.01` | 359,172 | 18 March 1991 | 22 pieces of scenery fewer there |
| `X.EXE` | 69,632 | 24 August 1991 | No difference in OpenRetal |
| `X.EXE` | 68,640 | 5 April 1991; 12 August 1994 on the CD | No difference in OpenRetal |
| `RETAL.EXE` | 68,640 | 19 March 1991 | No difference in OpenRetal. The name can stay |

### Why do my sound effects buzz?

You have the `RETAL.00` of 239,200 bytes. It isn't damaged, and it isn't a bug.

The game's sound driver, the small program that makes every sound, is stored inside `RETAL.00`. The driver of
19 March 1991 plays only the music on the AdLib sound card. It sends the effects to the PC speaker, which can only
switch on and off, one tone at a time: engines and explosions come out as a buzz. The file dated three days later has a
new driver that plays the effects on the AdLib too.

OpenRetal runs whichever driver your file holds, so you hear what that version really sounded like, the same as in
DOSBox. The music is fine either way. To fix the effects, replace `RETAL.00` with the 239,317-byte one; nothing else
has to change. More in [docs/releases.md](docs/releases.md).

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

Up to 32 pilots can be on file. On the enrolment screen type a new name for a new pilot, or a known one to bring that
pilot back; F6 goes through the pilots on file.

Pilots and settings are kept in your user folder. To keep them with the game instead, put your `menu.txt` (or an empty file
of that name) in the game's folder: from then on both `menu.txt` and `settings.txt` are read and saved there, and the folder
can be carried anywhere.

## From the terminal

You don't need any of this to play: the game starts in the enhanced look, and Tab changes it. On macOS and Linux, which
have no launcher, this is how to reach the rest. Run it in the game's folder; on Windows write `openretal` without `./`.

```
./openretal                                        # play
./openretal --set look 0                           # the 320x200 original; 1 enhanced, 2 enhanced+
./openretal --set scenery 2                        # enhanced+ weather: 0 random, 1 misty morning, 2 sunset, 3 clear
./openretal --set fullscreen 1                     # or press Alt+Enter in the game
./openretal --set hints 1                          # mission hints on O
./openretal --set advanced-flight 0                # the original's flight model
./openretal --set volume.music 50                  # also volume.all, volume.effects
./openretal --set zulu-random 1 --set zulu-enemies 29   # Zulu Alert with 30 random enemies: this counts from 0
```

These are kept for next time. The cheats are not, and earn no score:

```
./openretal --god --unlimited-ammo
./openretal --set unlock-missions 1 --set phase 3  # any mission of phase 4: phases count from 0
./openretal --set unlock-missions 1 --set phase 7 --set finale 0   # how Europe's war ends: 0 won, 1 a draw, 2 lost
```

Several `--set` can go in one line. `./openretal --set list 0` names every setting, `./openretal --help` the other
options. If macOS refuses to open the game because its developer is unknown, allow it under System Settings, Privacy &
Security.

## Not there yet

Two players and external fuel tanks, which add nothing yet. The full list: [docs/missing-features.md](docs/missing-features.md).

## Build it

You need CMake, a C compiler and SDL3. For the MT-32 music also a C++ compiler and the source of
[Munt](https://github.com/munt/munt) 2.8.4: add `-DMUNT=` and its folder to the first line. Without it the game plays Sound Blaster.

```
cmake -S native -B build/native -DCMAKE_BUILD_TYPE=Release
cmake --build build/native
```

Curious how a 1989 flight sim works inside? The findings are in [docs/](docs). An older JavaScript version is in `src/`.
You can replace pictures and sounds with your own: [docs/override.md](docs/override.md).

## Acknowledgements

- **[damiankadziela81](https://github.com/damiankadziela81)** played the missions side by side with the original and sent the project's first bug reports:
  [the runway in training mission 9](https://github.com/anrymarchen/open-retal/issues/1), [completed missions](https://github.com/anrymarchen/open-retal/issues/2),
  [a wrong mission hint](https://github.com/anrymarchen/open-retal/issues/3) and [a war that got stuck](https://github.com/anrymarchen/open-retal/issues/4). All four are fixed in 0.7.8.
- **[Munt](https://github.com/munt/munt)** emulates the Roland MT-32 and CM-32L.
- **[SDL](https://www.libsdl.org)** handles the window, graphics, sound and joysticks on every system.

Found a bug? [Open an issue](https://github.com/anrymarchen/open-retal/issues). Say which mission it was and what the original does; a screenshot helps a lot.

## Licence

Our code and documentation are under the GNU GPL, version 3 or later: see [LICENSE](LICENSE). There is no warranty.
The packages also hold SDL (zlib licence) and, built into the program, the MT-32 emulator Munt (GNU LGPL 2.1 or later).

The original game, its program, pictures, music and other data belong to their owners. None of it is included or covered
here. This is a fan project, not connected with or approved by the makers or owners of the original game.
