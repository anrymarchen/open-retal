'use strict';
// Small drawing helpers on a 320x200 array of palette indexes.
function setPixel(px, x, y, c, mask) {
  if (x < 0 || x > 319 || y < 0 || y > 199) return;
  px[y * 320 + x] = c;
  if (mask) mask[y * 320 + x] = 1;
}
// The 3x5 font in 4 pixel cells.
function drawText(px, font, text, x, y, colour, mask) {
  [...text].forEach((ch, n) => (font[ch] || []).forEach((row, dy) => {
    for (let dx = 0; dx < 3; dx++) if (row & (4 >> dx)) setPixel(px, x + 4 * n + dx, y + dy, colour, mask);
  }));
}
// sprite {w,h,px}; `clear` is its transparent index, `rows` a [first, count] part.
function blit(px, sprite, x, y, clear, mask, rows = [0, sprite.h]) {
  for (let r = 0; r < rows[1]; r++) {
    for (let c = 0; c < sprite.w; c++) {
      const v = sprite.px[(rows[0] + r) * sprite.w + c];
      if (v !== clear) setPixel(px, x + c, y + r, v, mask);
    }
  }
}
if (typeof module !== 'undefined') module.exports = { setPixel, drawText, blit };
