# The classic picture (320x200, 16 colours)

Code: `src/classic/` (`load.js` is the only Node part). Page: `build/trial/classic.html`.
Compare: start the original (`emulator.md`), then from `emulator/`:
`node freeze.js on X Z ALT BEARING PITCH BANK`, `emu.ps1 shot pX.png`,
`node freeze.js state > capture/pX.json`, `node compare.js pX`.
`freeze.js` stops the plane by replacing the game's position writes with NOPs in
memory only (the game files are untouched). Its bank is positive to the LEFT.

## Screen
- World: rows 0-111, centre row 56. Panel: rows 112-199.
- Projection: `x = 160 + 256*X/Z`, `y = 56 - 256*Y/Z`. Eye height = altitude units.
- HUD altitude = (units - 20) * 4; speed = raw speed / 8.
- Surfaces: palette pair from the face colour table, colour `a` where x+y is even.
  Colour 32 draws black and 33 white on pixels where x+y is even.
- Ground dots: palette 2, on a 512 unit grid, seen out to about 3584 units.
- DOSBox shows the palette with slightly raised contrast (`grab.js` undoes it).

## Clouds
- The loader shifts scenery and mission objects by half a map, but not clouds. `world.js`
  takes the half map off the clouds, so all positions share one frame.
- Wind moves them: position minus a drift that grows by about 130 (X) and 177 (Z) units
  a second, so southwest. The game keeps the drift at 0x3580 and 0x3588 (X.EXE v2).
  Measured in the Middle East quick mission; other missions may have other wind.
- With both, fresh captures match 99.46% (heading 180) and 98.54% (heading 225, pitch 4) of
  the world. Captures made before this lack the drift, so their clouds do not line up.

## Draw distance (read from the code, checked in the running game)
- Range: a square around the plane, half-size 10240 + altitude (units). Clouds: 4096 more, at
  most 16383. The range is the word at F136 (v2).
- Level of detail: the number compared is the depth along the view / 4 (stored as depth / 2 and
  halved at BCD2). Above the object's 1st distance: one pixel in the 1st dot colour. Above the
  2nd: a 2x2 dot. Then level 3 is used above the 3rd distance, 4 above the 4th, 5 above the 5th,
  and level 6 for everything nearer.
- A key steps the range 10240, 7680, 5120 and, below the highest, drops the last halving, so
  objects simplify at half the distance. We use the highest, which is the game's default. The key itself was not identified.

## Where the pieces are
| Piece | Source |
|---|---|
| Panel art | RETAL.00 #8, first 88 rows |
| Small-screen pages (64 px wide) | RETAL.00 #9: weapons row 0, radar row 206 (screen 32,144) |
| HUD corners, 8x9 | RETAL.00 #14, pixel 696 (at 88,7) and 768 (at 224,7), clear colour 3 |
| HUD bottom bar, 144x8 | RETAL.00 #13, pixel 27488 (at 88,104), clear colour 3 |
| Theatre maps, 144 px a row | RETAL.01 #0-#3 |
| Font 3x5, 4 px cells | X.EXE, 5 bytes a glyph, row in both nibbles; found by the shapes of "01" and "AB" |

The sprite positions are offsets inside the resources, so another release may need
them checked.

## Map screen
64x52 at (224,146). Linear offset in the picture:
`(224 - v)*144 + u - 56`, u and v = (x or z + 32768) mod 65536, divided by 512.
Picture rows 114-257 are map; others black. Over it: a ring of marks at (256,171)
and a heading line from radius 8 to 23.
Sectors: columns A-H eastwards, rows 1-8 northwards, game 0 = start of E and of 5.

## Gauges
P (throttle) and F (fuel): 10 segments, x = 67 + 2i, rows 120-123 and 126-129,
4 rows each with colour by zone. P is throttle / 500, F fuel / 8192 (estimate: the quick mission
starts near 8340 and showed 9 segments at 7536).

## Lamps
The port draws them from the original's art (code B080-B245; `draw_lamps` in `native/src/panel.c`), and
11 captures of the original match in every lamp's pixels (2026-12-29). The JavaScript still only recolours letters.
- Frames, RETAL.00 #11 (planar): warning lit 21B0, unlit 2208 (16x11); device lit 20A8, unlit 212C
  (24x11); RUN lit 1F88, dim 2018 (24x12, at 296,138). ARM: panel sheet (#8) lit B680, unlit B740 (32x12).
- Letters, RETAL.00 #12: two bits a pixel, solid only black, tint only shade 2 (lit) or 0, both the colour.
- Warnings are amber, blinking red or red; blink and FIRE change every 16 ticks, in opposite phase.
  FIRE has no box until the first fire, then turns red and grey.
- RUN is lit below 40% throttle (B085), though the manual says "after 20% thrust".
- THREAT is lit when anything shows on the round scope, the radar, the approach page or the attitude page.

In use, the HUD also writes GEAR, FLAPS, BRAKES, AUTO in
white at x 200, rows 82, 88, 94, 100.
GEAR and FLAP have three lit states (seen in DOSBox, 2026-12-29, by writing FF7E and FF7F):
green when down, colour 9 (amber brown) when strained, red when broken. The HUD writes no name
for a broken one. A runway start has gear down, brakes on and flaps up (code at X.EXE image efd3). STALL writes nothing on the HUD.

## Weapons on the HUD (measured on the original)
- Sights about (160, 52): cannon, ring of radius 8 with ticks; air weapons, ring of radius 18 with a
  small W below the centre; the others, a cross from x 140 to 180 and y 32 to 71.
- Locked target: a 12 pixel square on it. Launch ready: a ring round the square, on and off every
  50 ticks. Nearer than 800 units: a cross from (112,16)-(208,91) and (208,16)-(112,91), on and off
  every 25 ticks. (The original flashes by its frame counter.)
- Weapons page: the short name of the selected weapon on top; station counts stay 0.
- Explosions: sprites about their point, depth tested as if 400 units nearer (`docs/combat.md`).
  In a capture ours covers the original's place and size.

## Unknown or left out
- Radar sweep and contacts (see combat.md); other screen pages (systems, ILS, missile range).
- Message box text is drawn only if given; when the game shows which message is unknown.
- LOK, LCH, side lights (RUN lights up at times), round gauge: states not captured.
- Blackout at high G; external and side views; mission vehicles and aircraft.
- At height a few far lines and water specks appear that the original omits.
- Bridge girders and long edges differ by a pixel (the original's rounding).
- Ladder spacing 5.6 rows a degree (measured); it can be one row off.
- The exact fuel at mission start and the fuel bar's full scale.

## Mission groups
`src/classic/mission.js` adds one mission group of the placement file to its theatre (the "Mission"
box of the trial page). Its ground units are drawn, locked, hit, scored and shown on the radar like
scenery. Not ported: their routes and firing, the mission's goals, briefing, start position and
loadout; which of the 98 missions a group belongs to is not known. The quick mission's aircraft are
left out of these. A unit with negative points (friendly) takes them off the score.

## Mission outcome screen
In a game with the menus the C version draws the original's own screen, after missions and the quick mission
(`debrief` in `native/src/menu/menu.c`, `missions.md`); two cases are the same as the original in every pixel.
The screen below is left for flights started without the menus.

`src/classic/outcome.js`, shown in the original picture two seconds after a flight ends. Text and
places follow the original after a crash in the quick mission (the crash line,
score, kills). Not as the original: the letters are our HUD font at double width; the frame, pilot
name and group reference are left out; "YOUR PLANE WAS DAMAGED" is our wording; the high
resolution pictures do not show it. Endings other than your own crash or damage do not exist yet.
