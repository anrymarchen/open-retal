# World and models: what we know

Checked against our copy (X.EXE v2). Code: `tools/trial/world.js`, `mesh.js`, `view.js`, `retal.js`.

## Data
- RETAL.01 #12-#15: Arizona, Pacific, Middle East, Europe. Scenery records of 7 bytes (type, X, Y, Z as signed words, Y down) to 0xFF; a count and 6-byte cloud points; then mission groups in the same record form. The last 0xFF ends the file.
- A scenery type is an object number in library #9 (100 objects); a mission type is one in #10 (20 objects). A library is a chain: length word, object, ... , zero word.
- Object header, 36 bytes: levels 1-2 are (distance word, dot colour), levels 3-6 are (distance word, offset from that word to a model, or FF + colour); then 3 size words, code, points, strength, wreck.
- Scenery records have no rotation.

## Drawing
- Thin surfaces are stored once per side with opposite winding. Draw the side facing the viewer and use a depth buffer.
- Surfaces with one side only are drawn in the hull colour from behind. The F-22 has a real gap in its belly.
- Flat things on the ground: draw first without depth, largest object first, then in list order.

- Lines and points name a palette entry directly (1 = dark grey); surfaces go through the face colour table (1 = blue). Confirmed on the girder bridge, type 17.
- Colour 33 (clouds) and 32 (shadows) are see-through: the original draws white or black on every other pixel. The viewer uses 50% opacity; a checkerboard suits the old-school look.

## Confirmed against the running original (Middle East, quick mission)
- Coordinates: the loader adds 32768 to X and Z of every object, so game position = file position + 32768, wrapping at 65536. The viewer's readout still shows file positions.
- +X is east, +Z is north; nothing is mirrored. Sectors are 8192 units wide.
- One unit is 4 feet of altitude.
- The view is about 61 degrees across (fitted to screenshots). The sky is palette slot 13, the ground slot 11.
- The original draws far less into the distance than our viewer.

## Not confirmed
- Some roads and rivers end in open country. Wrong rotation is ruled out, so this appears to be the original map.
- Type 13 (76 objects) is placed 9 units above the ground; a few others are 5-25 above or 10-150 below.
- Screenshot colours differ slightly from the palette, probably DOSBox's own picture adjustment.
- Speed to ground: 1.5625 map units a second per displayed knot, about 3.7 times real speed. It is the game's own scale (see flight.md).

## Ball shapes
Primitive 20h is one point with a size word: a filled circle (domes of minarets and others). The
port draws it as a small faceted ball of radius size x 1.35 / 256. The factor is an estimate from
the gaps the balls fill, not read from the game's code.
