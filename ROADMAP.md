# OpenRetal: roadmap

Status: the faithful port and the enhanced looks are playable from start to end; 0.7.8 is released for Windows. Next: see "Next releases". Last updated 2027-01-02.

## Next releases (proposal, 2027-01-01; 0.7.8 is out)

Damage came earlier than planned because with the new flight model one could not see whether a hit plane was going down. So the order is new;
the older lists below still say what each item means.

| Version | What |
|---|---|
| **0.7.8, bugs first** | The four reports from a player and the owner's own (table below); MT-32 music, PC speaker effects and joystick, brought forward by the owner, 2027-01-01 (released) |
| **0.8, flying and fighting** | Accurate collisions; two kinds of midair collision; drag of gear and flaps, also when stuck; gun override; changeable keys, joystick buttons too |
| **0.8.5, sound** | The advanced sound engine with Doppler |
| **0.9, picture** | 16:9 (docs/widescreen-art.md), fly-by and target views, target display options, packages for macOS and Linux |
| **1.0** | Network play; ground objects that break up. Afterburner and sprung landing where they fit |

### Bugs for 0.7.8 (built 2027-01-01, each checked against the original's code; released 2027-01-02)

| Report | What the original does | Now |
|---|---|---|
| [#1](https://github.com/anrymarchen/open-retal/issues/1) Test range 9: the runway cannot be destroyed | Only MRASM breaks a runway | So here: one hit is enough. No other weapon does, as in the original |
| [#2](https://github.com/anrymarchen/open-retal/issues/2) Missions done are not greyed | Darker, and not to be chosen again | The same |
| [#3](https://github.com/anrymarchen/open-retal/issues/3) Plunge: the hint names sector 6D | Any two storage tanks count. Its manual says 2E; a guide and the report say 1D, where there are others that count too | The hint leaves out things on the player's own side; for Plunge it says 2E from home |
| [#4](https://github.com/anrymarchen/open-retal/issues/4) The Pacific war gets stuck on day 2 | The pilot is promoted, and sees more missions | The same, with its screen. A game already stuck goes on |
| Owner: a menu screen is missing before Zulu Alert | A page of orders; Esc goes back | The same |

### New wishes, and where each belongs

- **Accurate collisions**, an enhancement: fly into what one sees, not into its box. Measured: the visible shapes fill about a quarter of the boxes
  that stand for tall objects, far less near their tops. Against the model's own surfaces. Only for flying into things: weapons keep the
  original's boxes, or targets would become harder to hit. Works with either flight model.
- **Two kinds of midair collision**, part of "Plane damage and debris", so with either flight model; with that option off midair collisions stay the original's. Body against body ends the flight at once with the black screen; a wing
  touched means fire and heavy damage, as now.
- **Drag of gear and flaps**, part of the Advanced flight model; Classic stays the original's. Now: flaps have a little (15, the speed brake 153), the gear none,
  as in the original. Wanted: both slow the plane, also when stuck after flying too fast, with less acceleration and top speed, and shaking.
- **Gun override**, an enhancement: a key takes the cannon and its sight, the same key goes back to the weapon before. Key to be chosen.
- **16:9**: docs/widescreen-art.md. The owner draws the sides of the menus; the program widens the TV frame by itself.
- **Built, for 0.7.8**: MT-32 music with a folder for the player's ROM files, and PC speaker effects (docs/sound.md); joystick and gamepad (docs/sdl3-port.md); "Maximum view distance" in the original picture's advanced settings (off, and never with 100% vanilla), and "Textured
  water" in Enhanced's (on).

## Version 0.8 (the owner's list, 2026-12-31; planned, nothing built)

0.7.7 is out (Windows, 2026-12-31): 0.7.6 with even motion, midair collisions and the black screen as an option. The order is a proposal: what others lean on comes first.

| # | What | What is there already | To settle first |
|---|---|---|---|
| 1 | **Keys that can be changed** | Keys are fixed in `native/src/main.c`; the launcher has a Controls tab | One list of actions that keys, stick and mouse all use, so do it before 2 |
| 2 | **Joystick** | A design in docs/sdl3-port.md; flying already takes one set of actions, whatever it comes from | The owner's approval of that design; a stick to test with |
| 3 | **Views**: fly-by camera; a free view around the plane with mouse look; a view of the target | A free camera (drag, number pad), F9 satellite. The original has views of a locked target on 0 and F12, not ported | Which keys. The target view starts from the original's |
| 4 | **Target display**, a visual option: from the missile (classic, the default) or of the target | Both are built, the second parked behind `--target-camera` | Only the setting is missing |
| 5 | **Noise on the target display**, like the lines of a rewinding VHS tape | Nothing. A failing display has its own noise, the original's | A picture to approve. Proposed: a switch of its own, off in the original look. It must not look like damage |
| 6 | **PC speaker effects** | The player's own driver knows the speaker, and the March 1991 files already play through it | A choice "PC speaker" in the Sound tab |
| 7 | **MT-32 music and effects** | The driver has the MT-32 path; the launcher shows it as not built | A new library, Munt (LGPL), to approve. The player needs the MT-32's two ROM files: they are Roland's and never ship with us |
| 8 | **Advanced flight model**, optional | Step 1, inertia and banking, with loops, rough air, the enemy's planes and planes that break up, is in 0.7.6 (docs/flight.md), on by default (owner, 2026-12-31) | The proposal below. Probably the biggest item; enemies and autopilot go by the original's flight |
| 9 | **Advanced sound engine** with Doppler (added 2026-12-31): outside sounds have a place in 3D, arrive late from far off, and change pitch as something passes | A design in docs/sound.md; the launcher has the choice, shown as not built | The new engine and explosion sounds: ours or freely licensed, the owner to pick by ear. Best after the fly-by camera (3), where a passing jet is heard at its best |
| 10 | **Packages for macOS and Linux** | The workflow, started by hand; the repo is public, so its standard machines are free | The owner's word at the release |

8 stays in 0.8 (owner, 2026-12-31): flying with a joystick is more fun with a physically correct flight model. Its input is ready for one.

### Advanced flight model

**Wanted (owner, 2026-12-31):** it is physically accurate and the player feels the plane fly through air: some minor
turbulence, less lift in a bank, inertia. A landing feels like one, with a bounce when it is too fast. All parameters, such as the turn
rate, stay the same. It is as easy to fly as the original, or easier because more predictable, but must feel like true flight.

**Proposed, not approved:**
- The original's numbers are the targets: turn rate, top speed, climb, acceleration, stall speed, braking, fuel. The physics decides how the
  plane gets there and what happens in between. Tests fly both models side by side and compare these numbers.
- Inertia: roll and pitch build up and die away, and the plane's path follows its nose a moment later.
- Bank: lift tilts with the wings, so the nose sinks a little in a turn and a light pull holds it. The original holds the height by itself;
  here the game does so mostly, but not completely (owner, 2026-12-31): a small sink is left for the player to feel and correct.
- Turbulence: small, stronger low down and near clouds, none on the ground. It shakes the view and the wings, never the aim or the course for long.
- Landing: wheels on springs. Soft touch: a squat. Too fast a descent: a bounce, then damage at the original's limits.
- Fixed small time steps, so that it flies the same at any frame rate.
- Enemies, missiles and the autopilot keep the original's rules. Missions must stay winnable with either model.

Order, the owner flies each step before the next:
- [x] 1. Inertia and bank. Built 2026-12-31; flown and liked by the owner. On request also loops, with weight: speed goes into height and back, and a slow loop fails. Then the owner asked for real physics that feels like the original: lift and weight as forces, stalls only from low speed, up to 9 g with a slow blackout; then three vectors, thrust, inertia and gravity: the stick turns the nose, the plane comes after it (docs/flight.md). The owner, on the first try: hold the height a little less in a turn (given back: 70% to 55%). Measured on the way: the original does lose height in a bank;
  the advanced model loses about 60% as much, up to 60 degrees.
- [ ] 2. The landing.
- [ ] 3. Turbulence. Built 2026-12-31 before 2, at the owner's wish; to be flown. References: A-10 Attack!, A-10 Cuba!.

## Version 0.8.5 (the owner's list, 2026-12-31; not complete yet)

- [x] **Planes that break up**: debris, explosions in the air, wreckage on the ground. Built early, 2026-12-31 (owner): with the Advanced flight model
  one could not tell whether a plane that was hit was going down. "Plane damage and debris" in Gameplay, for the enemy's planes flown by that model, in
  every picture; docs/combat.md, "Planes that break".
- **Ground objects that break up**: debris; tanks explode with their turrets flying off.
- **Network play** for two, on the home network. The decisions so far are under "Network play" below.
- Wished for earlier, no version yet: moving parts on ground vehicles; collision hitboxes and cannon fire as gameplay options.
- **Afterburner**, a gameplay option, version not decided: more speed, much easier prey for infrared missiles. Plan: docs/afterburner.md.

Proposed: debris is only to be seen. It hits nothing and scores nothing, so the rules stay the original's and two computers in a network game
need not agree on every piece. The ground objects can use the
flying pieces that the planes have. Network play is the big one and would be built and tested on its own.

## Goal

1. **Faithful port first:** the DOS game running natively on Windows, looking and playing like the original.
2. **Enhanced version on top:** the same game in Full HD (up to 4K), with cosmetic improvements that can each be switched off.

**Vanilla stays vanilla** (owner, 2027-01-01). This comes before every other wish:

- With all enhancements off the game is the one of 1991, its faults included. Nothing new may change that.
- Whatever the original did not do is an option of its own. With that option off, the original's behaviour is left untouched.
- A bug of ours is fixed towards what the original does, read from its code, not towards what would be nicer.

It reads the player's own game files. No game data goes into the repository.

Out of scope: VR, new 3D models, rebuilt landscapes, a byte-identical decompilation.

## Decisions so far

- **Two games in one** (owner, 2026-12-31): Original with "100% vanilla experience: disable all enhancements" ticked, the default, is always the
  game of 1991; Enhanced is always the improved one. So they can be compared at any time. Unticked, Original gives the old graphics with
  one's own settings. The checkbox stands in Picture, with Original only.

- Separate project from CYAC. Share code only if something turns out to be identical in both.
- Match the original's behaviour, not its machine code.
- Original art stays the default and stays crisp: whole-number scaling, no smoothing.
- On a 1080p screen, each original pixel becomes 4x5 screen pixels (1280x1000), with the 3D world visible at the sides. To be judged on the first real screen.
- Cockpit graphics can be replaced by PNGs of any resolution. Anything not replaced uses the original.
- Game logic stays independent of the renderer, so both looks share it.

- This will be released as open source. Players supply their own game files, which are never modified or redistributed. Any correction to a model or picture is made in our code when the files are loaded, and must not depend on a changed copy of the data.
- Draw 3D models with a depth buffer, each surface side once (see `tools/trial/view.js`), not in the original's painting order.
- The game moves to C with SDL3; the JavaScript version is deprecated but stays (owner, 2026-12-29). Joystick support is a main reason. Plan and order of work: docs/sdl3-port.md.
- Released as a desktop app for Windows, macOS and Linux; perhaps Android later (owner, 2026-12-29). The app reads `game/` and `override/` itself.
- Our settings live in a launcher in front of the game, not in the original's menus (owner, 2026-12-29).
- A key switches the picture during flight, also between the present pictures and the future Godot one (owner, 2026-12-29). It must not be a key of the original. Proposed: Tab. It is not in the players' manual, and its slot in the original's flight key table is empty (X.EXE v2, table at a1cd, code 9). M has a handler there, so it goes back to the original's use. Android will need an on-screen button.

- v0.7 is planned for 30 or 31 December 2026, as the weekly limit allows (owner, 2026-12-29). It must be fully playable with all modes: quick mission, test range and campaign, through the menus. No joystick, no network.
- Sound (owner, 2026-12-29): the original's sounds are the default. The optional advanced engine replaces only outside sounds (engines, explosions) with realistic ones, placed in 3D with Doppler; the cockpit's alert sounds stay the original's. In v0.7 or just after. The game only reports sound events with a place and speed, so both engines share them.
- High quality replacement sounds, included, for 0.8 or 0.9 (owner, 2026-12-30). They also cure the buzzing effects of the March 1991 data files. Ours or freely licensed, nothing from the original.
- Network play for two, after v0.7, over Wi-Fi or any home network instead of the outdated links of the original (owner, 2026-12-29). Proposed: games on the same network find each other, no server; each computer flies its own plane, and the host decides hits and enemies. Until then keep input separate from state and no hidden randomness in the rules. Internet play could follow with the same messages.
- An optional ray traced picture (water reflections, shadows): asked about, not decided; not before v0.7.
- A fly-by camera, which stands still and watches the plane pass: wanted later (owner, 2026-12-29). The free camera (F9, ours) is in.
- The release is under GPL v3 or later (owner, 2026-12-29).

Still open:
- How the Godot version gets the game rules. Likely: load the C rules as a Godot add-on. Decide before Unreal mode starts; the 14 recorded flights check either way.
- Visual details of Enhanced mode, and separately of Unreal mode. Each needs approval before it is built.
- Whether a cockpit repainted from the original art can be published. Requiring the original files does not settle it; keep such art out of the repository until decided.

## Source of truth

1. The original DOS game (`X.EXE`) and its behaviour in an emulator.
2. Documentation in an unfinished Atari Falcon port by AnimaInCorpore (GitHub). No licence was found, so use its documented facts and write our own code, or ask the author first.

3. A DOS fan patch by HanJammer (GitHub) with an editor. Its source describes models, object placement, missions and routes. GPL-3.0: copying its code would put our code under the GPL too, so use the facts only.
4. [Vesuri/whdload](https://github.com/Vesuri/whdload), enhanced Amiga versions of the game and of its successor. No licence file found, so use the facts only. Amiga addresses don't match the DOS program.

Related games by the same developer:
- **A game of 1992** uses an improved version of the engine. The notes above cover drawing, timing and smooth motion more than game logic. Use them as hints and confirm everything against the original.
- **A game of 1993** has a native Windows version, but its translated game code isn't published. Useful as an example of switching between original and enhanced 3D in flight.

| Area | State of the existing documentation | Source |
|---|---|---|
| Archives, compression, images, sound | Documented | 2 |
| 3D models | Mostly; object headers with detail levels not decoded | 2, 3 |
| World layout and mission objects | Documented | 3 |
| Mission goals, scores and names | Documented for all 98 missions | 3 |
| Movement and firing of ground objects and ships | Documented as routes | 3 |
| Flight model | Largely, with open items | 2, 4 |
| Game speed and smooth motion | Documented for the Amiga: one step is 1/8 second. Check against DOS | 4 |
| Enemy aircraft behaviour | Not found; aircraft have no routes | |
| Player weapons, damage, campaign flow | Incomplete; needs reading the original assembly | |

## Steps and estimates

Percentages are shares of **one full weekly limit on the $20 Pro plan**. They could be off by 2x either way.

| # | Step | Done when | Estimate |
|---|---|---|---|
| 0 | Setup | Game files identified; original runs in an emulator we can read values and screenshots from | 5–10% |
| 1 | Read the game files | Images, models and world layout load and can be viewed | 6–12% |
| 2 | Original picture | One area and the cockpit at 320x200 match emulator screenshots | 10–20% |
| 3 | First flight | Take-off, flight and landing with working gauges; values match the original | 15–30% |
| 4 | Combat | Weapons, enemies and damage work | 20–50% |
| 5 | Missions and menus | A full mission can be chosen, flown and scored | 10–28% |
| 5b | Move to C and SDL3 | The steps of docs/sdl3-port.md up to the enhanced pictures | 5–10% (rough guess) |
| 6 | Sound | Music and effects play | 5–15% |
| | **Faithful port** | | **71–165%** |
| 7 | High resolution | Full HD to 4K, 16:9 with a wider view, smooth edges and motion, longer view distance | 12–20% |
| 8 | Nicer look | Haze, sky, lighting, shadows and terrain colour, each with a switch | 15–35% |
| 9 | Finish | Replaceable cockpit art, options menu, packaged Windows build | 5–10% |
| | **Enhanced version** | | **32–65%** |
| Later | Unreal mode, in Godot | Realistic sky, sea, light and land, a repainted high-resolution cockpit, new models one at a time. Start with one Pacific test scene | Scene 2–3%, cockpit 1–2%, world 5–10%, models open-ended (guesses) |
| | **Total** | | **103–230%** |

Good stopping points: after step 3 (it flies) and after step 6 (complete faithful port).

### Calendar time at low priority

| Weekly limit spent on this | Faithful port | Everything |
|---|---|---|
| 10% | 7–17 weeks | 10–23 weeks |
| 20% | 4–9 weeks | 5–12 weeks |

## Main risks

- **Two DOS versions exist** (`X.EXE` dated 19.03.1991 and 05.04.1991), and addresses in the notes differ between them. Identify ours in step 0.
- **Combat and enemy aircraft (step 4)** is the least documented part and the widest estimate.
- **Self-modifying code** in the original makes some routines hard to follow. Check against the running game instead of guessing.
- **Look tuning (step 8)** can grow without limit. Agree on the direction first and cap the rounds.

## Keeping usage low

- One step or smaller piece per session, starting fresh and reading only this file and the notes it needs.
- Write findings into short notes in `docs/` so nothing is worked out twice.
- After each step, record the real usage below and correct the remaining estimates.

| Step | Estimate | Actual |
|---|---|---|
| First trial (part of step 1) | 2–4% | About 1% (44% to 45%), Sonnet, during the reported half-usage holiday offer; about 2% at the normal rate |
| Fixing see-through aircraft in the trial viewer | not estimated | Under 1% (weekly reading stayed at 45%) |
| World viewer, all four areas (rest of step 1) | 1–3% | About 2% (45% to 47%), including checks; Sonnet built it |
| **Step 1 in total** | 6–12% | **About 3% (44% to 47%), or about 6% if the holiday offer halves usage** |
| Step 0, emulator, plus checks and see-through clouds and shadows | 5–10% | **Under 1%** (weekly reading stayed at 47%) |
| Step 2, original picture with cockpit | 10–20% | About 2% (47% to 49%), including checks; Sonnet built it. Total so far: 5% (44% to 49%) |
| Step 3, first flight | 15–30% | About 2% (49% to 51%), including checks; Sonnet built it. Total so far: 7% (44% to 51%) |
| Exact drawing distance, and high resolution with original graphics (part of step 7) | not estimated | About 1% (51% to 52%); Sonnet built the high-resolution mode. Total so far: 8% (44% to 52%) |
| Enhanced looks (previews for step 8) | not estimated | Under 1% (weekly reading stayed at 52%) |
| Step 4, combat, part 1: weapon and damage rules | 20–50% for all of step 4 | About 3% (52% to 55%); Sonnet. Total so far: 11% (44% to 55%) |
| Step 4, part 2: firing at ground targets, plus the map edge fix | (in the above) | About 2% (55% to 57%); Sonnet and Opus. Combat so far 5%; Total 13% (44% to 57%) |
| Step 4, part 3: enemy aircraft that patrol and can be shot down | (in the above) | About 1-2% (61% to 62%); Sonnet |
| Step 5: outcome screen and mission groups; step 4: launchers and damage | (step 5: 10–28%) | Under 1% (weekly reading stayed at 62%) |
| `game/` and `override/` folders | not estimated | Under 1% (weekly reading stayed at 69%); Sonnet |
| Step 6, the original's start menu | not estimated | About 1% (69% to 70%); Sonnet |
| Missions part 1: lists, goals, result, pilot's log, saved progress | not estimated | About 1% (70% to 71%); Sonnet |
| Missions part 2: picture modes, advanced settings, landing, medals, vehicle routes | not estimated | Under 1% (71%); Sonnet |
| C port, parts 2 to 4: game files, flight, original picture | (step 5b: 5–10%) | About 1% (73% at the start and after part 2, 74% after parts 3 and 4); Sonnet |
| C port, part 8: enhanced pictures | not estimated | About 2% (74% to 76%); Sonnet. The C version: `native\build.cmd`, then `build\native\openretal.exe` (`--help`; Tab changes the picture) |
| C port, part 6: combat and missions | not estimated | About 2% (76% to 78%); Sonnet. Checks pass, the owner has not flown it yet |
| C port: play-test fixes, menu bar, free camera, flares | not estimated | About 3% (78% to 81%); Sonnet |

Left in step 4: ECM and stealth, the original's placing of aircraft, and a check of
attacks, launchers and damage against recordings (all three are from the code only).

Cockpit screens not ported (owner asked, 2026-12-28): the other radar modes, data
and map modes, screens switched off or broken by damage.

Step 5 has the outcome screen and a choice of mission group, with its ground units standing still.
Its launchers fire and damage the plane. Left: unit routes, other units' fire, mission aircraft, goals, the mission and briefing menus, campaign,
the pilot's name and records.

## First measured trial

A small part of step 1, to compare real usage with the estimates. Needs the game files; nothing has to be installed (Node.js and a browser are enough).

1. Identify which DOS version we have.
2. Open the game's archives and list what they hold.
3. Show the title picture, one cockpit and one aircraft model in a browser page.

- Done when: the user confirms that the pictures and the aircraft look right.
- Expected: 2–4% of a weekly limit. Stop and report at 5%.
- Run as small Sonnet tasks from a new session in this folder. Record weekly usage before and after, then correct all estimates.
- The viewer is a test tool, not the start of the final game.

## Before starting

- [x] Game files are in `game-data/`: `X.EXE` is the second DOS release (v2, 05.04.1991, padded to 69,632 bytes), with `RETAL.00` and `RETAL.01` from the CD re-release. Program addresses differ from the notes on the Atari port, so find things by content.
- [ ] Set up a Git repository that ignores `game-data/`, `emulator/` and `build/` (all three contain original game data).
- [x] It will be released as open source.
- [x] Choose a licence: GPL v3 or later (owner, 2026-12-29).
- [ ] Start menu switch "Flight: smooth / original". Smooth stays the default (owner prefers it); the original one needs more testing against the game, probably frame rate. See README, known differences.
- [ ] The original scores a destroyed object several times in some cases (docs/combat.md, Damage). We score once; an "exactly like the original" switch can come with the original flight mode.
- [x] Map edge: no more wrapping to the opposite side; the out-of-zone message, the bearing back and a black map screen, as in the original (docs/war-zone.md).
- [ ] Picture modes, all with the same flight rules: two original ones and three levels of advanced ones (owner's decision, 2026-12-28; the level names are proposals):
  1. Original, 320x200 (built).
  2. Original graphics, high resolution (built; still 4:3).
  3. Level 1, "Polished": original shapes and colours, with haze near the horizon only, sky and nicer water. Based on the clear day look. Average colours must match the original.
  4. Level 2, "Enhanced": level 1 plus sun, lighting, shadows and textures. Based on the rich day look (late sun as another time of day). Average colours must match the original.
  5. Level 3, "Remastered" (was "Unreal"): complete overhaul with remodelled land, aircraft and objects, in Godot. The painted cockpit only works with the player's original files present.
  - Clear day and rich day each get a version 2 beside version 1 for the owner to compare. After that: enemies.

- [ ] Leads from the players' manual, to compare with the original: LCK lights when an enemy radar has a lock on the player, LUH flashes red when an enemy launches a missile (so they are not about our own lock, which is what we tested); the second press of P blanks the screen; S is stealth, E is ECM, H hides the HUD, Q is sound, F1-F4 and F6-F9 are views; war updates come every four or so missions.

## Getting players' files to the game (decided: the C and SDL3 app reads the folders; the options below were for the web page)

A double-clicked page cannot read `game/` or `override/`; today the build packs them in. Options:
1. The page asks for the folder once (file picker). No install; asks again unless the browser remembers it.
2. A small local server that serves the folders. Simple and automatic; needs Node.js and a start script.
3. A desktop wrapper (e.g. Tauri, Electron). Double-click like a game; a large new dependency per platform.
