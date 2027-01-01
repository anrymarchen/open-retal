# Missions (X.EXE, offsets into the program image)

## Which missions a theatre offers (read from code, confirmed for Europe's first list)

- 9501h: per theatre, a byte offset (counted from the next byte) to a list of pairs, one a war
  stage: first mission number, then a number whose use is a guess (missions to complete before
  the next stage; 128 = none). A stage's missions run up to the next pair's first number.
  Code at 94BE, 94E4.
- 8F6Dh + mission number: the mission's level. It is offered when the pilot's rank (0-4) is at
  least that. Europe's stage 1 has numbers 1-10, of which a 1st Lt sees 1-6, as the original shows.
- 8CDEh: the names, in number order, each ending in bit 7; entry n-1 is mission n. A test range
  name is a phrase byte (68h up) standing for the words and number.
- First numbers: Europe 1, Arizona 44, Pacific 54, Middle East 69. A mission's ground units are
  group (number - that first number) of RETAL.01 #12-#15 (code at 4450).

## How the war goes (read from code, 2026-12-30)

- EDDCh + theatre: the stage, from 0. Arizona has 1, the Pacific 5, the Middle East and Europe 7.
- EDE8h + theatre, 0 to 14: how the war goes. N in the mission list goes on to the next day (7546h): the share of the
  offered missions done, of 256 (all: F0h), plus -32 to 31 at random; below 9Fh it falls by one, from BFh it rises by one.
- In the last stage of the Middle East and Europe there is no list (8832h): EDE8h / 5 picks the mission (895Ah).
  0, losing: the third (97, 43), a bunker. 1, a draw: the second (96, 42), fighters. 2, winning: the first (95, 41), a cruise
  missile. The same value picks the war's closing text (943Dh).
  When a theatre's last stage is done (8FCFh, table 900Ah) Europe shows a picture (RETAL.01 #18 victory, #17 draw, #16
  defeat; palettes 16, 15, 14) with that text and song 5 (93E0h); the Pacific and the Middle East a written report, not
  in the port yet. Ours: "Unlock all missions" offers Europe's ending as a phase after the last.
- The C port does this. Instead of the original's chance it draws from the pilot's own record, so a saved game
  goes on the same way. With "Unlock all missions" the chosen phase and ending are used.
- A tank battle's place (76C6h: 76F1h for the Middle East, 774Bh for Europe, by the front, from the second day)
  is added to the places of the units whose routes ask for it (4EC8h). One mission's tanks do not ask: they
  stay where they are.

## Goals (read from code at 9A51, not yet confirmed)

9D97h + 2 * number: a script, ended by FF. Every line must hold.

- n, word c (n below 80h): at least n objects of type code c destroyed.
- FE, word c: no object of type code c left.
- 80h-FDh, three words: one particular object destroyed (the words are compared with the
  object's two stored coordinates and its type code).

Seen in the original: leaving from the runway with nothing done gives "mission outcome / mission
not completed / score / awards", then mission control with the same mission still offered.

## Checked against players' guides

Two guides' sector lists agree with the unit groups: Arizona 2 is the vehicles on the east-west
road, 3 the train in column A, 4 the radar and missile site. They also say a mission is complete
only after landing and stopping; the code does not ask for that (below). The first guide also says one
cannot be damaged in Arizona (not checked). Vehicles and trains move in the original, and in the port by the
routes below.

Until 2026-12-29 the C version's menu opened every mission with the units of the one before it (its group
one too low), so 38 missions could not be completed. `native/tests/test_missions.c` now opens all 97 as
the menu does and checks the number of units and that every goal's targets are there. Arizona 2 was also
compared with the running original: same start, same convoy of five, same road and speed (200 units a second).

## In the port

`src/menu/campaign.js`: offered missions, goals, progress (saved in localStorage with the menu's
state). The C version follows the code below instead of the guides. Medals: one for each war update got
through, named at 70C0h-710Ch (guides); the Purple Heart for being killed. A pilot who opens the list of
missions goes up a rank when it shows fewer than the day needs, or when all it shows are done and there are more (8841, 94BE): one rank
at a time, as often as needed, never past the highest. A mission done stays listed whatever its level, in the darker green, and cannot be
chosen again (88AE, 8932). The original also keeps the sector each mission concerns (307Ah: pairs of mission and sector), to ask for it
from the manual; the hint's targets agree with it where several things of the same kind would do ("Plunge" 2E, "Crossfire" 1F).

The C version's war update and base choice are in docs/menu.md. Saved progress has lines for the front and the
report; a file without them starts level.

## How a mission ends (read from code; the outcome screens compared with the running original)

- The goals are looked at all the time in flight. Once met they stay met (FC96h bit 8), the panel says so for
  400 ticks and then sends the pilot home (F270h).
- **Landing does not end the flight.** Standing still, the HUD tells the pilot which key quits or ends the
  mission (9609h); that key, Esc, ends it (A0D3h). Until 2026-12-29 the C version took the key without a hint.
- The lowest rank can also end a finished mission in the air with Ctrl+Z (9662h): no fuel leak, nobody after
  the plane, no missile in the air. The March 1991 release does not have this.
- F3B0h holds how it ended: 1 ejected, 5 landed, 7 crashed, 9 flew into something, 0Ch nuked, 0Fh damaged on
  the ground. F735h turns it into one of 17 lines (table F7EFh), others for: ejected from a damaged plane,
  crashed before taking off, landed on an enemy base (7489h, a bit for each base), no landing.
- A mission with its goals met is done however the flight ended (F4D8h), if the pilot is still there.
- The pilot's score grows by the flight's (at most 50,000) / 20, and for a mission done by its value (the byte
  after its goals) x the rank's factor (F7EAh) x 2. The limit is 999,999. The quick mission shows its own
  score / 20 + 85 for each kill, and nothing of it is kept.
- Two counters go with each pilot. EDD7h, luck, starts at 6: a crash costs 7, and without 7 the pilot is
  killed; so a new pilot does not survive one, and each good landing (+1, up to 21) helps. EDD6h, service,
  starts at 8: +1 for a good landing (up to 15), -5 or -7 for ejecting from a sound plane, -4 for damaging it,
  -5 or more for hitting one's own side; below 0 it is a court martial.
- Killed, court-martialled or gone over to the enemy: the pilot's file is closed, with a flag beside the text.
  The pilot is deleted, and the next key goes to enrolment. The port does the same (owner, 2026-12-29); its
  saved file is cleared as the outcome comes up, so quitting there saves nobody.

Not ported: capture after ejecting over enemy land (its test at F74Bh is not read yet).

## Vehicle routes (read from code; speeds and timing not checked against the original)

4704h + mission: offset into the lists at 46C6h; each byte (bit 7 ends) picks a 6-byte record at
4EE7h + 2 * (byte & 7Fh): type code, update routine, set-up routine. The set-up loads the route's
address. Route steps: 02 n speed (signed); 04 dx dz go to the start plus this; 06 the same with a
height; 08 x z go to this map place; 00 go home and begin again; 12 begin again. A speed of 8 is
taken as 100 units a second (from the frame-time word at 351Fh, 512 in the file).
Ground units with a route move, and so does the cruise missile (`mission-targets.md`); aircraft routes are not ported.

## Seen in the original, not ported

The runway start shows SCRAMBLE and no briefing text: only the base's picture comes before it.

## Not found yet

Enemy and own aircraft routes, the original's placing of the quick mission's aircraft, rank
rules. A theatre begins with base [711C] = 1 in Arizona, 0 elsewhere (DDC4).
