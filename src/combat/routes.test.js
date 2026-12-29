'use strict';
const test = require('node:test');
const assert = require('node:assert');
const Routes = require('./routes');

test('a vehicle goes to each place in turn at the speed given, and round again', () => {
  const route = [{ speed: 8 }, { to: [100, 0] }, { to: [0, 0] }];
  let u = Routes.start(1000, 500);
  const after = (n) => { for (let i = 0; i < n; i++) u = Routes.advance(u, route, 2); return [u.x, u.z]; };
  assert.deepStrictEqual(after(1), [1002, 500]);
  assert.deepStrictEqual(after(49), [1100, 500]);
  assert.deepStrictEqual(after(50), [1000, 500]);
  assert.deepStrictEqual(after(1), [1002, 500]);
});

test('a place on the map is reached the short way round', () => {
  let u = Routes.start(65530, 0);
  u = Routes.advance(u, [{ speed: 8 }, { at: [10, 0] }], 2);
  assert.strictEqual(u.x, 65532);
});

test('a vehicle faces the way it goes, and backs up at a speed below 0', () => {
  let u = Routes.start(0, 0);
  const route = [{ speed: 8 }, { to: [10, 0] }, { to: [0, 0] }, { speed: -8 }, { to: [0, 10] }];
  const faces = [];
  for (let i = 0; i < 15; i++) { u = Routes.advance(u, route, 2); faces.push(u.face); }
  assert.deepStrictEqual([...new Set(faces)], [1, 3, 2]);
});
