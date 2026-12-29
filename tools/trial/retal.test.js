'use strict';
const test = require('node:test');
const assert = require('node:assert');
const path = require('path');
const R = require('./retal');

const game = require('./files').openPlayerGame(path.join(__dirname, '..', '..')).game;

test('directory covers each archive without gaps', () => {
  assert.deepStrictEqual(game.archives.map((a) => a.entries.length), [16, 19]);
  for (const a of game.archives) {
    let at = 0;
    for (const e of a.entries) {
      assert.strictEqual(e.offset, at);
      assert.ok(e.packed > 0);
      at += e.packed;
    }
    assert.strictEqual(at, a.bytes.length);
  }
});

test('decompressed sizes match the formats', () => {
  const size = (a, i) => game.resource(a, i).length;
  for (const [a, i] of [[0, 1], [0, 2], [0, 4], [1, 4]]) assert.strictEqual(size(a, i), 32000);
  assert.strictEqual(size(0, 8), 50048);
  assert.strictEqual(size(1, 2), 35968);
});

test('RLE tokens', () => {
  const run = (...b) => [...R.decompress(Buffer.from(b))];
  assert.deepStrictEqual(run(1, 0x26, 0), [1, 0x26]);
  assert.deepStrictEqual(run(0x26, 1, 7, 0x26, 0x80), [7, 7, 7, 7, 7]);
});

test('malformed input is rejected', () => {
  const bad = (fn) => assert.throws(fn, R.FormatError);
  bad(() => R.decompress(Buffer.from([0x26])));
  bad(() => R.decompress(Buffer.from([0x26, 5])));
  bad(() => R.decompress(Buffer.from([0x26, 0x7f, 1]), 10));
  bad(() => R.loadImage(Buffer.alloc(64)));
  bad(() => R.findDirectory(Buffer.alloc(64), 1000));
  bad(() => R.decodePlanar(Buffer.alloc(100), 320, 200));
  bad(() => R.findPalettes(Buffer.alloc(64)));
  bad(() => R.parseModel(Buffer.from([3, 0, 0]), 0));
  // one triangle whose third reference is past the vertex list
  const model = Buffer.alloc(1 + 18 + 9);
  model[0] = 2;
  model.set([0x24, 1, 0, 0, 6, 0, 18, 0, 0], 19);
  bad(() => R.parseModel(model, 0));
  model[25] = 12;
  assert.strictEqual(R.parseModel(model, 0).faces.length, 1);
});

test('detailed aircraft models have sane geometry', () => {
  const planes = R.scanModels(game.resource(1, 8)).filter((m) => m.verts.length === 112);
  assert.strictEqual(planes.length, 2);
  const span = (m, k) => Math.max(...m.verts.map((v) => v[k])) - Math.min(...m.verts.map((v) => v[k]));
  for (const m of planes) {
    const [width, height, length] = [0, 1, 2].map((k) => span(m, k));
    assert.ok(length > width && width > height && height > 0 && length < 1000);
    assert.ok(Math.abs(Math.max(...m.verts.map((v) => v[0])) + Math.min(...m.verts.map((v) => v[0]))) <= 2, 'symmetric');
    assert.ok(m.faces.length > 100);
    for (const f of m.faces) assert.ok(f.c < 34 && f.v.every((i) => i >= 0 && i < 112));
  }
});

const { renderModel, modelSurfaces } = require('./view');

test('a two-sided surface shows the colour of the side you look at, whatever the file order', () => {
  const verts = [[-9, -9, 0], [9, -9, 0], [9, 9, 0], [-9, 9, 0], [0, 0, 5]];
  const sides = [{ c: 0, v: [0, 1, 2, 3] }, { c: 1, v: [3, 2, 1, 0] }];
  const colours = [[255, 0, 0], [0, 255, 0]];
  for (const faces of [sides, [...sides].reverse()]) {
    const model = { verts, code: Object.fromEntries(faces.map((face, i) => [i, { face }])) };
    const centre = (yaw) => {
      const px = new Uint8Array(40 * 40 * 4);
      renderModel(model, colours, yaw, 0, 40, 40, px);
      return [...px.subarray(4 * (20 * 40 + 20), 4 * (20 * 40 + 20) + 3)];
    };
    assert.deepEqual(centre(0), colours[0]);
    assert.deepEqual(centre(Math.PI), colours[1]);
  }
});

test('a one-sided surface seen from behind takes the hull colour', () => {
  const verts = [[-9, -9, 0], [9, -9, 0], [9, 9, 0], [-9, 9, 0], [60, 0, 0], [70, 0, 0], [70, 9, 0]];
  const faces = [{ c: 1, v: [0, 1, 2, 3] }, { c: 0, v: [4, 5, 6] }, { c: 0, v: [4, 6, 5] }];
  const model = { verts, code: Object.fromEntries(faces.map((face, i) => [i, { face }])) };
  const has = (yaw, green) => {
    const px = new Uint8Array(80 * 80 * 4);
    renderModel(model, [[90, 90, 90], [0, 255, 0]], yaw, 0, 80, 80, px);
    for (let i = 0; i < px.length; i += 4) if (px[i] === 0 && px[i + 1] === 255) return true;
    return false;
  };
  assert.deepEqual([has(0), has(Math.PI)], [true, false]);
});

test('both aircraft are closed: facing sides cover almost the whole silhouette', () => {
  const game = require('./files').openPlayerGame(require('path').join(__dirname, '../..')).game;
  const jets = require('./retal').scanModels(game.resource(1, 8)).filter((m) => m.verts.length === 112);
  assert.equal(jets.length, 2);
  const S = 200;
  for (const jet of jets) {
    const faces = modelSurfaces(jet).filter((f) => f.v.length > 2);
    const solid = { verts: jet.verts, code: Object.fromEntries(faces.map((f, i) => [i, { face: { c: 0, v: f.v } }])) };
    const stats = [];
    for (let yaw = 0.13; yaw < 6.28; yaw += Math.PI / 6) for (const pitch of [-1.4, -0.6, 0.25, 0.8, 1.4]) {
      const px = new Uint8Array(S * S * 4);
      const { covered, fromBehind } = renderModel(solid, [[255, 255, 255]], yaw, pitch, S, S, px);
      let lit = 0;
      for (let i = 0; i < px.length; i += 4) if (px[i] === 255) lit++;
      assert.equal(lit, covered);
      stats.push(fromBehind / covered);
    }
    assert.ok(Math.max(...stats) < 0.03, `worst view: ${(100 * Math.max(...stats)).toFixed(1)}% seen from behind`);
  }
});
