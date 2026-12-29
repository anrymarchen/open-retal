'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { outsideZone } = require('./range');
const { visible } = require('./world');
const { bearingBack } = require('./hud');
const Flight = require('../flight/core');

test('the war zone is the map: 32768 units either way', () => {
  for (const [x, z, out] of [[0, 0, false], [-32768, 32767, false], [32768, 0, true], [0, -32769, true]]) assert.strictEqual(outsideZone(x, z), out);
});

test('the bearing back points at the middle of the map (values read off the original)', () => {
  assert.strictEqual(bearingBack(-20000, -33536), 30);
  assert.strictEqual(bearingBack(-18820, -33536), 29);
  assert.strictEqual(bearingBack(-33536, -15000), 66);
  assert.strictEqual(bearingBack(0, 40000), 180);
  assert.strictEqual(bearingBack(40000, 0), 270);
});

test('the pose goes on past the edge instead of jumping to the other side', () => {
  const at = (x, xExt) => Flight.pose({ x, xExt, xLo: 0, z: 0, zExt: 0, zLo: 0, alt: 0, altFrac: 0 }).x;
  assert.strictEqual(at(32767, 0), 32767);
  assert.strictEqual(at(32768, 0), 32768);
  assert.strictEqual(at(32768, 255), -32768);
  assert.strictEqual(at(32767, 255), -32769);
});

test('land on the other side of the map is never drawn next to the edge', () => {
  // The files hold positions half a map off: this is x -32000, z 0.
  const model = { verts: [[0, 0, 0], [64, 0, 0], [0, -64, 0]], faces: [{ c: 0, v: [0, 1, 2] }] };
  const data = {
    models: [model], scenery: [{ levels: [[0, 0]] }], wrecks: [], cloud: { levels: [[0, 0]] },
    theatres: [{ scenery: [{ type: 0, pos: [768, 0, -32768] }], clouds: [] }],
  };
  const drawn = (x, unlimited) => {
    const pose = { theatre: 0, x, z: 0, altitude: 100, heading: 90, pitch: 0, bank: 0 };
    return visible(data, pose, unlimited).mesh;
  };
  const size = (mesh) => JSON.stringify(mesh, (k, v) => (ArrayBuffer.isView(v) ? [...v] : v)).length;
  assert.ok(size(drawn(-32500, false)) > size(drawn(32500, false)), 'in view from its own side only');
  assert.strictEqual(size(drawn(-33000, false)), size(drawn(32500, false)), 'no land from outside');
  assert.ok(size(drawn(-33000, true)) > size(drawn(32500, false)), 'unlimited distance keeps it in view');
  const far = JSON.stringify(drawn(32500, true), (k, v) => (ArrayBuffer.isView(v) ? [...v] : v));
  assert.ok(far.includes('-32000') && !far.includes('33536'), 'at its own place, not a copy across the edge');
});
