'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { drawContacts } = require('./panel');

test('an aircraft ahead of the plane is plotted above the radar centre', () => {
  const px = new Uint8Array(320 * 200);
  // 5120 units north on the 20 range: 5 pixels up; aircraft positions are 16.16.
  const combat = { range: 20, aircraft: [{ x: 1000 * 65536, y: -900 * 65536, z: 7120 * 65536 }] };
  drawContacts({ x: 1000, z: 2000, heading: 0, altitude: 500, combat }, px);
  assert.strictEqual(px[168 * 320 + 64], 15);
  assert.strictEqual(px.filter(Boolean).length, 1);
});
