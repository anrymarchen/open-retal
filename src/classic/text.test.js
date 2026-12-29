'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { readText } = require('./text');

test('a string expands its phrases and stops at its last character or a control code', () => {
  const img = new Uint8Array(0x6000);
  img.set([0x0a, 0x41, 0x70, 0xc2, 0x43], 0); // a code, "A", a phrase, a last "B"
  img.set([0x20, 0x00], 0x5ce8 + 2 * 0x70);
  img.set([0x58, 0xd9], 0x20); // "XY"
  img.set([0x44, 0x06], 0x40);
  assert.strictEqual(readText(img, 0), 'AXYB');
  assert.strictEqual(readText(img, 0x40), 'D');
});
