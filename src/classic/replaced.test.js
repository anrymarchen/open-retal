'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { showsArt, PANEL_PIXEL } = require('./replaced');

test('a replacement shows only where the panel art is untouched, never on a screen', () => {
  const art = { px: new Uint8Array(320 * 88).fill(2) }, pixels = new Uint8Array(320 * 200).fill(2);
  const at = (x, y) => y * 320 + x;
  assert.ok(showsArt(pixels, art, PANEL_PIXEL));
  assert.ok(!showsArt(pixels, art, at(10, 50)), 'above the panel');
  assert.ok(!showsArt(pixels, art, at(130, 150)), 'weapons screen');
  pixels[at(10, 120)] = 5;
  assert.ok(!showsArt(pixels, art, at(10, 120)), 'a lit lamp');
});
