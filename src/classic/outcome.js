'use strict';
// The screen the original shows when a flight ends: outcome, score and kills, placed as seen
// after a crash in the quick mission. Letters are our 3x5 HUD font at double width (the
// original's screen font is not read); its frame, pilot name and reference are left out.
if (typeof require === 'function') {
  var { setPixel } = require('./draw');
}
// Our own words for the endings whose original line is not read; the crash line is the game's.
const OUTCOMES = { damaged: 'YOUR PLANE WAS DAMAGED', object: 'YOU FLEW INTO AN OBJECT' };

function renderOutcome(data, state) {
  const px = new Uint8Array(320 * 200), RED = 10, GREEN = 5;
  const write = (text, x, y, colour) => [...text].forEach((ch, n) => (data.font[ch] || []).forEach((row, dy) => {
    for (let dx = 0; dx < 6; dx++) if (row & (4 >> (dx >> 1))) setPixel(px, x + 7 * n + dx, y + dy, colour);
  }));
  write(data.text.outcome, 16, 23, RED);
  write(OUTCOMES[state.outcome] || (state.outcome === 'ejected' ? data.text.ejected : data.text.crashed), 16, 32, GREEN);
  write(data.text.score, 16, 86, RED);
  write(String(state.score), 72, 86, GREEN);
  write(data.text.kills, 22, 95, RED);
  write(String(state.kills), 72, 95, GREEN);
  return { pixels: px, palette: data.palettes[state.theatre] };
}
if (typeof module !== 'undefined') module.exports = { renderOutcome, OUTCOMES };
