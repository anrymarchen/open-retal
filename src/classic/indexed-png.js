'use strict';
// Palette indexes -> PNG, every pixel sx wide and sy high (Node only).
const { encodePng } = require('../../tools/trial/png');
function indexedPng(pixels, palette, sx = 1, sy = 1, w = 320, h = 200) {
  const rgba = new Uint8Array(w * sx * h * sy * 4);
  for (let y = 0; y < h * sy; y++) for (let x = 0; x < w * sx; x++) {
    rgba.set([...palette[pixels[Math.floor(y / sy) * w + Math.floor(x / sx)]], 255], 4 * (y * w * sx + x));
  }
  return encodePng(w * sx, h * sy, Buffer.from(rgba));
}
module.exports = { indexedPng };
