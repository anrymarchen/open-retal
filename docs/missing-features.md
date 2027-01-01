# What the C version still lacks, against the manual

Checked 2026-12-29 at `029939f`: the players' manual text (Baldrick, 1991) against `native/src` and the
original's key table (X.EXE v2, a1cd, indexed by character). Read from code, not all watched in the game.
Bits are given as masks (hex values), not as bit numbers.

## Wrong key (fixed)

- **Ctrl, not Shift, gives the stronger stick** (about 1.5x pitch, 2x roll). 5731 tests [2EF1] bit 4. The
  held-key bytes start at 2EEE, first key in the high bit: left Shift (2Ah) is 2EF3 bit 20h, right
  Shift (36h) is 2EF4 bit 2 (both tested at 2AF3 for capitals), so 2EF1 bit 4 is scan code 1Dh, Ctrl. The
  same bit removes weapons at arming (DECA), as the manual says. With `=` and `-` it is also Ctrl that
  gives 20 at once (9F60, 9F95); Shift does too, through `+` and `_`.
  `read_actions` in `main.c` and `docs/flight.md` say Shift.

## The war

- [x] N for the next day, the value of how the war goes, and the last mission it picks (missions.md, "How the war goes").

## Keys and systems in flight

- [x] Views F1-F9 and PgUp/PgDn (`native/src/views.c`). The free camera has no key (`--free-camera`); O shows the mission hint. The F1-F6 test keys are gone (area and mission are in the F10 menu).
- [x] Rear and side views with the original's cockpit: the pilot under the canopy, the sills (A831, AA4D).
- [ ] Original views not in the manual: 0 and F12 (a locked target), F10, F11 and 9 (A7CF).
- [x] Cockpit screens: 1, 2, 3 change the page of the left, middle and right display (order 1, 3, 2).
  Left: radar, attitude, approach radar; all noise under stealth. Middle: weapons, systems report,
  missile camera. Right: map, artificial horizon, plain map.
- [ ] Cockpit screens, not the original's yet: the target dot's scale and the horizon ball's pitch
  scale are our guesses.
- [ ] The parked target view (`--target-camera`): the owner may want it as an option.
- [x] E: ECM and its lamp: weaker enemy missiles, but aircraft hear it from farther off.
- [x] S: stealth and its lamp: the left display shows the game's noise pictures, aircraft attack from nearer.
- [x] H: HUD on and off (the glass frame stays; not compared with the original).
- [x] P twice: blank screen (boss key); a third P goes on.
- [ ] M: mouse steering (A04A); J and K: joystick and keyboard. A joystick works; it is chosen in the launcher.
- [ ] Keys in the table but not in the manual, meaning not looked at: D, I, X, full stop, some Ctrl keys.

## Lamps and warnings

- [x] ALT: amber under 500 ft, red under 200 ft (F2D6). ENG amber under 50% power (by the manual; F2ED).
- [x] LCK (enemy aircraft on you) and LUH (launch, flashing): LOK and LCH on the panel; colour and
  blink rate not compared with the running game.
- [x] RUN and THREAT by the original's code; all lamps drawn with its art (classic-picture.md).
- [x] The round warning receiver above the right display (combat.md, Radar).
- [x] EJECT stands down by itself after 256 ticks.

## Missions and menus

- [x] War update: map, front line and report for each day (menu.md).
- [x] Select base: the start is from the chosen base.
- [ ] Head to head: planned after v0.7, over Wi-Fi.
- [ ] Arizona: the manual says the plane cannot be damaged there. No such test found in X.EXE's damage
  code (F1C4-F222, only the war zone's edge, FC96 bit 0), so not added. To try in the running game.
- [x] Enemies fight harder with the rank (EDC5); the quick mission stays at level 1.
- [ ] Aircraft in missions fly our patrol, not their own routes (bombers, attacks on a place).
- [x] The two planes differ in model, shadow, drag, brake and speed hold (EEECh).
- [ ] External fuel tanks add nothing. What the original does is not checked.
- [x] Promotion (8793), since 0.7.8. Medals follow the manual, the Purple Heart by a guess.
- [ ] Not checked: that every mission can be won from start to landing.

## There and working by the code

Take-off and landing, throttle, supercruise (Z), flaps, gear, brakes, autopilot, level (L), eject, all nine
weapons and the cannon, chaff, flares, target search, radar range, damage, fuel, the moving map,
sound and Q, enrolment, arming, quick mission, mission list, pilot's log, best pilots, debriefing.

## The original's own bugs

Kept as they are (owner, 2026-12-31). Planned: one option in the launcher's Gameplay tab that corrects them, off by default.

- Enemy planes fly inside each other, and at height 0. Corrected where the advanced model flies them (docs/combat.md, "Flown by the
  advanced model"; owner, 2026-12-31); with Classic as they were.
- Select base: Arizona's first base stands in green like a usable one, but cannot be chosen.
- War update, March 1991 release only: a space too many before a full stop in one Middle East report.
- Mission 84: its tanks do not move with the front, though the war update names a battle's sector. To check: a bug or meant.
