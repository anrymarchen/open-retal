'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs'), path = require('path');
const { renderWorld, levelFor } = require('./world');
const { drawHud, altitudeFeet, sectorName } = require('./hud');
const { drawPanel, mapOffset, segments } = require('./panel');
const { drawText } = require('./draw');
const { renderFrame } = require('./frame');

const sprite = (w, h, v = 0) => ({ w, h, px: new Uint8Array(w * h).fill(v) });
const digit = [7, 5, 5, 5, 7];
function synthetic() {
  const faceColours = Array.from({ length: 34 }, (_, i) => [i & 15, i & 15]);
  faceColours[1] = [1, 2];
  // A 2000 unit square on the ground, in face colour 1.
  const model = { verts: [[-1000, 0, -1000], [-1000, 0, 1000], [1000, 0, 1000], [1000, 0, -1000]], faces: [{ v: [0, 1, 2, 3], c: 1 }] };
  return {
    theatres: [{ name: 't', scenery: [{ type: 0, pos: [-32768, 0, -31000] }], clouds: [] }],
    models: [model], scenery: [{ levels: [[9000, 0]] }], cloud: { levels: [] }, faceColours,
    palettes: [Array.from({ length: 16 }, (_, i) => [i, i, i])],
    font: Object.fromEntries([...'0123456789'].map((c) => [c, digit])),
    cockpit: sprite(320, 88, 7), screens: sprite(64, 416), maps: [{ w: 144, px: new Uint8Array(144 * 320).fill(9) }],
    cornerLeft: sprite(8, 9, 3), cornerRight: sprite(8, 9, 3), hudBar: sprite(144, 8, 3),
  };
}
const state = { theatre: 0, x: 0, z: 0, altitude: 500, heading: 0, pitch: 0, bank: 0, speed: 400 };
const count = (px, c, from = 0, to = 64000) => px.subarray(from, to).filter((v) => v === c).length;

test('level flight: horizon at row 56, surfaces dithered between two colours', () => {
  const px = renderWorld(synthetic(), state, new Uint8Array(64000));
  assert.strictEqual(px[55 * 320], 13);
  assert.strictEqual(px[56 * 320], 11);
  assert.ok(count(px, 1) > 100 && Math.abs(count(px, 1) - count(px, 2)) < 100);
});

test('right bank raises the ground on the right side', () => {
  const px = renderWorld(synthetic(), { ...state, bank: 30 }, new Uint8Array(64000));
  assert.strictEqual(px[30 * 320 + 310], 11);
  assert.strictEqual(px[80 * 320 + 10], 13);
});

test('level of detail: dots far away, then each level beyond its own distance, the last one near', () => {
  const object = { levels: [[5000, null, 7], [4000, null, 2], [2000, 3], [500, 4], [100, 5]] };
  const at = (d, all) => levelFor(object, d, all)[0];
  assert.deepStrictEqual([60000, 4500, 3000, 1000, 300, 50].map((d) => at(d)), [5000, 4000, 2000, 500, 100, 100]);
  assert.strictEqual(at(60000, true), 100);
});

test('the view reaches 10240 units plus the height, in a square', () => {
  const { visible } = require('./world');
  const data = { models: [], cloud: { levels: [] }, scenery: [{ levels: [[10, null, 7], [5, null, 7]] }], faceColours: [],
    theatres: [{ scenery: [{ type: 0, pos: [-32768, 0, -32768 + 10700] }], clouds: [] }] };
  const seen = (altitude) => visible(data, { theatre: 0, x: 0, z: 0, altitude, heading: 0, pitch: 0, bank: 0 }).dots.length;
  assert.deepStrictEqual([seen(400), seen(500)], [0, 1]);
});

test('gauge and instrument values', () => {
  assert.strictEqual(altitudeFeet(3000), 11920);
  assert.strictEqual(sectorName(0, -2533), '4E');
  assert.strictEqual(sectorName(18528, -28000), '1G');
  assert.strictEqual(sectorName(-18820, -23600), '2B');
  assert.deepStrictEqual([segments(0), segments(0.55), segments(1), segments(2)], [0, 5, 10, 10]);
  assert.strictEqual(mapOffset(0, -2533), 165 * 144 + 8);
});

test('text, HUD frame and power and fuel bars', () => {
  const data = synthetic(), px = new Uint8Array(64000), mask = new Uint8Array(64000);
  drawText(px, data.font, '0', 0, 0, 15);
  assert.strictEqual(count(px, 15), 12);
  drawHud(data, state, px, mask);
  assert.strictEqual(px[50 * 320 + 87], 12);
  assert.strictEqual(mask[50 * 320 + 87], 1);
  drawPanel(data, { ...state, throttle: 0.5, fuel: 0 }, px);
  assert.strictEqual(px[120 * 320 + 67], 6);
  assert.strictEqual(px[120 * 320 + 77], 7, 'sixth power segment is unlit');
  assert.strictEqual(px[126 * 320 + 67], 7, 'empty fuel bar');
});

const found = require('../../tools/trial/files').locate(path.join(__dirname, '../..'));
test('a frame of every theatre renders from the game files', { skip: !found && 'no game files' }, (t) => {
  const { openGame } = require('../../tools/trial/retal');
  const data = require('./load').loadClassicData(openGame(found.dir, found.files));
  assert.strictEqual(data.theatres.length, 4);
  data.theatres.forEach((theatre, i) => {
    for (const unlimited of [false, true]) {
      const { pixels, palette } = renderFrame(data, { ...state, theatre: i, altitude: 3000, pitch: -30 }, { unlimited });
      assert.strictEqual(pixels.length, 64000);
      assert.ok(pixels.every((v) => v < palette.length), theatre.name);
      assert.ok(new Set(pixels.subarray(0, 112 * 320)).size > 2, theatre.name);
    }
  });
});

test('clouds drift southwest with the wind, scenery stays', () => {
  const { visible } = require('./world');
  const quad = { verts: [[-50, 0, -50], [50, 0, -50], [50, 0, 50]], faces: [{ c: 33, v: [0, 1, 2] }] };
  const data = { models: [quad], cloud: { levels: [[9000, 0]] }, scenery: [{ levels: [[9000, 0]] }], faceColours: [],
    theatres: [{ scenery: [{ type: 0, pos: [0, -9, 0] }], clouds: [[0, -3000, 0]] }] };
  const at = (wind) => {
    const m = visible(data, { theatre: 0, x: -32768, z: -32768, altitude: 100, wind }, true).mesh;
    const all = [...m.clouds, ...m.solid, ...m.ground, ...m.shadows];
    return [3000, 9].map((h) => { const i = all.findIndex((v, k) => k % 7 === 1 && v === h); return [all[i - 1], -all[i + 1]]; });
  };
  const [still, blown] = [at(undefined), at({ west: 100, south: 200 })];
  assert.deepEqual(blown[0], [still[0][0] - 100, still[0][1] - 200]);
  assert.deepEqual(blown[1], still[1]);
});

test('lamps turn their grey letters green, and only when on', () => {
  const data = synthetic();
  data.cockpit = sprite(320, 88, 1);
  const lit = (lamps) => renderFrame(data, { ...state, threat: false, lamps }).pixels;
  const off = lit({}), on = lit({ gear: true, stall: true });
  for (const [x, y] of [[3, 157], [35, 117]]) assert.deepStrictEqual([off[y * 320 + x], on[y * 320 + x]], [1, 5]);
  assert.strictEqual(on[168 * 320 + 3], 1, 'flaps stay dark');
});

test('ground dots reach only a fifth farther with unlimited view distance', () => {
  const { groundReach } = require('./world');
  assert.ok(Math.abs(groundReach(true, { x: 0, z: 0 }) / groundReach(false, { x: 0, z: 0 }) - 1.2) < 1e-9);
});

test('the panel of a burning plane draws: every lamp, both FIRE lamps, dead displays, low fuel', () => {
  const data = synthetic(), px = new Uint8Array(64000);
  const combat = { range: 20, weapon: 9, cannon: 0, chaff: 0, flare: 0, damage: 0x0fff, broken: 7, fireLamps: 3, clock: 100 };
  for (const fuelLeft of [1500, 0]) {
    assert.doesNotThrow(() => drawPanel({ ...data, names: { panel: Array(10).fill(''), hud: [] } }, { ...state, combat, fuelLeft }, px));
  }
});

test('a vehicle that drives east or west is drawn turned', () => {
  const { missionData } = require('./mission');
  const data = { scenery: [{ code: 1 }], units: [{ code: 7, size: [1, 2, 3], levels: [[10, 0]] }], models: [{ verts: [[1, 2, 3]], faces: [] }],
    theatres: [{ scenery: [], missions: [[{ type: 0, pos: [0, 0, 0] }]] }], routes: [[{ 7: [{ speed: 8 }, { to: [100, 0] }] }]] };
  const world = missionData(data, 0, 1), placed = world.theatres[0].scenery[0];
  assert.deepStrictEqual([world.moving.length, placed.type, world.scenery[placed.type].size, world.models[1].verts[0]], [1, 2, [3, 2, 1], [3, 2, -1]]);
  assert.deepStrictEqual(world.moving[0].faces.map((t) => world.scenery[t].size[0]), [1, 3, 1, 3]);
});
