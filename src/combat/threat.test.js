'use strict';
// Synthetic tables: nothing from the game.
const test = require('node:test');
const assert = require('node:assert');
const rules = require('./rules');
const threat = require('./threat');

const T = {
  sine: Array.from({ length: 1280 }, (_, i) => Math.round(32767 * Math.sin(i * Math.PI / 512))),
  arctan: { at: 0x80, words: Array.from({ length: 0x140 }, (_, k) => Math.min(65535, Math.max(0, Math.round(32768 * Math.tan(k * Math.PI / 512))))) },
  life: Array(10).fill(400), speed: Array(10).fill(12000),
};
const start = () => ({ clock: 2000, incoming: [], decoys: [], damage: 0, warn: 0, seed: 1 });
const plane = (y = -300) => ({ x: 10000 << 16, y: y << 16, z: 10000 << 16, v: rules.forward(T, 0, 0) });
const sam = { code: 0x64, x: 10000, y: -10 & 0xffff, z: 11500, gone: false };
const run = (s, p, frames) => { for (let i = 0; i < frames; i++) { s.clock += 2; threat.fly(T, s, p, 2, () => {}); } };

test('a launcher fires only in reach, above 75 and after the first 2000 ticks', () => {
  assert.strictEqual(threat.launch(T, start(), plane(), [{ ...sam, z: 14000 }]), null);
  assert.strictEqual(threat.launch(T, start(), plane(-50), [sam]), null);
  assert.strictEqual(threat.launch(T, { ...start(), clock: 100 }, plane(), [sam]), null);
  assert.strictEqual(threat.launch(T, start(), plane(), [{ ...sam, code: 0x54 }]), null);
  const s = start();
  assert.strictEqual(threat.launch(T, s, plane(), [sam]).z, 11500);
  assert.strictEqual(s.incoming.length, 1);
});

test('its missile reaches a plane that stays and breaks something, not fatally the first time', () => {
  const s = start();
  threat.launch(T, s, plane(), [sam]);
  run(s, plane(), 200);
  assert.strictEqual(s.incoming.length, 0);
  assert.strictEqual(s.damage & 0xff & ~0x7e, 0); // nothing fatal; the high byte only marks systems hit
});

test('a decoy draws the missile off and the plane is not hit', () => {
  const s = start();
  threat.launch(T, s, plane(), [sam]);
  const d = { id: 1, kind: 'flare', x: 13000 << 16, y: -300 << 16, z: 11000 << 16 };
  s.decoys = [d];
  threat.decoyed(s, d);
  run(s, plane(), 200);
  assert.strictEqual(s.damage, 0);
});

test('an aircraft near the plane turns on it and fires once it is dead ahead', () => {
  const s = { ...start(), warning: null };
  const player = { x: 10000 << 16, y: -900 << 16, z: 12000 << 16, speed: 4000, outside: false };
  let a = { x: 10000 << 16, y: -900 << 16, z: 9000 << 16, pitch: 0, heading: 0, bank: 0, pa: 0, ha: 0, ra: 0, v: [0, 0, 0], speed: 4000, limit: 0xff, left: 2 };
  assert.strictEqual(threat.attack(T, s, a, player, 2, false).a.attacking, undefined);
  ({ a } = threat.attack(T, s, a, player, 2, true));
  assert.ok(a.attacking && a.firing);
  assert.strictEqual(s.warning, 'closing');
  s.clock += 2;
  const shot = threat.attack(T, s, a, player, 2, false);
  assert.strictEqual(shot.a.left, 1);
  assert.strictEqual(s.incoming[0].seeker, 'radar');
  const decoys = [{ id: 1, kind: 'flare', x: 0, y: 0, z: 0 }, { id: 2, kind: 'chaff', x: 0, y: 0, z: 0 }];
  threat.decoyed(s, decoys[0]);
  assert.strictEqual(s.incoming[0].decoy, null);
  threat.decoyed(s, decoys[1]);
  assert.strictEqual(s.incoming[0].decoy, 2);
});

test('a later hit can be fatal', () => {
  const s = start();
  for (let i = 0; i < 20; i++) threat.damaged(s);
  assert.ok(s.damage & threat.DAMAGE.fatal);
  assert.strictEqual(s.warning, 'eject');
});

test('a burning plane loses its systems: explosions, everything out after a while, displays one by one', () => {
  const s = { ...start(), damage: 0, broken: 0, fireAt: 0x600, blastAt: 0 };
  let blasts = 0;
  const burn = (ticks) => { for (let t = 0; t < ticks; t += 4) { s.clock += 4; threat.burn(s, {}, () => blasts++); } };
  burn(40);
  s.damage = 0x20;
  burn(0x500);
  assert.ok(blasts > 0 && !s.gutted && s.damage === 0x20);
  burn(0x1000);
  assert.strictEqual(s.damage, 0xff);
  assert.ok(s.gutted);
  assert.strictEqual(s.broken, 7);
  assert.strictEqual(s.fireLamps, 3);
  assert.strictEqual(s.warning, 'eject'); // everything out includes the fatal bit
});
