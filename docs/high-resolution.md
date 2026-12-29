# Original graphics, high resolution

Second choice in the "Picture" menu of `build/trial/classic.html`; 320x200 is the default and the
choice is not remembered. Code: `src/highres/`.

## What it does
- The outside world is drawn with WebGL 2 at the device pixel size of the view area (rows 0-111).
- Models, colours, camera, wind, levels of detail and ranges are the classic ones: the renderer
  takes them from `visible()` and `viewRules()` in `src/classic/world.js`.
- HUD and panel stay the 320x200 art, on a transparent canvas on top, scaled nearest neighbour
  by the same factors, so switching moves nothing.
- Without WebGL 2, or if the graphics context is lost, the page goes back to 320x200 and says so.

## Choices
- A surface is the plain average of its two dither colours, as in the theatre viewer.
- Clouds and shadows are 50% see-through, one layer of each per pixel (stencil), as overlapping
  checkerboards look in the original.
- Lines, points, ground dots and far dots are one or two original pixels big.
- Ground is painted in a fixed order without depth; the rest uses a logarithmic depth buffer.
- With unlimited draw distance the 512 unit ground dots reach only 20% farther, in both modes;
  everything else is unlimited.

## Known differences from the 320x200 picture
- No dither pattern; edges are smooth (antialiased).
- Lines and dots sit at their exact position, not snapped to the 320x200 grid.
- Shadows are drawn under clouds (the 320x200 code draws them over).
- Whole-number scaling near the original 4:3 shape: 4x5 on Full HD (full screen), 5x6 on 1440p,
  8x10 on 4K, so the world is drawn at up to 2560x1120 there. 3x4 in smaller windows. Below 4 rows a pixel is square.

## Enhanced looks (previews)
`src/highres/looks.js`: the same shapes, positions and view distance, coloured by other shaders.
Three looks (clear day, late sun, rich day) and second versions of
clear and rich day are in the Picture menu, to compare. All stay for now; which one
is the default is decided later. Everything is worked out per pixel: sky gradient and sun, haze towards the sky's colour,
light on slopes, noise as land texture, waves and sun glint on water (recognised by its blue
colour), soft clouds, and shadows made by flattening objects onto the ground (not onto hills or
other objects). The plain high-resolution mode uses its own shaders and is not affected.

Clear day and the second rich day (A, C2):
- No haze up to 16000 units (`hazeClear`); beyond, it rises to the same limit at the horizon.
- Colours average to the game's own (`faithful`): no tint, texture from gradient noise (which
  averages to 0 over any wide area), water varies around its own colour, and slope light
  averages to 1 over all compass directions of a face. A colour the game paints only on one
  side of objects still comes out lighter or darker than the original.

In all looks, texture on objects is placed by world position and the face's direction (tops by
east/north, walls along the wall and height), so it stays put as the plane moves.

Things that stand up fade in solid (owner, 2026-12-29): first all in the colour of the hazy land, then in
their own. Only in the last fifth of the fade, when they have all but that colour, does what lies behind show.

In all looks: objects and ground dots fade in with distance (dots reach 7168 units instead of
3584). With the original drawing distance the fade is the last quarter of the range; with
unlimited distance objects fade out between 20000 and 32000 units and the land stays. Spots are
faint on the ground and intact objects, and rough only on destroyed ones.

The "Soft shadows" box draws the thrown shadows as eight faint ones from slightly different suns
(looks with thrown shadows: late sun and rich day). Black patches of wrecks are drawn as scorched
ground in all looks.

Raised lines (poles, girders) are 3 units thick in the looks, at most one original pixel, and
turn faint below one device pixel. Ground lines keep their width. The Picture menu's "random time
of day" picks one of the looks for each flight.

Choosing a picture sets its usual settings: unlimited distance for every high resolution picture,
soft shadows for the enhanced ones; original distance for 320x200. Both can be changed.

## Clouds, tries and the M key (2026-12-28)
- In the enhanced looks clouds fade in out of the distance (`cloudFade`, `looks.js`).
- Soft shallows and Soft ground (`src/highres/soft.js`: water, and soil patches, blurred on screen
  after the ground, each by its colour, roads left sharp; the ground texture is laid on after).
  Shallows are on by default in the enhanced looks, ground in all of them but the clear day ones. Soft clouds are an option, on by
  default for enhanced pictures: one flat sheet a cloud, see-through by a blurred picture of the cloud's own outline with
  noise at the edges. Offset copies and a blur of the drawn clouds were tried first and looked odd.
- In the enhanced looks only, the player's plane, parachute and pilot cast shadows (the last two
  larger than life): in the looks that throw shadows by shapes in the air that are not drawn
  (shadowOnly), otherwise flat ones: the original's flat shadow model (object 1 of the
  player library) and, after ejecting, a round one and the pilot's own of ours, straight below, or
  away from the sun in the looks that throw shadows (so under a low sun they lie ahead only when
  you face away from it). The 320x200 picture has none, as the original's; drawing them there is
  parked (commit d094d70 did).
- No shadow from the submarine, the SAM site, ground launchers or enemy missiles (`NO_SHADOW`,
  `src/classic/world.js`).
- M picks the next picture, Shift+M the previous.
