# How the original flies

Our copy of X.EXE (v2). Code offset = file offset - 512; the addresses below are offsets in the
program's one 64 KB segment. Rules were read from the code and, where listed as confirmed, checked
bit for bit against recordings of the running game.

```
cd emulator                       # start the game, enter the quick mission (emulator.md)
node record.js all                # or run names; writes capture/flights/NAME.json
node check-flight.js              # one frame at a time, per rule
node check-flight.js --free       # whole runs from the first frame, fed only time and input
```

`src/flight/core.js` is the reference implementation of the arithmetic, including every rounding and
clamp; `check-flight.js` runs it against the recordings. Where this file and the code differ, the
code is what was tested. The core also has flight states, key events, the ground test and
`turnRate`: unset = the original (bank turns once per frame); a number = that many reference frames
a second, so the turn rate is the same at any step size (hundredths of a unit are carried over).
Tests: `src/flight/core.test.js`.

## The ground-speed question

The plane moves `speed * dt / 512` map units per frame, with `speed` in eighths of the displayed
knot and `dt` in ticks of 1/100 s: **100/64 = 1.5625 map units a second for each displayed knot**,
at any frame rate. If a map unit is 4 feet (the altitude unit), that is 6.25 ft/s per "knot"
against a real 1.69, so **3.7 times too fast**. It is the game's own scale, not an error in our
reading. Reproduce the rule, not the units.

## Time

A timer counts 100 ticks a second. `dt` = ticks since the last frame, at most 25 (so below 4
frames a second the game slows down). We saw 1-5. `dt88` = `dt * 256`. Nearly everything scales
with `dt`; **the turn caused by bank does not** (it is per frame).

## Variables

Many live inside instructions (self-modified operands). `record.js` finds each by byte pattern.

| Variable | At | Units and sign |
|---|---|---|
| X, Z | 3A1E/3A19, 3A32/3A2D + overflow byte 5340/5341 | 16.16 map units, +X east, +Z north |
| altitude | 5210/520A | 16.16; 4 ft a unit; ground 20, ceiling 3FFF; HUD = (alt-20)*4 |
| altitude negated | 3A28/3A23 | copy, down positive |
| speed | AF7A, fraction 4F7F | 8 per displayed knot; 0..1FFF |
| pitch | 517F | 16-bit angle, + nose up, kept within about +-90 degrees |
| bank | 50C7 | 16-bit angle, **+ left** |
| heading | 5214 | 16-bit angle, anticlockwise; compass = -heading; 8000 = 180 |
| load factor | AC76 | signed byte, 10 = 1 g, -30..90 |
| throttle | B563 | 0..500; no thrust at 135 and below |
| fuel | B56D/FC9B | 32 bit; high word zero = empty |
| flaps, gear | FF7E, FF7F | 0 up, 2 down, 6 strained (past first speed), 7 broken |
| speed brake | FF7D bit 1 | |
| roll, pitch command | 52AE, 50D6 | see Input |
| state flags | B093 bit 3 = stall; FC96 bit 1 = throttle running to full, bit 4 = landed, bit 5 = self-levelling; FF7C bit 1 = autopilot; FC97 bit 3 = engine out | |
| mission end | F3B0 | 0 flying, 7 crashed, 15 plane damaged |
| frame time | 3520 (`dt`), 63F7 (tick at frame start), FA00 (tick counter) | |

Vertical speed and turn rate are not stored. **Angles for lookup:** `off = ((angle >> 6) & 3FF) * 2`, a byte offset into a 1024-word sine table
(Q15); cosine is the same table 512 bytes on.

## Tables (load from the player's X.EXE, never copy in)

| Table | Size | Operand found by (`??` = the address) | v2 |
|---|---|---|---|
| sine + cosine | 1280 words | `8b 85 ?? ?? f7 e9` | 14CE |
| max g envelope | 8 rows x 10 bytes | `bb ?? ?? d7 8a c8` | 5580 |
| stall reference speed | 9 x 8 bytes, x32 | `8a 87 ?? ?? 8a e7 75` | 55D0 |
| speed ceiling | 9 x 8 bytes, x32 | `8a 87 ?? ?? 8a e7 d1 e0` | 5618 |
| runways | 4 theatres x 5 x (x, z) words | `be ?? ?? 03 f0 ad` | FF2C |

Theatre number (row of the runway table): operand of `f6 26 ?? ?? be`.

## Keys

Down pull up, Up push down, Right/Left roll, `=`/`-` throttle +5/-5 (Ctrl or Shift 20; keypad +/- is +20/-5),
`Z` throttle runs to full (4 a tick), `G` gear (only off the ground, not if broken), `F` flaps (not if
broken), `B` speed brake, `A` autopilot, `L` self-level, Ctrl+arrows about 1.5x pitch and 2x roll (5731: [2EF1] bit 4, scan code 1Dh),
Esc arms ejection (the three screens go blank), a second Esc ejects, Space stands down, and so do 256 ticks (A12A, 9E5F). Watched in
DOSBox (2026-12-29): the view goes full screen, level, the pilot under a parachute with "ALTITUDE"
and "EJECTING" above, coming down about 220 ft a second; Esc again ends at once, with the ejected
outcome. A burning plane goes on burning as it falls: the port's fire follows it, until it hits the ground (2026-12-30). In the port (`src/classic/eject.js`) the others fly on and the abandoned plane (object 0 of
the player library) flies on at its own speed and heading,
noses down and explodes where it meets the ground; the shape of its fall is our own. There is no afterburner and no wheel brake.

## One frame, in order

1. `dt`. 2. Keys to roll and pitch commands. 3. Damage, autopilot, self-levelling, fuel.
4. Pitch rate. 5. Load factor. 6. Pitch. 7. Heading. 8. Stall reference, ceiling, sink,
departure. 9. Position. 10. Bank. 11. Speed, then ceiling. 12. Ground test.

Key events (G F B A Z and the throttle keys) land just before or just after steps 2-11.
"Old" below means the value from the previous frame.

### Input (per axis)

- Raw target: 0; full (roll 1300h, pitch 1000h; with Ctrl 2600h, 1800h); or half of full, in the
  current command's direction, when both keys are down.
- Average it with the previous raw target.
- Move the stored value toward that average by `dt88/2`, or `dt88` when the average is 0.
- Roll command = `value * dt88 >> 16`. Pitch command = that for pitch, then `* 32768 / dt88`
  (about half the value, independent of `dt`).
- Both commands are 0 while stalled.

### Joystick (56AF, read from the code 2027-01-01)

- Two axes, each a count from the middle, 1800h at the end of the way; the original measures the middle and the ends itself (2CCB).
- Average with the count of the frame before. Command = `average * (dt88/8 - dt88/64) / 1800h`: at full, 1C00h in the terms above, between an
  arrow and Ctrl for roll, more than Ctrl for pitch. Under `dt88/64` it is 0.
- If either axis gives something, both commands are the stick's. If not, the arrows count.
- Buttons (9E82, table EB1A): 1 and 3 are Space, 2 and 4 are T; only going down counts. The other two axes do nothing in flight.

### Damage, autopilot, fuel

- Flaps down: strained from 260 kt (speed 820h), broken from 365 (B68h). Gear: 242 and 325.
- Self-levelling: pitch moves toward 0 by `32*dt`; once level, bank by `128*dt`, then it switches
  itself off. Without it **pitch and bank stay where you left them**.
- Autopilot: self-levels once, and opens the speed brake while speed >= the speed it was engaged
  at, re-deciding every 64 ticks. It does not touch heading or throttle.
- Fuel: `-= throttle * 16 * dt`. When empty, throttle falls by `dt/2` a frame.

### Pitch and load factor

- If bank is 45..135 degrees either side and pitch within 45 of level, use a quarter of the pitch
  command here (only here).
- `rate = (cmd * cos(bank), clamped to +-1000h:0000) / 2 / (4 * max(speed, 2000))`
- `pitch += rate * dt88 * 8 >> 16`. Passing the vertical: heading and bank turn by 180 degrees and
  pitch mirrors.
- Target g (tenths) = `cmd/180 + 10/cos(bank) - 10 + 10*cos(bank)`. The bank part is replaced by
  99 near 90 degrees of bank; if it exceeds the envelope value, average the two. Clamp -30..90;
  on the ground below 70 kt it is 10. G moves to the target by at most `dt` tenths a frame.
  Envelope: row = altitude bits 11-13, column = speed >> 9; above column 9 it is 15.
- G does not drive the pitch rate; it costs thrust and raises the stall speed.

### Blackout

Read in the original's code (5819h counts, 5858h draws; image addresses); not compared with it running. The timer counts, every second
tick, so 50 times a second. At 5.0 g or more, or at -2.4 g or less, a depth goes up by one, to 100; else down by one. A way goes to
-100 (high g) or 100 (negative) alike, else back to 0. So it is full after two seconds and gone after two more.
The VGA palette, all of it, cockpit and HUD too: red + 2 * way, green and blue - 2 * depth, of 0..255, cut off there. The brightest
white is left at 50. (Another video mode has three fixed palettes instead: from 1, from 50, and all black at 100. Not ported.)
Only the picture: the controls go on working. A plain pull reads 2.1 g and one with Ctrl 2.7, so it takes a bank beyond about 80 degrees;
red comes on the back, pushing with Ctrl. It is so in the classic model; the advanced one darkens later and reddens sooner (below). Every look has it (`flight_blackout`, `flight_tint`);
none on the outcome screen, and it fades under a parachute.

### Heading

- `lean` = bank, mirrored if beyond 90 degrees. `heading += lean * cos(pitch) >> 21` (per frame).
- Unless pitch is steeper than 45 degrees:
  `heading += hi(pitchCmd * sin(bank) * 8) * dt88 >> 16` (inner product clamped).

### Stall, climb and sink

- Column = `min((|g| - 5, at least 0) / 10, 7)`; row = altitude high byte / 4: 1024 units (4096 feet) a step, top
  row from 9000h. `ref = (table - 23 if flaps down) * 32`; `ceiling = table2 * 32`.
- `K` = coarse `cos(pitch) * cos(bank)` (high bytes).
- Speed >= ref: `lift = hi((speed - ref) * 4) * K - 0C00h`.
- Short by at most ref/4: `q = (speed - ref + ref/4) << 16 / ref`, `lift = q*3/16 - 0C00h`.
  Not a stall yet.
- Short by more: **stall**: flag set, `lift = -0C00h`, pitch drops by `dt88/4` a frame (stops at
  -90). If already there, bank is folded into heading and zeroed.
- `lift * (dt88 >> 4)` is added to the 32-bit altitude. Lift is also positive on the runway.

### Position and bank

- `d = dt88 * speed >> 16`. Altitude `+= sin(pitch) * d` (32 bit, on top of the lift term). Below
  20 it is held at 20; 4000h and above at 3FFF.
- `flat = cos(pitch) * d * 2 >> 16`. `X += flat * -sin(heading)`, `Z += flat * cos(heading)`.
- Roll: `r = rollCmd` clamped to +-`dt88`; `bank += r * 8`. Full roll is about 83 degrees/s.
  On the ground `r` is not rolled: above 32 kt it is added to heading (steering).

### Speed

```
drag  = (63 - altHigh) + ((speed, +80 from 580 kt) / 2 * 6) >> 8
force = max(throttle - 135, 0) * 8 / max(|g|, 10)
        - 2 * hi(sin(pitch)) - drag - drag/4
        - 50 on the ground - 153 speed brake - 15 flaps
speed += force * dt / 32            (16.16, 0..1FFFh)
if speed > ceiling: speed = max(speed - 6*dt, ceiling)
```

Gear has no drag and no effect on lift.

## Ground, take-off, landing

- Altitude 20 is flat ground everywhere the flight code is concerned.
- Pitch on the ground decays toward 0 (`dt88/16` a frame nose up, `dt88/4` nose down) and is
  limited to `min(speed*2, 7FFh)` up and `min(speed*2, 100h)` down, so there is no rotation until
  there is speed. Below 70 kt, g is pinned at 1.
- **Take-off** has no special rule: full throttle, pull up once fast. Lift-off in the recording
  was at about 280 kt with Down pressed there; the lowest rotation speed was not searched for.
- **Every frame on the ground** the game tests the following; failing it ends the mission.
  - On a runway: `x` within 150 of the listed x, `z` from 2550 below to 50 above the listed z
    (runways run north-south). Else crash.
  - (Angle steps here are 1/2048 of a circle.) Bank within 28 table steps (4.9 degrees), then **forced to 0**. Else crash.
  - Pitch within `+-min(speed, 880)/16` table steps (9.7 degrees at 110 kt and more, shrinking
    with speed). Else crash, but only at touchdown: on the ground already, too much pitch just ends
    the test (957F). Held back from a standstill the plane stays at about 70 kt, nose 6 degrees up.
  - At touchdown only: speed at least 5 kt.
  - Gear down and not broken. Else crash. Flaps do not matter.
  - Speed brake on with throttle 350 or more, or speed above 2608: "plane damaged". (Gear breaks
    at 325 kt first, so the speed part cannot be reached.)
- **No sink-rate test and no heading test** exist. Passing the pitch test is what limits the
  descent angle.
- Braking is rolling drag (-50) plus the speed brake (-153) with throttle at or below 135: about
  20 and 79 kt a second.

## Confirmed

14 recordings, 5,508 frame steps, **every checked value exact (error 0)** for:
roll and pitch commands, load factor, pitch, bank, heading, speed, ceiling, altitude, X, Z,
throttle, fuel, stall flag, flap and gear damage. Run free from the first frame with only time,
keys and key events, all 14 whole runs (5-16 s each) end with zero error in speed, altitude,
position and attitude.

Recordings: `level accelerate decelerate throttle_keys roll pitch turn stall devices
fast_devices autopilot fuel_out takeoff touchdown`. (`takeoff` and `touchdown` place the plane on
the first Middle East runway by writing memory; the quick mission starts in the air.)

Exercised: stall and near-stall, inverted flight, speed above 580 kt, the ceiling, overspeed
damage, empty tank, ground steering, self-levelling, speed hold.

How the check treats what it cannot know from a recording: key events and throttle key steps are
taken from the recording, on whichever side of the step fits (15 frames); if a key changed during
a frame, the stored raw target tells which state the game read.

Also confirmed by running, outside the recordings (one trial each, mission-end code read):
good landing; crash for gear up (with or without flaps), off the runway, bank 8 degrees,
pitch -12, pitch +7 while slow; no crash at bank 3 or pitch -8; "damaged" for brake with throttle
400; the ground crash and damaged plane reports.

## Read from the code only

- Ctrl + arrows, both keys of an axis at once, keypad throttle keys, `L`.
- Folding bank into heading in a vertical stalled dive.
- Engine-out flag (FC97 bit 3: no fuel burn, throttle runs down). Another bit (20h) makes any
  ground contact a crash.
- The joystick (above), and the mouse input path (not decoded).

## Unknown

- What a map unit is in real distance (only the ratio to the altitude unit is assumed).
- What happens after stopping on the runway (a ground-crew or mission-end branch at speed 0).
- How damage from enemy fire changes the flight values beyond the flags above.
- The self-levelling also starts when the byte at 581B is 100; what that is.
- Take-off and landing on the other runways and theatres (same code).

## Differences from the other release's notes

- Pitch and bank decay only when self-levelling; otherwise they stay.
- The large stall shortfall is the departure branch (nose drops), not a divide overflow; the small
  shortfall divides safely and sets no flag. A divide-overflow handler exists (it saturates).
- Flaps lower the stall speed and add drag; gear only matters on landing; the 153 drag is the
  speed brake. Turn from bank is per frame, not per tick.

## Views (keys 9ECD, views A81D and A894-A9E8, zoom A098)

F1 front, F2 rear, F3 left, F4 right, F5 front over the whole screen, nothing of the cockpit (height 0 in A803), F6 behind, F7 from the south facing
north, F8 from the north facing south, F9 straight down. F6-F8 stand 180 units off and 16 above (PgUp/PgDn:
steps of 20, 140 to under 1000), F9 is 1792 above (steps of 160, 600 to under 6000). The angles are in
2048ths of a circle. Side views swap the plane's pitch and roll. Cockpit window heights: A803.

## The two planes (read from code, 2026-12-31)

EEEDh holds the choice of the menu: 0 the F-22, 4 the F-29. The start of a flight (EEECh) sets from it:

| | F-22 | F-29 | where |
|---|---|---|---|
| model, shadow (player library) | objects 0, 1 | objects 2, 3 | EF0Bh |
| drag with the speed | 6 | 5 | 5362h |
| speed brake | 99h | 9Fh | 53C6h |
| speed hold decides every | 64 ticks | 32 ticks | mask at 5013h |

So the F-29 is the faster one and brakes harder. The JavaScript version flies the F-22 only.

## The advanced model (ours, optional)

Not the original's: `native/src/flight_advanced.c`, the default (owner, 2026-12-31; `advanced-flight 0` is Classic; launcher, Gameplay, Flight model: Classic or
Advanced; also the menu bar in flight). As close to the original's feel as real flight allows (owner, 2026-12-31). Still the
original's step: everything on the ground, take-off and landing rules. Not built: sprung wheels. The
enemy's planes fly by the same laws, each kind with its own numbers (table `PLANE`): docs/combat.md, "Flown by the advanced model" and "Planes that break". Missiles keep the original's motion.

**The idea** is that of real flight models, such as JSBSim's F-16, in small (the principle; no code or data of theirs), and the owner's
words: three vectors, thrust, inertia and gravity.
- **Inertia:** the plane goes on the way it went. The stick only turns the nose, as fast as the original's. The angle between the nose
  and the way of the plane makes the wings lift, and that brings the way round to the nose, in 0.6 s. So the nose can be up and the
  plane still sink. Let go, and the nose stays where it is, and the plane comes after it.
- **Thrust** pushes along the nose, wherever the plane is going.
- **Gravity:** 155 units a second a second, what the original's speeds going up and down come to; 1.35 times that in steep flying.
- **The wings' limit:** one weight from the stall speed on, more only from 165 kt at sea level, by the square of the speed and less in
  thin air. The tail turns the nose by the square of the speed too, below 280 kt.
- **A bank** tilts the lift: it turns the plane, and what is left does not hold it up. Up to 55 degrees the game gives back 80% of
  that, less from there, nothing at 85. On its side the plane falls: about 480 units in 2 s, the nose 15 to 30 degrees down.
- **Stall:** below the original's stall speed at 1 g, for lack of lift, and for nothing else. The original raises that speed by its g
  reading, which is 9 on the side with no pull at all.
- **The g to read** is the lift's: 6 to 7 for an arrow, up to 9 with Ctrl, when the wings can. Between them and the blackout: half dark
  after 2 s of 9 g, black after 10; at 6.5 g 4.5 and 22 (`flight_strain`). Trained pilots pass out after about 10 s of 7 g and more.
  Red starts at the original's -2.4 g and is full in 1.33 s, not 2 (`RED_FASTER`): negative g is the harder to bear (owner).

**No steps** (owner, 2026-12-31). The original's top speed and stall speed are tables with one number for each 4,096 ft and each g: 612 kt,
then at once 692, 788, 896. Here they go gradually from the middle of one to the middle of the next (`between`), and near the top speed
the air holds the plane back more and more (`NEAR_TOP`) instead of stopping it dead. Steps that are left, for the owner to decide: with
the nose level the plane starts to sink at once by some 290 ft a second when it gets faster than about 92 kt (the original's lift, 4/3 of the stall
speed); at the stall speed the roll stops answering at once; the speed ends at 1,023 kt (a steep dive) and the height at 65,535 ft.

**The same as the original**, in `native/tests/test_flight_advanced.c`, which flies both and prints the table: roll rate, nose rate
from 500 kt on, turn with a pull at 400 kt (up to 16% less), climb and sink with the wings level, thrust, drag, top speed, stall speed,
brake, fuel, damage, speed hold. **Not the same, for it would not be real:** its nose rate below 500 kt (at 300 kt it gives 60 degrees a
second), and a turn that is as quick at any speed. Ours is slower when fast and when slow.

**Loops** come out of the forces; nothing is scripted. Beyond 30 to 50 degrees between nose and way the wings let go, and the engine, fed
from below, gives 30% less; then the plane falls belly first until the air from below turns the nose down.
A full arrow at full throttle from 10,000 feet (2500 units), F-22:

| From | What happens |
|---|---|
| 300 kt | the nose goes up to 80 degrees and more, the plane stops, hangs and falls |
| 350 kt | a short stall near the top at 87 kt, then over |
| 450 kt (owner: must be enough) | round without a stall, 172 kt at the slowest; lowest point 5,000 feet |
| 600 kt | 242 kt at the slowest; lowest point 8,500 feet |

The bottom, from the nose 60 down until it is level: 2.7 s, and then the plane sinks on for 0.4 s. (The version before: 1.6 s and 0.1.)
Let go in the hang from 300 kt, the plane flies again in 4 s; levelled with L it is 6,000 feet below its top. Straight up with the
engine off it slides back nose up for 1.8 s, and L has it level 8,500 feet below the top. With the engine still off, a pull held all
the way back there only costs speed, and ends in the ground.
The original gains speed in a loop, and from 400 kt on ends in the ground.

**Also:**
- Rates build up and die away exponentially. (The original has a ramp of its own: 0.38 s to full roll, half of that back.)
- Self-levelling (L, and the autopilot when it is switched on) turns the nose to level whatever the bank, as the original's does, but
  the wings with it. The original does the nose first and often stalls in a steep bank meanwhile: of 693 attitudes and speeds tried at
  2500 units, it lost the plane from 214, the advanced model from none.
- The picture turns evenly through the vertical; the views from behind swing round there, as the original's do, for they follow the heading.
- Rough air (`flight_bumps`): slow rocking and quick small jolts, in gusts, all of it low down and a third high up, none on the
  wheels. It shakes the picture only, at most about 1.6 degrees of bank and a third of a degree of the nose: course, aim, autopilot
  and landing never know of it. Up to half as much again in a cloud; it fades while the autopilot flies. `ROUGHNESS` is its strength.
  It comes from the tick count alone, so the same moment always shakes the same.

**The original in a bank:** its load factor (10/cos) is only a reading that costs thrust and raises the stall speed; its lift falls with
the cosine of the bank. It looks held because at speed the plane climbs with the nose level: at 800 kt it still climbs at a bank of 60.
Height lost against wings level, units a second, after 2 s of the bank (F-22, 2100 to 2400 units up); ours goes on growing:

| Speed, bank | Original | Advanced |
|---|---|---|
| 400 kt, 30 / 45 / 60 / 75 | 14 / 31 / 53 / 89 | 26 / 55 / 97 / 277 |
| 600 kt, 30 / 45 / 60 / 75 | 23 / 53 / 91 / 146 | 37 / 78 / 137 / 340 |
| 800 kt, 30 / 45 / 60 / 75 | 33 / 75 / 129 / 203 | 47 / 100 / 176 / 399 |

**To tune:** the constants at the top of the file.

**Input.** Besides the arrows it takes a stick, `FlightControls.roll` and `pitch` from -1 to 1. The response is in proportion: half
the stick, half the rate, for the pull in a turn too; all the way is the same as an arrow held, to the bit. A dead zone or a curve belongs to
the joystick code, not here. On the ground, still the original's step, a stick counts as an arrow from half way on. The classic model
has the original's own way for a joystick and knows only arrows else.

**State.** `FlightState.air` holds what whole numbers cannot: roll rate, pull, how far the nose is above and beside the way of the
plane, and the fractions of the three angles. All zeros mean settled, so whoever sets the plane down somewhere (start, god mode, the ground) clears it.
All other fields keep the original's meaning and stay the truth: the position is added to in 16.16 as ever, and an angle set from outside is taken.
The step in the air is always 1/100 s, so the flight is the same to the bit however the frames cut the time.
The setting "Turn speed" is the original's and does nothing here.
