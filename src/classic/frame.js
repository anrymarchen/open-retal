'use strict';
// One picture of the classic view: 320x200 palette indexes and the palette.
if (typeof require === 'function') {
  var { renderWorld, viewRows } = require('./world');
  var { drawHud } = require('./hud');
  var { drawPanel } = require('./panel');
  var Eject = require('./eject');
}

function renderFrame(data, state, options = {}) {
  const pixels = new Uint8Array(320 * 200), hudMask = new Uint8Array(320 * 200);
  viewRows(state.ejected ? 200 : 112);
  renderWorld(data, state, pixels, options);
  viewRows();
  if (state.ejected) {
    Eject.drawEject(data, state, pixels);
    return { pixels, hudMask, palette: data.palettes[state.theatre] };
  }
  drawHud(data, state, pixels, hudMask);
  drawPanel(data, state, pixels);
  return { pixels, hudMask, palette: data.palettes[state.theatre] };
}
if (typeof module !== 'undefined') module.exports = { renderFrame };
