'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { renderOutcome } = require('./outcome');

// A made-up font: every glyph a full block.
const data = { font: Object.fromEntries([...'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:'].map((c) => [c, [7, 7, 7, 7, 7]])), palettes: [[]], text: { outcome: 'A:', crashed: 'CRASH', score: 'S:', kills: 'K:' } };
const lit = (px, x, y) => px[y * 320 + x] !== 0;

test('the outcome screen shows score and kills on black', () => {
  const { pixels } = renderOutcome(data, { theatre: 0, outcome: 'crashed', score: 1234, kills: 2 });
  assert.ok(lit(pixels, 16, 23) && lit(pixels, 72, 86) && lit(pixels, 93, 86) && lit(pixels, 72, 95));
  assert.ok(!lit(pixels, 100, 86) && !lit(pixels, 79, 95) && !lit(pixels, 0, 0));
});
