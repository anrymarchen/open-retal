'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { wallShade } = require('./wall');

test('no wall inside the zone; more solid the further out, never fully', () => {
  assert.strictEqual(wallShade(0, 32768), 0);
  assert.ok(wallShade(33000, 0) > 0.2 && wallShade(33000, 0) < wallShade(0, -50000));
  assert.strictEqual(wallShade(200000, 0), 0.85);
});
