# The start menu

`build/trial/game.html` starts in the original's menu; `classic.html` stays the test page.
Code: `src/menu/menu.js` (headless: state, keys, drawing), `src/menu/load.js` (art, fonts,
words and arming tables from the player's files).

## Confirmed against the running original (2026-12-29)

- Order: title, mountain, command room, enrolment (name, F1-F5 rank, Enter, Y), main menu.
- Main menu items 1-8 and Esc; theatre, plane, armament, best pilots, mission control,
  mission list, base picture, then the runway. No manual-code question appeared on the way.
- Screens drawn by the port match captures at 99-100% of pixels (mission control 95-97%;
  best pilots differs by the owner's own entry, which the original keeps in RETAL.LOG).

## Enrolment and the base picture (watched in the running original, 2026-12-29)

- The name field holds the pilot on file (at first the program's own, at EAACh); typing replaces it.
- Enter on that name: the file is found, any key goes on. Enter on a new name: a yes or no question to enrol the pilot;
  only Y or N answer it, and N brings the name on file back.
- After "Accept" comes the base picture with its caption (the base and its theatre) in the thin white font
  at row 193, from column 2, Europe's from column 8. No other briefing screen was seen.
- Not done in the port: a
  greyed mission in the Middle East list (a mission done: missions.md).

## Opening and leaving (read from code, 2026-12-30)

- C5h: the publisher's logo (RETAL.00 #0, 240x76 at 40, 70, palette 2) for 2.5 s. EBh: the title for 7.5 s, the credits
  (#2, palette 13, with the lettering of #3) for 10 s, their picture without them for 5 s, and round again until a key.
  Then the mountain and the command room, 10 s each. A key goes on at once.
- Esc in the main menu (DA96h) asks on a screen like mission control's: Y leaves, N or Esc goes back.
  Its palette (8) is taken from mission control, not seen in the running original.

## Pictures and fonts

- RETAL.00: #1 title (palette 3), #4 mountain (4), #5 command room (7), #6 enrolment (5),
  #7 sky (6). RETAL.01 #4-7 base pictures (palettes 9-12; only Arizona's checked).
- #10 the delta-winged plane (two pieces), #11 frame sides and the forward-swept one (two pieces), #13 weapon icons.
- The thin font has two tones: both bits set is the full colour, the second alone a darker one (red 13 with 5,
  green 14 with 6; enrolment red 6 with 1, green 9 with 2). A space is 4 wide. With this the C version's mission
  control, mission list and outcome screens equal the captures in every pixel.
- The flag of the outcome screen is in RETAL.00 #8 at BAB0h, 48x94, with two colours of its own (6FCBh).
- #12 fonts, two bits a pixel: thin from byte 0 (5 rows, proportional), bold from 1910
  (10 rows, 8 wide). Mission control uses palette 8.

## Select base and War update (compared with captures of the original, 2026-12-31)

- Both use the menus' palette (8) with four ground colours of the theatre's own put into it (E7B2h: their
  numbers at 6F87h, the colours at 6F8Bh, 16 bytes a theatre).
- Select base: a digit describes a base; an enemy's shows in red and cannot be taken. Enter takes the marked
  one, Esc leaves things as they were. Choosing another theatre goes back to its first base (Arizona: the second).
- War update: shown on first going into mission control after a theatre is chosen, after each next day, and by
  item 2. Arizona has none. The Pacific's report is the day's own; the others' first day has its own, then one
  drawn from eight for losing, unchanged or winning.
- The front line is a picture over the small map, one for each value of the front (the Pacific: one for two).

## Arming (read from X.EXE, one case confirmed on screen)

Seven stations; a station holds one kind of weapon. Tables: most per station E10B (7 per
weapon), fill order E1AC (lists ending in bit 7), weights DF50 in pounds. 2 CSW and 11 ASRAAM
weigh 7116 lb, as the original shows. No weight limit was seen in the code.

The screen opens with the load last accepted there. The original keeps it at EABAh, copied from
E151 (59h bytes) and saved at the start of RETAL.LOG; the port reads it from the player's log.

**The lowest rank ignores this screen.** At the start of every mission (EF8Ah) the accepted load is
copied in; then the test at 3B08h decides whether weapons are counted: only when the mission is
below 62h (not the quick mission), 885Ah is 0 and the rank (EDC5) is at least 1. When they are not
counted, the load is cleared and all nine weapons get 99, and nothing is used up. So a 1st Lt always
carries everything; from the next rank on, the armed weapons are carried and run out. The cannon
always starts at 176 (shown as 1760). Read from the code, not yet watched in the running original.

## Guesses and gaps

- Mouse clicks are ours; whether the original takes a mouse here is not checked.
- Missions, goals and progress: docs/missions.md. No two players.
- The plane chosen has its own model, shadow and flight numbers (EEEDh, docs/flight.md). Fuel tanks do nothing yet.
- "Flight: original" steps at 40 a second (as DOSBox ran), turns once a step, and does not
  blend pictures. The arithmetic is the same.
- The options screen (O on the main menu) is a proposal of ours.
