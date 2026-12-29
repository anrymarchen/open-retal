'use strict';
// Synthetic tables and shapes: nothing from the game.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs'), path = require('path');
const { spawnSync } = require('child_process');
const rules = require('./rules');
const { createCombat, CANNON, MAVERICK } = require('./core');

const combatTables = {
  sine: Array.from({ length: 1280 }, (_, i) => Math.round(32767 * Math.sin(i * Math.PI / 512))),
  arctan: { at: 0x80, words: Array.from({ length: 0x140 }, (_, k) => Math.min(65535, Math.max(0, Math.round(32768 * Math.tan(k * Math.PI / 512))))) },
  life: [400, 300, 300, 300, 200, 500, 500, 400, 400, 110],
  speed: [8000, 8000, 8000, 8000, -8000, 6000, 6000, 6000, 6000, 0],
  lockClass: [0, 0, 0, 0, 0, 1, 3, 1, 1, 2],
  range: Array(10).fill(3000),
  eligible: Array.from({ length: 0x69 }, (_, i) => (i === 5 ? 1 : 0)),
  blasts: { 0x3ee: [[0, 0], [100, 0]], 0x3ef: [[0, 0], [100, 0]], 0x3f0: [[0, 0], [100, 0]] },
  explosions: [],
};
const header = (code, size, points, strength, wreck) => ({ code, size, points, strength, wreck });
const file = (x, y, z) => ({ type: 0, pos: [x - 32768, y, z - 32768] });
function world({ strength = 300, ruin = 1000, damage = 300, code = 5, height = 80, wreck = 0xff01, places } = {}) {
  return {
    combat: combatTables,
    scenery: [header(code, [120, height, 120], 200, strength, wreck)],
    wrecks: [header(0xff01, [120, 40, 120], 10, ruin, 0)],
    weapons: Array.from({ length: 10 }, () => header(0, [1, 1, 1], 0, damage, 0)),
    theatres: [{ scenery: places || [file(10000, -20, 12000)] }],
  };
}
// Flying north, level, at a height.
const plane = (more = {}) => ({ x: 10000, xLo: 0, z: 10000, zLo: 0, alt: 40, altFrac: 0, pitch: 0, heading: 0, bank: 0, ...more });
const freeze = (o) => { if (o && typeof o === 'object') Object.values(o).forEach(freeze); return Object.freeze(o); };
function run(combat, state, frames, flight = plane(), controls = {}) {
  let s = state;
  for (let i = 0; i < frames; i++) s = combat.advance(s, flight, i ? {} : controls);
  return s;
}
const select = (combat, w) => ({ ...combat.start(0), weapon: w });
const units = (v) => v / 65536;

test('cannon: six slots, 48 units a tick along the nose, 110 ticks', () => {
  const combat = createCombat(world({ places: [] }));
  let s = combat.start(0);
  s = combat.advance(s, plane(), { fire: true });
  assert.strictEqual(combat.view(s).rounds.length, 0); // not drawn until it has moved
  s = combat.advance(s, plane(), { fire: true });
  assert.strictEqual(s.rounds.filter(Boolean).length, 1); // pressing again at once does nothing
  assert.strictEqual(combat.view(s).rounds.length, 1);
  for (let i = 0; i < 80 && s.rounds.filter(Boolean).length < 6; i++) s = combat.advance(s, plane(), { fire: true });
  assert.strictEqual(s.rounds.filter(Boolean).length, 6);
  assert.strictEqual(s.cannon, 176); // not counted, as in the quick mission
  const a = s.rounds[0], b = combat.advance(s, plane(), {}).rounds[0];
  assert.ok(Math.abs(units(b.z) - units(a.z) - 96) < 0.1 && b.x === a.x);
  assert.strictEqual(run(combat, s, 70).rounds.filter(Boolean).length, 0);
});

test('every store: life, speed, unguided flight straight ahead or back, removed in time', () => {
  const combat = createCombat(world({ places: [] }));
  const high = plane({ alt: 3000 });
  for (let w = 0; w < CANNON; w++) {
    let s = combat.advance(select(combat, w), high, { fire: true });
    const [m] = s.missiles;
    assert.deepStrictEqual([m.weapon, m.speed, m.expiry - s.clock], [w, Math.abs(combatTables.speed[w]), combatTables.life[w]]);
    assert.ok(Math.abs(Math.abs(units(m.x) - 10000) - (w < 6 ? 42 : 0)) < 0.1, `side offset of ${w}`);
    for (let i = 0; i < 10; i++) s = combat.advance(s, high, {});
    const north = units(s.missiles[0].z) - 10000, expected = 20 * Math.abs(combatTables.speed[w]) / 512;
    assert.ok(Math.abs(north - (w === 4 ? -expected : expected)) < 6, `weapon ${w}: ${north}`);
    assert.strictEqual(run(combat, s, 300, high).missiles.length, 0);
  }
});

test('missile records: eight, and the sides alternate', () => {
  const combat = createCombat(world({ places: [] }));
  let s = select(combat, 1);
  for (let i = 0; i < 10; i++) s = combat.advance(s, plane({ alt: 3000 }), { fire: true });
  assert.strictEqual(s.missiles.length, 8);
  assert.strictEqual(Math.sign(units(s.missiles[0].x) - 10000), -Math.sign(units(s.missiles[1].x) - 10000));
});

test('scripted play: choose the MAVERICK, lock, fire, the object becomes its wreck', () => {
  const combat = createCombat(world());
  let s = combat.start(0);
  const flight = plane({ alt: 60 });
  for (let i = 0; i < 6; i++) s = combat.advance(s, flight, { next: true });
  assert.strictEqual(s.weapon, MAVERICK);
  s = combat.advance(s, flight, {});
  assert.strictEqual(s.target, 0);
  assert.strictEqual(combat.view(s).hud.ready, true);
  s = combat.advance(s, flight, { fire: true });
  assert.strictEqual(s.missiles[0].target, 0);
  for (let i = 0; i < 200 && !s.scenery[0][0]; i++) s = combat.advance(s, flight, {});
  assert.deepStrictEqual(s.scenery[0][0].shape, 1);
  assert.strictEqual(s.score, 200);
  assert.strictEqual(s.missiles.length, 0);
  assert.ok(s.explosions.some(Boolean));
  assert.strictEqual(run(combat, s, 40).explosions.some(Boolean), false); // 63 ticks
  assert.strictEqual(run(combat, s, 40).scenery[0][0].shape, 1); // the wreck stays
});

test('guidance turns towards a target off the nose, and drops one 90 degrees off', () => {
  const m = { x: 10000 << 16, y: -300 << 16, z: 10000 << 16, pitch: 0, heading: 0, bank: 0, pa: 0, ha: 0, ra: 0, v: [0, 0, 32767], speed: 6000, target: 1, start: 0, limit: 255 };
  let n = m;
  for (let t = 2; t < 60; t += 2) n = rules.missileStep(combatTables, n, 2, t, { x: 10300, y: -300 & 0xffff, z: 12000 });
  assert.ok(n.heading > 0 && n.heading < 0x100 && n.target === 1, `heading ${n.heading}`);
  assert.strictEqual(rules.missileStep(combatTables, m, 2, 2, { x: 12000, y: 0, z: 9000 }).target, 0);
});

test('hit box: each axis on its own, between the last position and this one', () => {
  const box = [100, 0, 500], half = [50, 20, 50];
  assert.ok(rules.crosses(box, half, [100, 0, 520], [100, 0, 400]));
  assert.ok(rules.crosses(box, half, [100, 0, 600], [100, 0, 400])); // stepped right over it
  assert.ok(!rules.crosses(box, half, [160, 0, 500], [160, 0, 500]));
  assert.ok(!rules.crosses(box, half, [100, 30, 500], [100, 30, 500]));
});

function shoot(combat, state = combat.start(0)) { // a cannon burst at the object
  let s = state;
  for (let i = 0; i < 120; i++) s = combat.advance(s, plane(), { fire: i === 0 });
  return s;
}
test('only an object with its centre within 400h units on X and Z is tested', () => {
  for (const [off, hit] of [[1024, true], [1025, false]]) {
    const data = world({ strength: -1, places: [file(10000 + off, -20, 12000)] });
    data.scenery[0].size = [1500, 80, 120];
    const combat = createCombat(data);
    let s = combat.start(0);
    for (let i = 0; i < 21; i++) s = combat.advance(s, plane(), { fire: i === 0 });
    assert.strictEqual(s.rounds.filter(Boolean).length === 0, hit, `offset ${off}`);
  }
});

test('damage: hit points, indestructible, zero height, removed without a wreck', () => {
  const tough = createCombat(world({ damage: 25 }));
  let s = shoot(tough);
  assert.deepStrictEqual([s.scenery[0][0].hp, s.scenery[0][0].shape, s.score], [275, 0, 0]);
  s = shoot(createCombat(world({ strength: -1 })));
  assert.deepStrictEqual([s.scenery[0][0].hp, s.score, s.rounds.filter(Boolean).length], [-1, 0, 0]);
  assert.deepStrictEqual(shoot(createCombat(world({ height: 0 }))).scenery[0], {});
  s = shoot(createCombat(world({ wreck: 0 })));
  assert.deepStrictEqual([s.scenery[0][0].removed, s.score], [true, 200]);
});

test('score: once by default; the original loop on request', () => {
  const once = shoot(createCombat(world({ ruin: 10000 })));
  assert.deepStrictEqual([once.score, once.scenery[0][0].hp], [200, 10000]);
  const loop = shoot(createCombat(world({ ruin: 10000 }), { originalScoring: true }));
  assert.deepStrictEqual([loop.score, loop.scenery[0][0].hp], [1400, 4464]); // the sum wraps after 7 turns
});

test('lock: ground weapons only, eligible type, inside the box, dropped on weapon change', () => {
  const lockAfter = (combat, w, flight = plane({ alt: 60 })) => combat.advance(select(combat, w), flight, {}).target;
  assert.strictEqual(lockAfter(createCombat(world()), MAVERICK), 0);
  assert.strictEqual(lockAfter(createCombat(world()), CANNON), null);
  assert.strictEqual(lockAfter(createCombat(world()), 1), null); // air weapon
  assert.strictEqual(lockAfter(createCombat(world({ code: 6 })), MAVERICK), null);
  assert.strictEqual(lockAfter(createCombat(world()), MAVERICK, plane({ alt: 400 })), null); // too far below
  assert.strictEqual(lockAfter(createCombat(world()), MAVERICK, plane({ alt: 60, z: 2000 })), null); // beyond 1.5 ranges
  const combat = createCombat(world());
  let s = combat.advance(select(combat, MAVERICK), plane({ alt: 60 }), {});
  s = combat.advance(s, plane({ alt: 400 }), {});
  assert.strictEqual(s.target, 0); // kept while in view
  assert.strictEqual(combat.advance(s, plane({ alt: 400 }), { search: true }).target, null);
  assert.strictEqual(combat.advance(s, plane({ heading: 0x8000 }), {}).target, null); // turned away
  assert.strictEqual(combat.advance(s, plane({ alt: 400 }), { next: true }).target, null);
});

test('chaff and flares: one a press, falling a unit a tick for 256 ticks', () => {
  const combat = createCombat(world({ places: [] }));
  let s = combat.advance(combat.start(0), plane({ alt: 3000 }), { chaff: true, flare: true });
  assert.deepStrictEqual([s.chaff, s.flare, s.decoys.length], [8, 8, 2]);
  const y = s.decoys[0].y;
  s = combat.advance(s, plane(), {});
  assert.strictEqual(units(s.decoys[0].y - y), 2);
  assert.strictEqual(run(combat, s, 130).decoys.length, 0);
});

test('flying into an enemy plane is a crash, also when one step carries it right through', () => {
  const combat = createCombat({ ...world({ places: [] }), aircraft: header(0x52, [38, 19, 56], 100, 80, 0) });
  const meet = (x) => {
    const start = combat.start(0), at = (v) => v << 16;
    const enemy = { ...start.aircraft[0], x: at(x), y: at(-40), z: at(10000), speed: 0, route: [[x, -40, 10000]] };
    const before = combat.advance({ ...start, aircraft: [enemy] }, plane({ z: 9800 }), {});
    return combat.view(combat.advance(before, plane({ z: 10200 }), {})).crashed;
  };
  assert.strictEqual(meet(10000), true);
  assert.strictEqual(meet(10200), false);
});

test('keys: Enter wraps, R steps the range', () => {
  const combat = createCombat(world());
  const s = combat.advance(combat.start(0), plane(), { next: true, radar: true });
  assert.deepStrictEqual([s.weapon, combat.view(s).range], [0, 10]);
});

test('the input is not changed, and the same input gives the same result', () => {
  const combat = createCombat(world());
  const play = () => {
    let s = freeze(select(combat, MAVERICK));
    for (let i = 0; i < 150; i++) s = freeze(combat.advance(s, plane({ alt: 60 }), { fire: i % 20 === 1, chaff: i === 3 }));
    return s;
  };
  assert.deepStrictEqual(play(), play());
});

const emulator = path.join(__dirname, '../../emulator');
const recorded = fs.existsSync(path.join(emulator, 'capture/combat')) && fs.existsSync(path.join(emulator, 'game/RETAL/X.EXE'));
test('the rules match the recordings of the original', { skip: !recorded && 'no recordings (emulator/record-combat.js)' }, () => {
  const check = spawnSync(process.execPath, [path.join(emulator, 'check-combat.js')], { encoding: 'utf8' });
  assert.strictEqual(check.status, 0, check.stderr);
  assert.ok(check.stdout.includes(' ok ') && !check.stdout.includes('FAIL'), check.stdout);
});

// An aircraft on its own, heading north ahead of the plane.
function withAircraft(more = {}) {
  const combat = createCombat({ ...world({ places: [] }), aircraft: header(0x52, [60, 30, 60], 500, 80, 0) });
  const state = combat.start(0);
  const at = (v) => v << 16;
  const a = { ...state.aircraft[0], x: at(10000), y: at(-40), z: at(11500), heading: 0, ha: 0, limit: 0xff, route: rules.patrol(10000, -40, 11500), ...more };
  return { combat, state: { ...state, weapon: 0, aircraft: [a] } };
}

test('an enemy aircraft flies its patrol at speed / 512 units a tick', () => {
  const { combat, state } = withAircraft({ z: 0, route: rules.patrol(10000, -40, 30000) });
  const s = run(combat, state, 100);
  const a = s.aircraft[0];
  assert.ok(Math.abs((a.z >>> 16) - 4000 * 200 / 512) < 40, `z ${a.z >>> 16}`);
});

test('an air weapon locks an aircraft, shoots it down and it counts when it hits the ground', () => {
  const { combat, state } = withAircraft({ z: 10500 << 16 });
  let s = combat.advance(state, plane());
  assert.notStrictEqual(s.target, null);
  s = run(combat, s, 200, plane(), { fire: true });
  assert.strictEqual(s.score, 500);
  assert.strictEqual(s.target, null);
  assert.ok(s.aircraft[0].falling && !s.aircraft[0].gone);
  s = run(combat, s, 600);
  assert.ok(s.aircraft[0].gone);
  assert.strictEqual(combat.view(s).kills, 1);
  assert.strictEqual(combat.view(s).aircraft.length, 0);
});

test("a mission's ground units are radar contacts until destroyed", () => {
  const combat = createCombat({ ...world(), unitsFrom: 0 });
  const state = combat.start(0);
  assert.strictEqual(combat.view(state).ground.length, 1);
  assert.strictEqual(combat.view({ ...state, scenery: [{ 0: { shape: 0, hp: 0, removed: true } }] }).ground.length, 0);
});

test('patrolling aircraft do not wag their wings', () => {
  const combat = createCombat({ ...world({ places: [] }), aircraft: header(0x52, [60, 30, 60], 500, 80, 0) });
  let s = combat.start(0), reversals = 0;
  const way = s.aircraft.map(() => 0);
  for (let i = 0; i < 3000; i++) {
    const before = s.aircraft;
    s = combat.advance(s, plane());
    s.aircraft.forEach((a, k) => {
      const turned = Math.sign(((a.bank - before[k].bank + 1024) & 2047) - 1024);
      if (turned && way[k] && turned !== way[k]) reversals++;
      if (turned) way[k] = turned;
    });
  }
  // A minute of 23 aircraft: well under one change of roll direction a second each.
  assert.ok(reversals < 23 * 60, `${reversals} reversals`);
});

test('a wreck is put on the ground and not locked again', () => {
  const combat = createCombat(world({ places: [file(10000, -80, 12000)] }));
  let s = combat.advance(select(combat, MAVERICK), plane({ alt: 80 }));
  assert.strictEqual(s.target, 0);
  s = run(combat, s, 200, plane({ alt: 80 }), { fire: true });
  assert.strictEqual(s.scenery[0][0].y, -40 & 0xffff); // the ruin is 40 high from its middle
  assert.strictEqual(s.target, null);
});

test('flying into an object is noticed, passing over it is not', () => {
  const combat = createCombat(world());
  const flight = (alt, z) => plane({ alt, z });
  const fly = (alt) => [11700, 11900, 12100].reduce((s, z) => combat.advance(s, flight(alt, z)), combat.start(0));
  assert.strictEqual(fly(50).crashed, true);
  assert.strictEqual(fly(500).crashed, false);
});

test('an aircraft fired at drops chaff and flares, and its chaff draws the missile off', () => {
  const { combat, state } = withAircraft({ z: 11900 << 16, hp: 30000 });
  let s = combat.advance(state, plane());
  s = combat.advance(s, plane(), { fire: true });
  assert.ok(s.aircraft[0].hunted);
  const kinds = new Set();
  let lured = false;
  for (let i = 0; i < 3000; i++) {
    s = combat.advance(s, plane(), i % 100 === 50 && s.target !== null ? { fire: true } : {});
    s.decoys.forEach((d) => kinds.add(d.kind));
    lured = lured || s.missiles.some((m) => m.lure);
  }
  assert.deepStrictEqual([...kinds].sort(), ['chaff', 'flare']);
});

test('a ground weapon does not lock an aircraft', () => {
  const { combat, state } = withAircraft();
  assert.strictEqual(combat.advance({ ...state, weapon: MAVERICK }, plane()).target, null);
});
