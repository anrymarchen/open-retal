# Leaving the map: the war zone

Read from the code of our X.EXE (v2) and checked on screen (captures pW1-pW6 in emulator/).

- The position never wraps. X and Z are 16-bit words with an overflow byte each (5340, 5341):
  a 24-bit position. Outside = X or Z beyond -32768..32767. The routine at 533F sets FC96 bit 0
  every frame (it looks only at the lowest overflow bit, so it would be wrong again 131072
  units out; we compare the whole number).
- While outside:
  - Message slot 28h is renewed for 100 ticks every frame (message bar, beside
    other messages).
  - HUD, flashing (tick bit 5: 32 ticks on, 32 off), text row y 23: "VECTOR" at x 112, a
    four-digit bearing at x 140, the rest of the line at x 160. The bearing is from the plane to the
    **middle of the map** (atan2 of the position, plus 180 degrees), not to where it left.
  - The "SECTOR" text is not drawn. The map screen is cleared instead of drawn (B4B3).
  - The locked-target display is off; the player cannot be hit (F1C6).
  - No land, objects or grid dots are drawn, also when looking back at the map; the THREAT lamp
    is off. (Another, shorter list of object trees is drawn: 3172 instead of 317C.)
- In the port: with original draw distance the enemy aircraft and missiles are not drawn outside
  either, and the radar shows no contacts. From outside, no picture draws them (owner's decision,
  2026-12-28): land and objects only, nothing can be locked, and the enemy neither attacks nor hits.
  The enhanced looks fade the enemy out, and back in, over 0.75 s. An aircraft crossing the map's
  edge by itself still vanishes at once.
- Enhanced looks only (owner's decision, 2026-12-28, `src/highres/wall.js`): outside the zone its
  edges are see-through walls with a grid, 9000 high, and the whole zone is drawn behind them,
  whatever the draw distance. More solid the further out, at most 85%. Nothing can be locked or
  hit from outside, and the plane cannot be hit, in every picture mode.
- Aircraft and enemy missiles are drawn only where they are, not as a copy wrapped to the other
  side of the map.
- Just inside the edge the map screen is black beyond the border letters.
- Scenery is never seen across the edge; clouds are (their test wraps at 16 bits).

## In our port
- `outsideZone` in `src/classic/range.js` is the one test; `Flight.pose()` gives the position with
  its overflow, so nothing wraps. Tests: `src/classic/war-zone.test.js`.
- With "original" drawing distance the land disappears at the edge, as above. With "unlimited" it
  stays in view behind you (our addition).
- Shots positions wrap at 16 bits in the original, so a shot fired outside could in theory hit the
  opposite side of the map. Ours cannot.
