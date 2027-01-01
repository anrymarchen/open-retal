# The C and SDL3 version

Owner's decision, 2026-12-29: the game moves to C with SDL3. The JavaScript version is deprecated
but stays in the repository. Proper joystick support is a main reason for the move.

Targets: Windows, macOS and Linux; Android perhaps later. No game data in the program or the
repository: it reads the player's `game/` and `override/` folders when it starts.

## Rules while both exist

- The C version goes in `native/`. The JavaScript stays where it is and is the reference to check against.
- New screens, the launcher and sound go into C only. The campaign and missions may go on in
  JavaScript until part 6 starts (owner, 2026-12-29): most of that work is finding out how the
  original behaves. Otherwise JavaScript only gets fixes.
- Findings about the original stay in `docs/`; they do not depend on the language.
- Flight rules, combat and missions do not call SDL, so tests can run them without a window and
  Godot can load them later.

## Order

Each part ends with something to try or a check that passes.

1. **Setup.** CMake project, an SDL3 window, whole-number scaling. Done when an empty window opens.
2. **Files.** Archives, pictures, models, areas, PNG overrides. Done when it reads the same data as the JavaScript.
3. **Flight.** Done when the recorded flights give the same results as the JavaScript.
4. **Original picture.** World, HUD, cockpit at 320x200. Done when frames match the JavaScript's. First version to fly.
5. **Joystick.** Moved to v0.8, after the first release (see Versions). Design below. Done when the owner has flown with a stick.
6. **Combat and missions.** Done when the present tests, moved to C, pass.
   Keep two rules that the tests may not cover: at the lowest rank (1st Lt) the plane carries every
   weapon and nothing runs out, whatever was armed, exactly as in the original (docs/menu.md, Arming;
   now in `launch()` of `tools/trial/classic-page.html`), and trucks turn round on the way back while trains back up
   (`src/combat/routes.js`).
7. **Menus and launcher.** The original's menus with only its own items; the launcher in front, with
   the object and scenery viewers under Advanced. Tab / Shift+Tab switches the picture in flight.
8. **Enhanced pictures.** The present shaders on the graphics card. Done when "Looks must match" below is met.
9. **Sound and music.** New; written only in C.
10. **Packages** for Windows, macOS and Linux. macOS and Linux need testing on real machines.

## Versions (owner, 2026-12-29)

- **v0.7**: the first public release. Every part above except the joystick; whether sound and all
  three systems must be in it is not decided.
- **v0.8**: joystick support. Any joystick, throttle or gamepad the system
  sees must work, also several at once (separate stick and throttle), with every axis and button
  assignable; nothing may depend on one model. The owner tests with a Thrustmaster T.Flight.
- Until then, keep input in one place that turns keys into actions (roll, pitch, throttle, fire...),
  with roll and pitch as amounts rather than on/off, so a stick can be added without touching the flight rules.
- Before v0.7 is uploaded: the licence is GPL v3 or later (`LICENSE`); decide about the email address in the commits, and
  check that no game data is in the history.

## Looks must match (owner, 2026-12-29)

Every picture must look exactly as tuned in the JavaScript version: Original at both resolutions,
Enhanced, and every Enhanced+ look, with the same presets and advanced settings. The reference is
the JavaScript at the Git tag `looks-reference`. The port changes no look; ideas for
improvements wait until it matches.

- Reuse, do not rewrite: the shader text of `src/highres` (GLSL ES 3.00) and the numbers in
  `looks.js` are copied over; only what the graphics system demands may change. Generate one from
  the other or test that they are equal, so they cannot drift apart.
- Compare saved frames from both versions on the same PC, at the same size, pose, time and settings:
  all looks, all four areas, at least: runway, low over buildings, low over water, high up, banked
  steeply, close to a cloud, near the edge of the war zone. Also each advanced setting on and off.
- Fix what moves: cloud drift, water time and the random look need a set value in both versions.
- Original at 320x200: every pixel equal. The others: at most 2 of 255 per colour channel, apart
  from single pixels on edges that the graphics card smooths. Anything more is a fault to find, or
  is shown to the owner side by side. Average colours must be equal within 1 of 255.
- Watch: `soft.js` draws some textures with the browser's 2D canvas; C has no such canvas, so save
  its result for comparison first. Edge smoothing should use the same number of samples as the browser did.
- The numbers do not replace the owner's eye: this part ends with side-by-side pictures and a flight
  in every look. The JavaScript version is only retired after the owner has approved them.

## State (2026-12-29)

Parts 1 to 4, 6 and 8 are done; the owner has flown part 8's pictures and found them good (2026-12-29),
with one bug at landing, since fixed. Part 6 (combat and missions) passes every check below; the owner
has not flown it yet. Build with `native\build.cmd`, run
`build\native\openretal.exe` (`--help` lists the options). Compare with the JavaScript, after a build:

| Command | Compares | Result |
|---|---|---|
| `node native/tools/dump.js` | everything read from the game files, 58 sections | all the same |
| `node native/tools/flight.js` | 14 recordings (5508 steps) and random flights, every state | all the same |
| `node native/tools/combat.js` | 100 random fights over every mission, everything drawn or shown after each of 250,000 steps | all the same |
| `node native/tools/frames.js` | 7055 pictures in the four areas, 6279 of them of fights (also low and on the ground), pixel for pixel (`--png n` to look) | all the same |
| `node native/tools/menus.js` | 316 screens of the menus, walked by keys through all four areas, pixel for pixel and by colour (without the JavaScript's "O: OPTIONS" line) | all the same |
| `node native/tools/looks.js streams` | what the graphics card is given, 428 poses in every picture and setting, fights and the fading enemy included | all the same |
| `node native/tools/looks.js c`, `serve`, `compare` | the same poses as pictures, against the browser's (open http://localhost:8129 while `serve` runs) | see below |

Combat in the C version: `native/src/combat/` (rules, threat, routes, the fight, missions,
campaign) and `native/src/outcome.c`. Keys: Space fire, Enter next weapon, T find target, R radar
range, C chaff, V flare. The ` / ~ key switches between 320x200 and full resolution (asked for by the owner,
2026-12-29; not a key of the original). A 1st Lt carries every weapon and nothing runs out, except
chaff and flares, which count down as in the JavaScript. As in the JavaScript, the outcome screen is
shown in the 320x200 original only.

**Menus** (part 7, `native/src/menu/`): the original's, from the title to the flight; after a flight,
Enter (or Esc while standing) leads back, a mission by way of its outcome. Progress is kept in
`menu.txt` in our own folder of the user's app data (`SDL_GetPrefPath`), never in the game's files.
F1 to F6 (area, runway, mission) work only when the game is started straight into a flight (`--fly`,
`--area`, `--mission`, `--runway`). `--script FILE` plays keys in a hidden window, for checks; set
`ORT_SAVE` to a file of its own then. Our settings are not in these menus. The pilot is asked for at every start (the last name is filled in),
as in the original. A mission's debriefing comes by itself two seconds after the flight ends; after a
quick mission the outcome screen shows, in any picture. Esc in the main menu asks before quitting. The
launcher's "Unlock all missions" (Extras) offers the missions of a chosen phase of the war, whatever the rank; past a
theatre's last phase, its last. For the seventh it also asks how the war went, which picks the final mission. Two
players is left out of the menu until the port has it (network play).

**Launcher** (`native/src/launcher/`, owner 2026-12-29): a plain Windows window before the menus, not
shown with `--no-launcher` or when started straight into a flight; other systems have none yet. Tabs:
Picture ("100% vanilla experience", on by default, with the original picture: the settings that add or change something of ours do not count and are
grey, but are kept (`settings_value`; extras, volumes and full screen still count). Fixed for a whole flight, Tab changes only the picture;
owner, 2026-12-31. The look, at first Enhanced+ with random scenery (owner, 2026-12-30), then Advanced settings with each look's own defaults; Enhanced+ also picks the
scenery or a random one each flight), Gameplay (with Enhancements: only what changes play, such as the flight model and mission hints; what only
changes the picture, such as the moving landing gear, goes to Picture's Advanced settings: owner, 2026-12-31), Controls, Sound (effects and music chosen apart),
Extras (unlock all missions, god mode, unlimited ammo, and buttons that open the JavaScript viewers in the browser: graphics and
aircraft model, scenery and objects; not ported, they need `node tools/trial/build.js` once). Kept in `settings.txt` beside `menu.txt` (`ORT_SETTINGS` for checks); `--launcher-shot
PREFIX` saves a picture of each tab. What is not built is named so in the window:
changing keys, the advanced sound engine. The sound choices
are kept but nothing plays yet.

Not ported yet: sound, joystick.

**Bank of the player's plane** (owner, 2026-12-29): its model and thrown shadow, and the plane left
after ejecting, were drawn banked the wrong way round. Fixed in both versions, so `looks.js
streams` differs from its reference tag in the banked and ejected poses.

**Flares make their own light** (owner, 2026-12-29): in the enhanced pictures the original's flare
model is left out and `native/src/gl/glow.h` draws a core, halo and rays that no sun or sky lights.
The original picture is unchanged. So `looks.js streams` differs in the poses that have flares.

**Free camera** (F9 or the View menu; the owner asked, 2026-12-29): ours, the original has no
outside view. It goes along with the plane, which is drawn, and the flight goes on (P pauses; the
camera still moves). Drag to look, number pad 8 2 4 6 to move, 9 and 3 up and down, 0 faster, wheel to come closer;
all the original's keys keep working. Wanted later, not started: a **fly-by camera**
that stands still and watches the plane pass.

One change of a look since the reference tag, in both versions (owner, 2026-12-29): the scorched
patches of a wreck are now one even dark colour, without the soft mottling, which read as blur.

Fixed in both versions, reported by the owner (2026-12-29): flaps are up at a runway start; the
GEAR and FLAP lamps show strained and broken; the soft ground no longer blurs a wreck's patches.

**Soft cloud shadows** are part of the pictures (owner, 2026-12-29): on by default in every
enhanced picture but the sunset ride, off in the original; menu, or `--soft-cloud-shadows on|off`.
They keep the surface colour and are not in the JavaScript.

## Rough options to try (owner, 2026-12-29)

Ours, not in the JavaScript, off unless asked for. Each is
a command line option and a line of the menu; only what the owner keeps is to be finished.

| Option | Key | What it does |
|---|---|---|
| `--edge-treatment` | F7 | experimental, always off unless asked for: smoother edges (full resolution, Original too) and, in enhanced pictures, darker inner corners and light along near edges (`src/gl/edges.h`). The owner ships it as it is in the first release and has it polished after (2026-12-29) |
| `--tinted-shadows` | menu | object shadows keep the surface colour, as the cloud shadows do, instead of black; for the owner to compare (2026-12-29) |
| `--plane-shadows` | F12 | flat shadows under own and enemy planes where the picture has none |

A click on the picture (not on a choice of the game's menus) or F10 shows or hides the Windows menu bar: Game, and the launcher's Picture, Flight and Extras options in its words, kept in the same file (`src/menubar.c`; nothing yet on macOS and Linux,
which will need their own or the launcher of part 7). `play.bat` starts the game; god mode is chosen in the launcher or the menu.

**Extras and the score** (owner, 2026-12-30): all of them are off at every start, whatever was chosen last. a flight with god mode, unlimited ammo (not Zulu Alert's own choice, on by default and no extra: owner, 2026-12-31) or, for a mission, all missions
unlocked, on at any moment, earns no score, and bars the pilot from the best pilots (`barred` in `menu.txt`) until another name
is enrolled. Missions flown, kills and awards still count. Turning one on asks first. Questions in the game are drawn in the picture (`picture_question`):
Windows' own box over a full screen was open but not shown on the monitor, and took every key (reproduced 2026-12-30).

**Mission hints** (`src/hint.c`, off unless chosen): the targets left and their sector, or the nearest one's, on the picture's top
line for 5 seconds at the start and on O, a key the original leaves free (its table is at A1CDh; M is its mouse control).

For testing only: `--god` (nothing damages or crashes the plane) and `--unlimited-ammo`. `--target-camera`
brings back our earlier view of the target on the middle display. Not done:
the JavaScript launcher gets none of these (the owner to say whether plane shadows should).

## Enhanced pictures (part 8, 2026-12-29)

OpenGL ES 3 through SDL3, else OpenGL 3.3; the shaders and look numbers are copied into
`native/src/highres/shared.h` by `node native/tools/highres-gen.js` (a test fails if they drift).
Without a suitable card the original at 320x200 is shown, with a message. Tab / Shift+Tab changes the
picture; `openretal --help` lists the options for the advanced settings.

Measured on a GeForce RTX 3060 (browser: Direct3D 11, C: OpenGL ES 3.2, both 4 samples), at 960x600:

| Picture | Frames | Pixels off by more than 2: typical, worst | Worst away from edges | Average colour, worst |
|---|---|---|---|---|
| Original, full and 320x200 | 52 | none | none | 0.00 |
| Enhanced | 68 | 0.00%, 0.01% | 0.00% | 0.01 |
| Sunset ride | 68 | 0.00%, 0.19% | 0.07% | 0.02 |
| Misty morning | 68 | 0.03%, 0.26% | 0.13% | 0.49 |
| Clear skies | 68 | 0.04%, 0.23% | 0.11% | 0.02 |

The "away from edges" pixels are thin lines and dots that the two drivers smooth a little
differently; zoomed in, no difference in colour or shape shows.

Part 6 added 104 poses of fights, half with the enemy fading at the war zone's edge; their pictures are
within the same limits (none worse than the worst above).

Not covered: the free camera, and
stopping the water and cloud movement for people who ask their system for less motion.

## Joystick (built 2027-01-01, for 0.7.8; flown by the owner)

`native/src/stick.c`: one device, a joystick before a gamepad, which may be plugged in at any time. A button is the key it stands for, so that
changeable keys (0.8) will cover both. Launcher, Controls: the device found, the axis of the throttle lever (4 by default), push forward to climb.

- **Classic flight model:** the original's own arithmetic (docs/flight.md, "Joystick"): all the way is half as strong again as an arrow, the middle
  seventh is dead and there the arrows count.
- **Advanced:** the same dead part, then in proportion up to what an arrow gives.
- **Buttons:** 1 fire and 2 find target are the original's; the others and the hat (views) are ours, as the launcher lists them. In
  menus 1 goes on and 2 goes back. In the original a button held fires once; so it does with 100% vanilla, otherwise it goes on firing.
- **Throttle:** the lever sets the engine when it is moved, so the keys work too. A gamepad's triggers push it up and down.
- **Sensitivity** (owner, 2027-01-01): five steps that bend the answer between the dead zone and all the way; both ends stay. Normal changes nothing, so
  Classic keeps the original's arithmetic.
- **View hat** (owner, 2027-01-01): changes the view, or looks there only while held, then the front view comes back. A gamepad's cross does the same. Held is the default (2027-01-02).
- **The launcher shows what the device has** (owner, 2027-01-02): the throttle lever only with a third axis, the view hat only with a hat, and how each axis
  stands, live, so that the lever can be found by moving it.
- **View change sound** (owner, 2027-01-02): Classic or Muted, and muted unless chosen; with 100% vanilla always Classic.
- **Not built:** choosing buttons and axes, kept per device; force feedback; two devices at once (stick and separate throttle).

## Tools

Portable, unpacked into `/toolchain/` (ignored by Git); nothing is installed on the PC.

| Tool | Version | Use |
|---|---|---|
| w64devkit | 2.12.1 | C compiler for Windows |
| CMake | 4.5.2 | Builds the project the same way on every system |
| SDL3 development files (mingw) | 3.4.22 | Window, graphics, sound, sticks |
