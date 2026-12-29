'use strict';
// The view after ejecting, as seen in the original (2026-12-29): the world seen level over the
// whole screen, the pilot hanging under the parachute, the altitude and EJECTING along the top.
// The canopy and the words are the player's; the lines are drawn here.
(() => {
  const write = typeof require === 'function' ? require('./draw').drawText : drawText;
  const feet = typeof require === 'function' ? require('./hud').altitudeFeet : altitudeFeet;
  const CLEAR_IN_SPRITE = 3;
  const BLACK = 0, CORD = 2;
  const CANOPY = { x: 120, y: 9 }, PILOT_AT = { x: 144, y: 97 };
  function blit(px, sprite, at) {
    for (let y = 0; y < sprite.h; y++) {
      for (let x = 0; x < sprite.w; x++) {
        const c = sprite.px[y * sprite.w + x];
        if (c !== CLEAR_IN_SPRITE) px[(at.y + y) * 320 + at.x + x] = c;
      }
    }
  }
  // The cords, as in the original: ten, from the canopy's rim to the pilot's two hands.
  // [column of the canopy sprite, hand]
  const CORDS = [[1, 0], [13, 0], [23, 0], [27, 0], [36, 0], [45, 1], [48, 1], [56, 1], [60, 1], [76, 1]];
  const HANDS = [[152, 100], [164, 98]];
  // The lowest painted row of a column, so that a cord starts on the canopy.
  const rim = (sprite, x) => {
    let y = sprite.h - 1;
    while (y > 0 && sprite.px[y * sprite.w + x] === CLEAR_IN_SPRITE) y--;
    return y;
  };

  function drawEject(data, state, px) {
    const { canopy } = data;
    for (const [x, hand] of CORDS) {
      const x0 = CANOPY.x + x, y0 = CANOPY.y + rim(canopy, x) - 1, [x1, y1] = HANDS[hand], n = y1 - y0; // tucked under the rim
      for (let i = 0; i <= n; i++) px[(y0 + i) * 320 + Math.round(x0 + ((x1 - x0) * i) / n)] = CORD;
    }
    blit(px, canopy, CANOPY);
    blit(px, data.pilot, PILOT_AT);
    write(px, data.font, `${data.text.altitude} ${feet(state.altitude)}`, 8, 1, BLACK);
    write(px, data.font, data.text.ejecting, 272, 1, BLACK);
  }

  const api = { drawEject };
  if (typeof module !== 'undefined') module.exports = api;
  else globalThis.Eject = api;
})();
