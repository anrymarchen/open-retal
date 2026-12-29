'use strict';
// The HUD and the panel alone, as 320x200 palette indexes; CLEAR where neither draws.
if (typeof require === 'function') {
  var { drawHud } = require('../classic/hud');
  var { drawPanel } = require('../classic/panel');
}

const CLEAR = 255;
function drawOverlay(data, state, pixels) {
  pixels.fill(CLEAR);
  if (state.ejected) {
    (typeof require === 'function' ? require('../classic/eject') : globalThis.Eject).drawEject(data, state, pixels);
    return pixels;
  }
  drawHud(data, state, pixels);
  drawPanel(data, state, pixels);
  return pixels;
}
// Into RGBA bytes (ImageData), transparent where clear.
function overlayRgba(pixels, palette, rgba) {
  for (let i = 0, o = 0; i < pixels.length; i++, o += 4) {
    const c = pixels[i] === CLEAR ? null : palette[pixels[i]];
    rgba[o] = c ? c[0] : 0; rgba[o + 1] = c ? c[1] : 0; rgba[o + 2] = c ? c[2] : 0; rgba[o + 3] = c ? 255 : 0;
  }
  return rgba;
}
if (typeof module !== 'undefined') module.exports = { drawOverlay, overlayRgba, CLEAR };
