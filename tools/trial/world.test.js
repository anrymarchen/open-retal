'use strict';
const test = require('node:test');
const assert = require('node:assert');
const path = require('path');
const R = require('./retal');
const W = require('./world');
const { buildMesh } = require('./mesh');
const { modelSurfaces } = require('./view');

const game = require('./files').openPlayerGame(path.join(__dirname, '..', '..')).game;
const world = W.loadWorld(game); // throws if a type is missing from its library
const bad = (fn) => assert.throws(fn, R.FormatError);

test('placement parses to its last byte for all four theatres', () => {
  assert.strictEqual(world.theatres.length, 4);
  world.theatres.forEach((t, i) => {
    const length = game.resource(1, 12 + i).length;
    assert.strictEqual(t.end, length);
    assert.ok(t.scenery.length > 100 && t.clouds.length > 0 && t.missions.length > 0);
  });
});

test('every placed type exists in its library and has a model', () => {
  for (const t of world.theatres) {
    for (const r of t.scenery) assert.ok(world.scenery[r.type].model.faces.length, `scenery ${r.type}`);
    for (const r of t.missions.flat()) assert.ok(world.units[r.type].model, `unit ${r.type}`);
  }
  assert.ok(world.cloud.faces.length);
});

test('levels of detail come in falling distance', () => {
  for (const o of [...world.scenery, ...world.units]) {
    const d = o.levels.map((l) => l.distance);
    assert.deepStrictEqual(d, [...d].sort((a, b) => b - a));
  }
});

test('malformed input is rejected', () => {
  const placement = (...b) => () => W.parsePlacement(Buffer.from(b));
  bad(placement());
  bad(placement(1, 0, 0));                       // record cut short
  bad(placement(1, 0, 0, 0, 0, 0, 0));           // no terminator
  bad(placement(0xff));                          // no cloud count
  bad(placement(0xff, 2, 0, 0, 0, 0, 0, 0));     // cloud points cut short
  bad(() => W.checkTypes([{ type: 5 }], [{}], 'test'));
  bad(() => W.parseLibrary(Buffer.from([10, 0, 1])));   // object past the end
  bad(() => W.parseLibrary(Buffer.from([0])));          // chain not ended
  bad(() => W.parseObject(Buffer.alloc(10)));
  bad(() => W.parseObject(Buffer.alloc(60)));           // levels point nowhere
});

test('mesh: ground layer lies on the ground, buffers are whole', () => {
  const data = {
    colours: world.theatres.map(() => Array.from({ length: 50 }, () => [1, 2, 3])),
    theatres: world.theatres,
    cloud: { verts: world.cloud.verts, faces: modelSurfaces(world.cloud) },
  };
  for (const key of ['scenery', 'units']) data[key] = world[key].map((o) => ({ verts: o.model.verts, faces: modelSurfaces(o.model) }));
  for (let t = 0; t < 4; t++) {
    const m = buildMesh(data, t, 0);
    for (const k of ['ground', 'groundLines', 'solid']) assert.strictEqual(m[k].length % 7, 0);
    assert.ok(m.ground.length && m.solid.length);
    for (let i = 1; i < m.ground.length; i += 7) assert.ok(Math.abs(m.ground[i]) <= 2);
    assert.strictEqual(m.runs.reduce((n, r) => n + r.count, 0) * 7, m.ground.length + m.groundLines.length + m.groundPoints.length);
  }
});

test('clouds are kept apart from solid things, so they can be see-through', () => {
  const { buildMesh } = require('./mesh');
  const model = { verts: [[0, 0, 0], [10, 0, 0], [0, 0, 10]], faces: [{ c: 0, v: [0, 1, 2] }] };
  const data = { colours: [[[255, 255, 255]]], cloud: model, scenery: [model], units: [],
    theatres: [{ scenery: [{ type: 0, pos: [0, -50, 0] }], missions: [], clouds: [[0, -4000, 0], [9, -4000, 0]] }] };
  const mesh = buildMesh(data, 0, -1);
  const heights = (list) => [...new Set(list.filter((_, i) => i % 7 === 1))];
  assert.deepEqual([heights(mesh.solid), heights(mesh.clouds)], [[50], [4000]]);
});

test('shadow faces are kept apart, so they can be see-through', () => {
  const { buildMesh } = require('./mesh');
  const model = { verts: [[0, 0, 0], [10, 0, 0], [0, 0, 10], [0, -9, 0]], faces: [{ c: 32, v: [0, 1, 2] }, { c: 0, v: [0, 1, 3] }] };
  const data = { colours: [Array(33).fill([0, 0, 0])], cloud: model, scenery: [model], units: [],
    theatres: [{ scenery: [{ type: 0, pos: [0, 0, 0] }], missions: [], clouds: [] }] };
  const mesh = buildMesh(data, 0, -1);
  assert.deepEqual([mesh.shadows.length, mesh.ground.length, mesh.solid.length], [42, 0, 42]);
});

test('lines take a palette entry, surfaces the face colour table', () => {
  const { buildMesh } = require('./mesh');
  const model = { verts: [[0, -9, 0], [10, -9, 0], [0, -20, 0]], faces: [{ c: 1, v: [0, 1, 2] }, { c: 1, v: [0, 1] }] };
  const colours = Array(50).fill([0, 0, 0]);
  colours[1] = [0, 0, 255];
  colours[35] = [255, 0, 0];
  const data = { colours: [colours], cloud: model, scenery: [model], units: [],
    theatres: [{ scenery: [{ type: 0, pos: [0, 0, 0] }], missions: [], clouds: [] }] };
  const mesh = buildMesh(data, 0, -1);
  assert.deepEqual([mesh.solid.slice(3, 6), mesh.lines.slice(3, 6)], [[0, 0, 1], [1, 0, 0]]);
});
