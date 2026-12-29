'use strict';
// A replacement cockpit picture from override/gfx lies under what the port draws: wherever a
// panel pixel is still the original art, the replacement shows instead. The three small screens
// are always the port's.
const PANEL_TOP = 112, PANEL_PIXEL = PANEL_TOP * 320;
const SCREENS = [32, 128, 224]; // left edges; each 64 by 54 from row 144

const onScreen = (x, y) => y >= 144 && y < 198 && SCREENS.some((left) => x >= left && x < left + 64);

// Whether the panel pixel at index i (of the 320x200 picture) is untouched art.
function showsArt(pixels, art, i) {
  if (i < PANEL_PIXEL) return false;
  const x = i % 320, y = (i - x) / 320;
  return pixels[i] === art.px[i - PANEL_PIXEL] && !onScreen(x, y);
}
if (typeof module !== 'undefined') module.exports = { showsArt, PANEL_PIXEL, PANEL_TOP };
