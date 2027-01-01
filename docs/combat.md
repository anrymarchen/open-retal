# Weapons, projectiles and damage

Our X.EXE (v2). Code offset = file offset - 512. Rules were read from the code; "Confirmed" lists
those also checked against recordings of the running game.

The reference implementation is `src/combat/` (`rules.js`: tables and arithmetic, which
`check-combat.js` runs against the recordings; `core.js`: state). Tests: `src/combat/combat.test.js`.

## In the port
- Enemy aircraft fly their patrols, attack, and can be locked and shot down (see Enemy aircraft).
  In a mission group, ground launchers fire too (see Ground launchers). No ECM or stealth.
- A destroyed object scores its points once and its wreck gets its own strength once. The option
  `originalScoring` repeats the original's loop.
- "Being drawn", for the lock: inside the range square (`src/classic/range.js`) and inside the
  picture, with the object's largest half size as margin. Ground objects are visited in placement
  order; the last one wins. (Our reading of "draw tree": a guess.)
- The lock box is in view space, which is half the world's size: a ground weapon takes an object
  within 80 units of the line of sight and 3 x range.
- As in the quick mission: 99 of each store, 1760 cannon, nothing counted except chaff and flares.
- CSW, MRASM and ASALM place 5, 7 and 8 explosions from the game's tables, also when they hit the
  ground (a guess). CSW's area damage is left out (off in the quick mission).
- Radar: the aircraft, on the left screen. The other lists it plots hold mission units only.
- Which side the first missile leaves from is a guess; after that they alternate.

## Pictures
- **Explosion sprites**: RETAL.00 #14, 4 bits a pixel, colour 3 clear, from the sheet offsets of a
  table found by `be ?? ?? 80 fd 09 72` (6 bytes: offset, bytes a frame, half width, half height;
  8 sizes of 6 frames, 48x48 down to 8x4). The sheet's place in the segment: `8e 06 SS SS ba ?? ??`,
  SS from `8b f1 8b d3 8e 06 ?? ??`.
  Size by half the depth `c` (cannon impact: 2c): below 0x300, 0x480, 0x600, 0x900, 0xC00, 0x1200,
  0x1800, 0x2000; nothing below 0x20 or from 0x2000. Frame 0 while more than 50 ticks remain, then
  one every 10 ticks.
- **Projectiles**: objects 8..17 of the player library (RETAL.01 #8) in weapon order, 5 chaff, 6
  flare. **Wrecks**: the object of RETAL.01 #11 whose code is the wreck word.
- **Lamps**: with launch-ready the ARM lamp (left edge) lights. LOK and LCH stayed dark with a lock
  and with launch-ready.

```
cd emulator                        # start the game, enter the quick mission (emulator.md)
node record-combat.js all          # or run names; writes capture/combat/NAME.json
node check-combat.js               # each rule, one frame to the next
node check-combat.js --plant       # one wrong constant per rule: listed rules must fail
node check-combat.js --plant-cone  # the same for the guidance cone
```

`record-combat.js` patches memory only: position writes off (`freeze.js`); weapon, target, decoy
counts and weapon damage written before a run.
## Object records
Records live in the **stack segment** (20000h above the program in DOSBox), variables and list
heads in the program segment. `bp` points at a record.
| Kind | Size | Where |
|---|---|---|
| player | 51h | offset C00 |
| cannon rounds | 51h x 6 | fixed array at CA2 |
| explosions | 35h x 8 | E88-1030, used round robin |
| chaff, flares, parked effects | 35h | free and active lists |
| missiles (player, enemy) | 5Ch | free and active lists |
| aircraft | larger (recorded ones are 1EDh apart) | list 2F1A |
| scenery | 35h | tree root 2F10 |

A list is a head word; the free list sits 2 bytes below the active one and the draw/hit tree root
2 above it. Player missiles: free 2F36, active 2F38, tree 2F3A. Enemy missiles: 2F3C/2F3E. Chaff:
2F42/2F44. Flares: 2F48/2F4A.
| Offset | Field |
|---|---|
| +0, +4, +6, +8, +A | list link; search-tree children (split on X, then Z); draw-tree links |
| +C/+E, +10/+12, +14/+16 | X, Y (down), Z as 16.16 (low word first) |
| +18, +1C, +20 | view-space x, y, depth (32 bit; depth is half the distance) |
| +24, +26, +28 | pitch (+ nose down), heading (clockwise from north), bank; 2048 to the circle, doubled as table byte offsets (mask 7FEh) |
| +2A, +2C | shape, draw routine |
| +2E, +30 | hit points (for a projectile: its damage), type code |
| +32 | flags: 80h cannon slot free, 40h queued for area damage, low 2 bits explosion kind |
| +33 | expiry time (tick counter FA00) |
| +35..+46 | missile: 3x3 orientation matrix; rows +35 (side), +3B, +41 (nose, Q15: X, down, Z) |
| +47, +49 | speed; callback (aircraft, falling) |
| +4B, +4D, +4F | previous X, Y, Z (high words) |
| +51, +53, +55 | guidance accumulators: pitch, heading (5 fraction bits), bank |
| +57, +58, +5A | bank limit / 2 (FFh); target record, 0 = none; guidance start time |
## Order in a frame
Flight step; view projection; cannon move and expiry; missiles (player, enemy); decoys; enemy
launches; explosion expiry; drawing; player collisions; **cannon hit test, then missile hit test**;
damage effects; queued area damage; target lock; HUD and screens; **keys** (fire, decoys, weapon
change). So a shot is created at the end of a frame, at the player's position, and first moves in
the next.

`dt` = ticks since last frame (100/s, at most 25); `dt88 = dt*256`.
## Weapons
Index in ACFB; counts at E151 (bytes, indices 0-8) and E15A (cannon). Names are read by offset
from E0C5. **Enter** selects the next index with a count above 0, wrapping, and drops the lock. A
damaged weapon system (FC97 bit 1) leaves only the cannon.
| # | HUD name | Locks on | Sight | Notes |
|---|---|---|---|---|
| 0 | AIAAM | aircraft | ring with small W | |
| 1-3 | AMRAAM, AIM 9R, ASRAAM | aircraft | ring with W | |
| 4 | BACKWINDER | aircraft | ring with W | launched backwards |
| 5 | MAVERICK | ground | cross | |
| 6 | CSW | nothing | cross | area damage on impact (see Damage) |
| 7 | MRASM | ground | cross | the only shot that can hit flat objects (runways); 7 blasts |
| 8 | ASALM | ground | cross | very high damage; 8 blasts |
| 9 | CANNON | nothing | gun ring | |

Per-weapon tables (load from the player's files; never copy in):
| Table | Entry | v2 | Found by (`??` = address) |
|---|---|---|---|
| shape pointer (filled at load) | word | FC3E | `d1 e3 8b b7 ?? ?? 03 06` |
| life, ticks | word | FCA7 | `8b 87 ?? ?? 03 06 ?? ?? 89 46 33` |
| speed (negative = rearward) | word | FCCF | `8b 9f ?? ?? 0b db 79` |
| lock class (0 air, 1 ground, 2 cannon, 3 none) | byte | FC9D | `8a 87 ?? ?? d1 e3 8b 97` |
| range | word | FCBB | same match, later operand |
| which scenery types can be locked (types below 69h) | byte per type | FCE3 | `83 fb 69 1a c0 22 87 ??` |

Type code = 3E8h + index, and **damage = the hit points word of the projectile's own shape**.
Loads: the arming screen fills E151 per store station; the quick mission gives 99 of each store,
shows the stations empty, and the cannon has 176 rounds (HUD appends a 0: "1760"). Ammunition is
only counted when the level byte EDC5 is at least 1, the mission number F4E0 is below 62h and byte
885A is 0; in the quick mission nothing runs out.

**Fire (Space)** needs a count above 0 and, for missiles, a free record. No lock, range, G or angle
condition exists. One press, one shot; held, the keyboard auto-repeat sets the rate.
## Cannon
- A round is an object, not an instant test. Six slots; no slot, no shot. So at most 6 in any
  1.1 s; holding Space fires one a frame until the slots are full.
- Starts at the plane's position, direction = the nose: `(-sin h cos p, -sin p, cos h cos p)` from
  the flight model's heading and pitch. No dispersion, no gravity, plane speed not added.
- Each frame `pos += dir * step`, `step = dt88/2 - dt88/8` (dir in Q15, position 16.16): 48 units a
  tick. Life 110 ticks: range about 5280 units.
- Removed when the clock passes +33, or on reaching the ground (small explosion).
## Missiles
**Launch.** Position = plane. Stores 0-5 are moved 84 units along the side row of the plane's
matrix, alternating left and right (a self-modified operand flips each shot); on screen and in the
records that is 42 units. Pitch, heading, bank = the plane's (rear weapon: mirrored pitch, heading
+180). `speed = |table|`, `expiry = now + life`, guidance starts at `now + 5`, target = the lock at
that moment (0 = flies straight for ever). Matrix built from the angles at 1FCE with the sine table
(flight.md): nose = `(sin h cos p, sin p, cos h cos p)`, products as `(a*b*2) >> 16`.

**Motion.** `d = (dt88 * speed) >> 16` (unsigned); `X,Y,Z += nose * d` in 16.16. So units a tick =
`speed / 512`. No gravity, no drag, no bombs as such: every store is a straight or guided missile.
There is no self-destruct blast: at expiry it vanishes; at Y >= 0 it is set on the ground, explodes
and is removed next frame.

**Guidance**, each frame before the move, when it has a target and its start time has passed:
1. Aim point = target position; for aircraft (types 52h, 53h) and the player add the signed high
   byte of each nose component (+42, +44, +46) as lead.
2. `heading wanted = atan2(dx, dz)`, `pitch wanted = atan2(dy, max(|dx|,|dz|))`, using the
   arctangent table (found by `bb ?? ?? ba 40 00 3b 07`; search order at 1493).
3. If the heading error is 90 degrees or more, **the target is dropped for good**.
4. `rate = min(dt88, 0AFFh)`. An "axis step" is:
   `p = signed16(error << 5) * gain`; add the low word of `p` to the accumulator;
   `angle = (angle + 2*highword(p) + 1 + carry) & 7FEh`.
5. Pitch: axis step, error = wanted - pitch, `gain = rate >> 3`, accumulator +51.
6. Bank: wanted bank = `7FEh - headingError`, limited to +-`2*[+57]` (FFh for the player).
   `gain = rate*3 >> 3`, halved if the bank error is within 40h. Accumulator +55.
7. Heading: `+53 += (sign-extended 11 bits of ~bank >> 1) << 4; heading = (+53 >> 5) & 7FEh`. The
   missile turns by banking. (Shift 4 for the player's; 4 or 3 for enemy missiles, see ECM.)
8. Rebuild the matrix.
## Hit test
Only objects whose centre is within 1024 units (400h) of the projectile's present position on both X and
Z are tested (tree search 3257, called at 97EB with cx=400h; 16-bit differences, inclusive). So a very
wide object, such as the hill of type code 43h in the Pacific, stops no shot far from its centre. The
port applies this to the player's shots, not to the plane's own collisions.

Each frame, after moving, every projectile is tested against the trees listed at 318C (scenery,
mission objects, aircraft): a box sweep, **each axis on its own**, between the position now and the
previous one against the object's half sizes (shape words +16 X, +18 Y, +1A Z). With
`a = object - now` (signed 16 bit): if `a >= 0` the axis overlaps when `a - H < 0` or
`object - H - previous < 0`; else when `a + H >= 0` or `object + H - previous >= 0`.
Missiles shrink H by `H >> 5`; cannon rounds do not. Objects with zero height cannot be hit, except
type code 2Ah (runways), and those only by MRASM (type 3EFh): both are needed (986D-9881). A missile may be below the ground for one step,
and only then crosses a flat object; it is set on the ground in the next (3CC1). Queued objects (+32 bit 40h) are skipped. A hit consumes
the projectile, also on an indestructible object.
## Damage
Shape words: +1C code, +1E points, +20 hit points, +22 wreck (bit 15 set: replaced by shape
`[2F5A + ((~w << 1) & 3FFF)]`; else the object is removed).
- Negative hit points: indestructible. Otherwise `hp -= damage`; above 0, nothing else.
- At 0 or below, score += points (F703 area; found by `26 8b 45 1e 99 01 06`), and with a wreck:
  `left = hp; hp = wreck.strength; if strength < 0 stop; hp += left` (16 bit).
  **Until that addition carries, repeat, scoring the original's points again** and adding the same
  wreck's strength again. Because `left = 0` never carries, an exact kill loops until the sum
  wraps: a 300 hp object hit for 300 with a 10000 hp ruin ends at 4464 hp and scores its points 7
  times. A heavy overkill on a weak ruin scores many times too. This is the original's behaviour.
- Destroyed aircraft (52h/53h) get a falling routine (3708/3739) instead of removal; crash gives
  the "splash" message and counter EDD9 goes up.
- Removed objects raise a per-type destroyed counter (302E + type) and lower 30C5 + type; the
  mission scripts test these (types below 97h).
- **Explosions**: the pool at E88, at the point of impact, 63 ticks, three kinds (flag bits 0-1):
  0 object destroyed or missile impact, 1 cannon impact, 3 used by another caller (419F).
- **CSW** (type 3EEh): queues objects of trees 2F14, 2F20, 2F24 within +-0DC0h for 210 damage, one
  a frame, only if byte FC8E bit 4 is set (it was clear in the quick mission), plus extra blasts.
- MRASM and ASALM place 7 or 8 explosions from offset tables at 40F7 and 4113.

### The player
Hit by an enemy missile (40-unit box): an explosion and random bits of the damage word FC97.
Flying into an object ends the mission (F3B0 = 9), but an aircraft (types 52h, 53h; F1EE) only damages: an explosion and
the bits of a hit on a damaged plane, in every frame of contact.
**Repairs** (F1A9-F1C1): every 1000h ticks, 41 s, systems that were only hit (FC98) and not put out (FC97) work again, with the
panel's message 18h for 250 ticks and a beep. Of several panel messages the lowest slot shows (B248-B2C8): eject and the
threats before "well done" (16h), that before this one and the structure's (26h). What is out stays out. In the port since 2026-12-30.

FC97 bits: 01 messages can linger; 02 only the cannon, no weapon change; 04 HUD target information
off; 08 engine out (flight.md); 20 "major structure damage", fuel drains a further `8*dt` a frame;
80 fatal: eject warning, then explosions on the plane. No damage ends a flight in the air (checked
with the owner, who played the original): it ends on the ground or in an object; ejecting is not ported.

**Fire and failing systems** (read from code, not recorded). A hit on an already damaged plane
(F219) calls 4380: 3 in 8, one of the three displays (records B501, B50F, B51D: radar, weapons,
map) drops to mode 0, which copies random video memory (B8F3). With a fuel leak or a fatal hit
(42CC) fuel drains and explosions go off on the plane every 10-66 ticks, twice as far apart with
only one of the two; 600h ticks after the last undamaged frame a fuel leak sets FC97 to FFh
(4314-4332), and every later interval may take a display. In the port the noise is random speckle, in the shares
counted from a DOSBox screenshot (2026-12-29, fire set by writing A0h to FC97). Seen
there too: the HUD's symbols die at full burn but its frame and the flashing "vector" line stay;
the explosions of the fire make no sound (4153 skips 41D9); one FIRE lamp is lit until then, both after (B093 bits 40h, 80h); EJECT stays up; the fuel
empties in some seconds and FUE goes amber, then red. Not ported: the random amber lamps (48A0).

## Chaff and flares
- **C** chaff, **V** flare (named from the key letters). Counts B5A0 and B5A8, 9 each. One press, one decoy, count - 1.
- A decoy starts at the plane, falls `dt` units a frame (no sideways motion), lives 256 ticks,
  and goes if it reaches the ground.
- At launch, the first enemy missile aimed at the player whose type the decoy can fool is
  retargeted to the decoy, always: chaff fools every type except 3EBh, flare every type except
  3E9h. Enemy warnings name infrared and radar missiles.
- **E** (ECM, B093 bit 2) lowers enemy missiles' heading shift from 4 to 3 (half the turn) and
  changes their launch values. **S** toggles B093 bit 1 (stealth; the radar shows noise).
  Attack range (3780-37A7), squared distance over 65536: `200h + level * 20h` (78h more when byte
  EAB7 is 2 or above, meaning not known); without ECM take 1DAh off, and then without stealth add
  9Eh. EAB7 is the theatre (4464: 0 Arizona, 1 Pacific, 2 Middle East, 3 Europe), so the 78h is
  for the last two. At level 1 and EAB7 0-1: E4h plain, 46h in stealth, 220h with ECM on, stealth
  or not. Tested only when an attack starts. Under ECM every enemy missile, launchers' too, waits
  14h ticks before homing and has bank limit 7Fh (3B1D); its lean shift is 3, not 4, for as long
  as ECM is on (3C98). Stealth does nothing to a missile in flight. Speed and height play no part.
- **LOK** lights for 32h ticks when an attacking aircraft has its nose within 54h of the plane
  (38E1), **LCH** for 50h ticks at every enemy launch (3B22; F314-F364).

The level (EDC5) is the pilot's rank, 0 to 4; the quick mission sets 1. It gives the missiles
per aircraft (361F: 1, 2, 3, 4, 4), how often an aircraft drops decoys (never at 0, else when
`random & 7` is at most the level), how far a launcher reaches (`(level + 1) * 1024`), the attack
range and the hard turn's speeds (from 3).

## Target lock
- One target word, ADFE. **Automatic**: with a missile selected and no target, every frame picks a
  candidate from what is being drawn; the last one visited wins (not the nearest or most central).
- Air weapons: types 52h, 53h, 96h, view `|x|, |y| < 120`. Ground: type below 69h marked in the
  FCE3 table, view `|x|, |y| < 40`. Both: depth < 1.5 x range. View values are the high words of
  +1A, +1E, +22: a tube of fixed width in the world, not a cone.
- Kept while the object stays in the draw tree (in view); dropped otherwise, when the weapon
  changes, and when the object is removed.
- **T** beeps and searches again at once. It does not step through targets.
- HUD: the locked target gets a marker. Within 400 depth it flashes. With 400 <= depth <= range
  and a free missile record, byte B10B bit 4 is set (read as the launch-ready lamp). Air targets
  also give "enemy in sight".

## Radar

Of a mission's units only some types are on the radar: each type has its list (4EE7h), and the radar reads
five of them (315Ch). Never shown: the train (5Ah-5Fh), types 45h, 46h and 55h (some vehicles, tanks and ships) and
launchers (64h) until they fire; then the missile is (2F58h). Until 2026-12-29 the C version showed every unit.

What is destroyed leaves the lists the radar and the launchers' code read, for the list of wrecks (2F0Ah,
9940h). The C version kept wrecks among a mission's units until 2026-12-29: they stayed on the radar, and a
destroyed launcher could still warn and fire. `test_missions.c` destroys every unit of all 97 missions.
- **R** steps the range down, 20 (default, "20m"), 10, 5, 2, then 20 again: BACC = 9..6 (operand of `mov cl`),
  box half-width B983 = `0A00h << (BACC-6)` = 2560, 5120, 10240, 20480.
- Left screen (drawing B92C, plot BAC8): contacts from trees 2F1C (aircraft), 2F18, 2F58, 2F14,
  2F20. Rotated by the plane's heading; `px = right >> BACC`, `py = forward >> BACC` around the
  centre (64, 173); shown inside radius 20 px. The products' high words are half the real ones (sines go
  to 32766), so a pixel is 1024 units on "20m": checked against the aircraft records in memory. Colour 13 if the
  object is lower than the plane, else 15. The sweep is decoration (B95A): from (64, 172), 22 pixels
  long, colour 5, a step every 8 ticks, 64 to a full turn, no effect on contacts.
- A second drawing (B9B7, plot BB2B) is a forward wedge at radius 70; which screen state selects
  it was not found.
- The warning receiver, the round scope top right (AAD1-AB30, plot BAFC): 512 units a pixel, radius 11,
  centre (239, 127), within 1400h units; aircraft (2F1C) white, enemy missiles (2F40) red. It works in
  stealth and shows nothing outside the war zone.
- Under stealth the radar page is noise only, without the range.

## Missile camera
Middle display, third page (B5F8-B72B): the view from the newest missile along its nose, 64x52, with a black
cross; 50 ticks of static after it is gone, then "tracking lost". The original draws only 4000 units far;
the port draws as far as the main view, in the same picture mode (`native/src/camera.c`). Our earlier view
of the target is kept behind `--target-camera`.

## Messages
`ax` = ticks to show, `bl` = slot (even, 0..2Ah); routines B2E9 / B2DB (with a beep) / B2CA
(clears others). Expiry per slot at B437, text pointers at B461; characters from 68h up are phrase
tokens (pointer table 5CE8 + 2*c). Combat slots: 8 eject; 0A/0C infrared / radar missile; 0E
"splash" (aircraft shot down); 14 "enemy closing" (enemy launch code, 3820); 20 "enemy in sight";
26 structure damage; 28 outside the zone. No "tracking lost" text is in this table.
- Seen in the original by writing each bit of FC97 (2026-12-28): 01 lights the COM lamp, 02 WEP,
  04 R/D, 08 ENG, 20 both FIRE lamps; the same bits of FC98 light COM, WEP and R/D in amber
  (the port does both; FC98 is the high byte, which every hit sets at random, F1F4-F21E). The FUE
  and ALT lamps follow fuel and height (F2B9-F30E). Slot 0E is the kill message. A message's
  first byte is its column: in the port x = 158 - 2 x length.

- How the lamps are drawn: classic-picture.md.

## Keys
Space fire, Enter next weapon, C chaff, V flare, T search for a target again, R radar range, E ECM,
S stealth. Handlers: word table at A1CD indexed by key code (lower case folded to upper).

## Confirmed
26 recordings, about 5000 frames, quick mission (Middle East). No error in any checked frame:
- cannon: life, direction, flight (position exact to 1/65536), removal time;
- missile launch: life, speed, 5-tick delay, angles, side offset (within 3 units);
- unguided missile position exact (2 frames were sampled mid-frame and match a neighbouring `dt`);
- guided missile position and all three angles exact (63 frames), target kept;
- removal at expiry;
- lock criteria at acquisition (4 cases);
- hit box (6 hits), hit points with wreck chains and score (6 hits, including the wrapping loop);
- decoy count, start, fall, life; Enter order; radar range steps;
- on screen: HUD names and sights of weapons 0, 1, 5, "1760 CANNON", radar "20m".

## Read from code only
- Lead on aircraft, dropping a target at 90 degrees (no recording lost one).
- Zero-height and MRASM exceptions, indestructible hits, H shrink (hits were not marginal).
- Ammunition counting at harder levels, arming screen loads, weapon damage.
- Decoy retargeting, ECM, stealth (no enemy missile was recorded).
- Area damage, explosion kinds and patterns, falling aircraft, counters.
- Player damage bits; radar contact placing and colours; small scope; launch-ready marker.
- Messages other than those seen; names of weapons 1, 3, 7.

## Unknown
- What lights LOK and LCH (dark in captures with a lock and with launch-ready).
- What the lock and launch look like against aircraft on the HUD.
- Which state selects the wedge radar.
- Whether cluster (area) damage is ever enabled (FC8E bit 4 and who sets it).
- How cannon fire and missiles behave at altitude limits or across the map wrap.

## Enemy aircraft
The quick mission (Middle East, read from the running game) has 23 aircraft (type 52h, hit points
80, speed 4000, list 2F1A) and no ground launchers (lists 2F2A, 2F58 empty). Byte FC8E is 3, so
**FC8E is not a set of switches**: it holds the bits of the tick counter that changed during the
frame (FA12, F159), so bit 6 is set every 64 ticks and bit 7 every 128. So these aircraft do attack
(an earlier note here said they only patrol).

- **Turning and flight** (3D55, 3E45) are the missile's guidance and motion, with no 90 degree
  cone and heading shift 0 (4 while falling). Bank limit FFh assumed.
- **Patrol** (35CF): four points around where the aircraft appears, `(x-1024, y-512, z)`,
  `(x, y, z+1024)`, `(x+1024, y-512, z)`, `(x, y, z-1024)`, y down. The next one is taken when
  the squared distance is below 2^24 (37AB). The x of the first point is then overwritten by a
  list link (the aircraft's record address less 35h), which puts it far away: they fly long legs
  between it and their place. Without this they would change point every frame and roll to and fro.
- **Hard turns** (3DAF): once in 128 ticks, with chance 99/256, a new bank limit (2Ch-FFh) or,
  if the draw is below 2Ch, a new speed (about 2500 to 4800). Steering and these changes match
  replayed frames of the original.
- **Shot down** (3708/3739): it dives at the point `2 x speed` units ahead on the ground (limit
  FFh, shift 4); on the ground it explodes, "splash" is shown and the kill counter goes up.
  In the port it can still be hit while it falls (owner, 2026-12-31): the hit shows, without further points.
- **Attack** (377D, 3823; `threat.js`): from tick 200, checked every 64 ticks, when the squared
  distance over 65536 is 4 to E3h (about 3900 units; ECM and stealth change it, not ported). The
  aircraft steers at the plane. Infrared when that number is below 62h, else radar; from B0h it
  only chases at full speed. Heading within 7Eh units: it matches the player's speed (+16, held in
  C00h-1500h); within 1 unit it fires on the next frame and goes back to patrol. It gives up below
  a height of 128. Two missiles each at level 1. Chaff fools radar (type 3E9h), a flare infrared
  (3EBh). Outside the war zone the player cannot be hit (F1C6).
- Not as the original: read from code only, no attack was recorded; byte F103 is taken to be 1;
  the random part of the speed limits (3A29) is left out.
  The closing and missile messages (slots 14h, 0Ah, 0Ch) are placed on the panel's line
  and not checked against the game's wording.

### Flown by the advanced model (ours, optional)
With the Advanced flight model (one choice for all planes; owner, 2026-12-31) the enemy's planes have weight, lose
speed in turns and sink like the player's. They have pilots of their own, `native/src/combat/ai.c`: the original's rules above know
nothing of weight. A pilot only moves stick and throttle; `flight_advanced.c` does the rest. Nobody cheats.

| At 4,000 ft, one arrow's pull | F-22 | MiG (52h) | Bomber (53h) | MiG, original's rules |
|---|---|---|---|---|
| turn over 10 s from 400 kt, degrees a second (owner: 48, 46, 40) | 48 | 46 | 40 | up to 70, at any speed, losing none |
| 90 degrees of roll, s | 1.3 | 1.4 | 2.0 | |
| 250 to 450 kt, s | 2.9 | 2.9 | 3.5 | |
| top speed, kt (in a fight they ask for at most 750) | 810 | 810 | 810 | 672 |

In a fight MiGs also have the player's Ctrl, the harder pull, but only a part of it (table `SKILLS`, by the enemy's level).
- **Chase:** ahead of the player to cut the corner, nose on him for a shot, high and behind when about to shoot past, near 412 kt while
  turning hard. In front of him with no shot, a MiG goes round to his back from its own side; the second to come goes round wider.
  A bit bolder since 2026-12-31 (owner): also a harder pull and less time to notice (`SKILLS`).
- **Evade:** with the player close behind, or a missile after him, a hard turn across the line, up or down with it, then the other way. It
  takes a moment to notice (`SKILLS`). Chaff and flares as in the original.
- **Fire:** within the original's reach, nose within 13 degrees, not while being hauled round; a pause after each missile, and only so
  many in the air at once (`SKILLS`).
- **They keep apart.** Two that would pass within 450 units in the next 3 s turn away from each other, and from the player;
  on patrol their heights are 100 units apart. Those a mission puts on one spot start side by side.
- **They stay off the ground.** Many a mission places them at height 0, and the original's fly there. Ours start and fly
  no lower than 200 units (800 ft), and pull out in time; a hard pull-out may touch 650 ft. Below 1,500 units they do not
  stay on their backs.

Zulu Alert stays winnable (owner). A simple flown-by-program player against all 23 at level 1, 24 fights of 8 minutes, hits taken for each
plane shot down: original's rules 1.65, these pilots 0.7 to 0.85, and 0.14 with the original's rules steering planes with weight.

**Three parts, apart from each other** (owner, 2026-12-31): the flight model (how a plane answers stick and throttle), the pilot (moves only
those, as a player does: `ai_decides`) and the damage (`breakup.c`). Each has a file: `flight_advanced.c`, `combat/ai.c`,
`combat/breakup.c`; `combat/planes.c` joins pilot and plane. What goes together is said in one place there, `combat_fits`: the original's
pilots move the aircraft's record themselves and go only with the original's motion; ours need a model with a stick. Damage goes with
everything. The menu offers the flight model and the damage; the pilots follow the model.

### Planes that break (ours, optional)
"Plane damage and debris" (`plane-damage`, on by default; owner, 2026-12-31), in either flight model: the two choices have nothing to do with each other.
`native/src/combat/breakup.c` has the rules, `native/src/breaks.c` cuts the shapes from the player's own models as they load. The player's
plane never explodes or breaks in the air. Left by its pilot it leaves the same patch and pieces where it comes down (`breakup_player`), and
burns. With the pilot in it the picture goes black at once, in every picture and flight model, until the outcome: instant death ("Black screen after a crash", `crash-black`, Gameplay, Enhancements; off, the picture
stands still on the crash; owner, 2026-12-31; a view of the crash from outside was tried and taken out).
- A missile blows a plane to pieces in the air 10 times in 100 on its first hit, 45 on its second, 80 from the third on, also when it is
  already going down. Otherwise a wing or half the tail comes off with a torn edge. The cannon's rounds may do that too.
- Each hit of the cannon also knocks two or three small bits off the skin, which fly for a second or two and are gone (`chip`).
- A lost wing counts as shot down. The plane goes down as any other, its engine dead, rolling to the side of the wing that is gone
  (owner, 2026-12-31). A model with no lift on that side was tried: it tumbled in the air for up to a minute. A plane that lost
  only part of its tail to the cannon flies on, and turns its nose slower.
- No fire on it, in the air or where it came down: only the pilot's own plane burns (owner, 2026-12-31).
- On the ground: an explosion, the black patch that a tank leaves, and some 55 pieces, scattered the way the plane flew. They bounce, slide
  and stay, 1,200 at most; then the oldest go.
- In water, known by the colour of what lies there: the pieces fade as they sink, and the patch is white foam that spreads and fades. The
  original picture has no see-through colours: there it loses its pixels one by one.
- The lock stays on a plane that falls, until it blows up, comes down or leaves the picture; T lets go of it (owner, 2026-12-31). So for all
  planes that the advanced model flies. The original lets go at the hit.
- **Midair collisions.** An enemy plane is met by the player's wings too, not only by the middle of the
  plane as in the original, and also while it falls. It mostly blows up, else loses a wing, and counts as shot down. The player's plane is damaged as the original
  has it (`threat_rammed`). With "Plane damage and debris" off nothing happens to the other plane, as in the original (owner, 2026-12-31).
- The pieces hit nothing and score nothing, and have random numbers of their own.

With Classic they move as the original's do, its faults included.

In the port, not as the original:
- The quick mission's 23 aircraft appear at the program's fixed places (44A3h, copied in at 448Ah; x, height, z),
  heading north, the same in every theatre. The launcher (Flight) offers random places instead, ours, and with them a start in the air or on the ground (at the theatre's first base); none within
  6000 of the plane on both axes (owner, 2026-12-30).
- The model is the unit library's object with code 52h; the memory's shape was not compared.
- "SPLASH" is shown on the panel's message line; the original's wording and place were not checked.

- **Enemy chaff and flares** (36BC, 3AF5): an aircraft fired at with a lock on it drops them by
  turns, one time in four each 128 ticks, ten in all. Its chaff draws off a missile aimed at it;
  its flare does nothing. Read from code only.

## Ground launchers
`src/combat/threat.js`. The unit loader's class table (near 4EE8) puts unit type **64h** in list
2F2A. 3F95 (at most once in 128 ticks): from tick 2000 on (3807 is set once), with the plane
higher than 75, the first launcher within `(level + 1) * 1024` on both axes **becomes** a missile:
it moves to list 2F56, aimed at the player, with entry 9 of the life and speed tables, no start
delay, bank limit FFh (7Fh under ECM). Each fires once. The missile's guidance is the player's,
heading shift 4, with lead on the plane. A hit (40-unit box) or the ground ends it.

**Damage** (F206): a random word is OR-ed into FC97. The first hit is limited to `a & b & 7Eh`;
later hits may set any bit, 80h (fatal) included.

A new chaff or flare takes the first missile still after the plane; type 64h is fooled by both.

In the port, not as the original: read from code only, nothing recorded; launchers fire only in a
chosen mission group and at level 1; the random
numbers are ours; the missile's model is weapon 1's; "MISSILE" is our wording;
bit 01 (messages linger) does nothing.

## Wrecks and collisions
- **Wreck height** (9987): the replacement shape is moved to `y = -half height`, or 0 when its
  model has no point below its middle; a shape of height 0 goes to 0. Its type code is unchanged.
  The port stands every wreck on its lowest point instead: one shape (50 half height, lowest point
  30) otherwise floats.
- **Collision** (97EE): the projectiles' sweep against the plane, with the object's X and Z half
  sizes a quarter smaller; flat objects are skipped (except type 2Ah).
- The port does not lock a destroyed object again. Whether the original does was not checked (it
  keeps the type code, which would allow it).
- Untouched scenery sits up to 25 units above the ground in places, in the game's own data.

## Seen about enemies
| Where | What |
|---|---|
| 3F95 | periodic launch at the player from the ground (list 2F2A to 2F56), level from EDC5 |
| 364F-36B9, `call [bp+49]` | per-aircraft update; 36BC is a timed launch |
| 3708 / 3739 | falling aircraft |
| 3B1D / 3B3C | missile set-up: target C00, delay and life, bank limit 7Fh under ECM |
| 3CAE, 3CEE | missiles of 2F38, 2F3E, 2F56 share the player's guidance; FC8E bit 7 adds random speed and limit changes |
| 3644 / 3F10 | a marker keeps a removed target's last position for those aiming at it |
| F1CB-F225 | player hit and collision, damage bits |
| F28C-F310 | lamps word |
| 9662, 9A51 | mission conditions; per-mission scripts of counters and positions |
| records | aircraft +2F bit 7 = not lockable, +41..+45 velocity direction, hp at +2E |

In the port, cannon shots are at least 18 ticks apart (six a shell's 110 ticks), however fast
Space is pressed: a chosen limit, not measured in the original. A new shell is first drawn after
it has moved, as in the original's frame order.

Missiles and bombs: one for each press, as measured in the running original (five quick presses,
five Mavericks). Held, it repeats after a short delay (in DOSBox: one by 0.2 s, seven by 0.45 s);
the port waits 25 ticks and then fires every 10.

## The original's words
The repository holds none of them. `src/classic/text.js` reads messages, the war zone line and
the outcome screen's lines from the player's X.EXE when the page is built (slot table B461h,
phrases 5CE8h). Keep it so: name a message by its slot or key, never by quoting it.
