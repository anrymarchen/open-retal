# Moving and special targets: what is wrong, and what the original does

Checked 2026-12-29 over all 97 missions. The original was read as code (offsets into the program
image), not recorded running. Port results come from scripts on the JavaScript version; the C
version was read and had the same rules. Fixed in the C version on 2026-12-29; the JavaScript, no longer
developed, still has every fault below.

## Faults, most important first

- [x] **Tanks stand still** (type codes 54h and 55h): missions 4, 5, 6, 16, 19, 24, 31, 37, 50, 69, 77, 81,
  87, 90, 93. (73 and 84 work: their tanks have an ordinary route.) `read_route` stops at the first
  step it does not know, and these routes begin with 14h or 16h, so the route comes out empty.
- [x] **Bombers hang in the air** (53h): missions 2, 3, 28 (goal: shoot them down), 72, 75, 79, 92.
  `mission.c` only takes 52h as aircraft, so 53h become scenery: they do not fly or attack, and
  air-to-air missiles cannot lock on them. The original gives both the same set-up (3598). They have
  their own shape and 100 hit points; the port has one aircraft shape for all.
- [x] **The cruise missile cannot be locked** (96h): missions 41 and 95, each theatre's finale.
  The air search (972C) takes 52h, 53h and then `code - 52h = 44h`, which is 96h. `air_code` has 44h
  instead. The search must also look at it although it is a ground unit in the port.
- [x] **The Middle East cruise missile (95) does not move**: its route starts with step 0Ah.
- [x] **The cruise missile's height is fixed.** Step 06 is x, z, height; the port drops the height.
- [x] **Ships stand still** (45h, 46h, 28h): missions 56, 58, 59, 62-64, 66-68, and the trucks of 93.
  Route 4AB8, a square with sides of 1200, begins with 14h.
- [x] Vehicles face only north, east, south or west. In the original they face the way they go.

## Route steps the port lacked (table at 4768h)

| Step | Bytes | Meaning |
|---|---|---|
| 0A | speed, time | go straight on at this speed for 4 x time ticks; speed 80h = stand still |
| 0C | word | turn by this much |
| 0E, 10 | count | repeat the steps between them |
| 14, 16 | - | tank fight, see below |
| 18 | - | the cruise missile strikes: the flight ends, "nuked" (4849, ending 0Ch) |
| 1A | mask, base | wait a random time |

Vehicles in the port look one of 32 ways. Not ported: step 12, which starts all vehicles of a route
again together. The port deals the tanks their routes by turns, the same every flight.

Tanks take one of six routes at random (tables 4E53h for 55h, 4E5Fh for 54h) and start 128 units
further on both axes (4EC5).

**Tank fight** (4850-48E1): at step 14h a 55h is destroyed with chance (54h left) / 256; at step 16h a
54h with chance (55h left / 2) / 256. Both show shell bursts nearby. At 16h, with the plane near and
between 75 and 5000 units high, the tank may also fire at it: bursts around the plane and amber
lamps. A tank lost this way raises the same counter as one the player destroys, so it counts for the goal.

## The cruise missile's deadline and escort (missions 41 and 95; 2026-12-30)

It flies one lap over the map at 600 units a second, about 3/4 of a fighter's speed, and strikes 3 to 4 minutes after the
flight starts. That ends the flight and kills the pilot (outcome line 11, luck -100). The port let it fly on until 0.7.2.
It has 200 hit points: two AIAAMs, three of the smaller missiles or eight cannon hits; one hit only explodes on it.
Each fighter flies its own diamond, not a formation. One corner is not the diamond's: a list link overwrites its x
(3C6F on 35FB) with an address, which depends on the units before it. The port had taken the quick mission's
addresses, in reverse, for every mission; now `far_corner` in `core.c` counts them. In mission 41 it draws the first fighters
the way the missile goes. Read from code and checked on the one recorded address; launchers' extra memory is not counted.

## Not faults: hard in the original too

- **Missiles miss the cruise missile from the side.** The aim point is led only for 52h, 53h and the
  player (3D11-3D34). In a simulation with the port's guidance, against a target at its speed: 0%
  hits from the side, 86-100% from behind, 70-99% head on.
- **The gun works**, but the target is 5 units high to either side: level fire had to be within about
  5 units of its height.
- Ships have 700 to 1400 hit points: two Mavericks do not sink one.

## Works in the port

Trucks (45, 73, 91, 9, 18) and trains (46, 27, 39) move. SAM sites, trucks, tanks and trains can be
destroyed; some train cars and SAMs were not in the test because a neighbour took the shot, and the
hill by the Pacific sites is known (combat.md). Every goal of all 97 missions names targets that are there,
in the number asked for, and that can be destroyed.

## Tests worth having

For every mission: each unit with a route in the original has moved after some seconds; each goal
target can be locked by an air or a ground weapon.
