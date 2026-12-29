'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs'), path = require('path');
const Flight = require('./core');

const root = path.join(__dirname, '..', '..');
const found = require('../../tools/trial/files').locate(root);
const exe = found ? found.files['X.EXE'] : '';
const flights = path.join(root, 'emulator', 'capture', 'flights');
const noGame = fs.existsSync(exe) ? false : 'no game files';
const noRecordings = fs.existsSync(flights) && fs.existsSync(path.join(root, 'emulator', 'game', 'RETAL', 'X.EXE'))
  ? false : 'emulator/capture/flights or the emulator game copy is missing';

test('recordings replay exactly, a frame at a time and as whole runs', { skip: noRecordings }, () => {
  const check = require('../../emulator/check-flight.js');
  const names = fs.readdirSync(flights).filter((f) => f.endsWith('.json'));
  for (const file of names) {
    const f = check.load(file.slice(0, -5));
    let free = f[0];
    for (let i = 1; i < f.length && check.consecutive(f[i - 1], f[i]); i++) {
      const p = { ...f[i - 1], ...check.outside(f[i]) }, early = check.isEarly(p, f[i]);
      assert.strictEqual(check.wrong(check.step(p, f[i], early), f[i]), 0, `${file} step ${i}`);
      free = check.step({ ...free, keys: f[i - 1].keys, shift: f[i - 1].shift, options: f[i - 1].options, ...check.outside(f[i]) }, f[i], early);
      assert.strictEqual(check.wrong(free, f[i]), 0, `${file} free run, frame ${i}`);
    }
  }
});

test('flight core', { skip: noGame }, async (t) => {
  const tables = Flight.loadTables(fs.readFileSync(exe));
  const core = Flight.createCore(tables);
  const run = (s, frames, controls = {}, ticks = 2, with_ = core) => {
    for (let i = 0; i < frames && !s.ending; i++) s = with_.advance(s, controls, ticks);
    return s;
  };
  const press = (s, ...events) => core.advance(s, { events }, 2);
  // On the first Middle East runway, rolling or about to touch down.
  const onRunway = (over = {}) => ({ ...core.start('runway'), ...over });

  await t.test('advance does not change its input', () => {
    const s = core.start('air'), before = JSON.stringify(s);
    core.advance(s, { right: true, down: true, events: ['gear', 'brake', 20, 'autopilot'] }, 2);
    assert.strictEqual(JSON.stringify(s), before);
  });

  await t.test('turn rate does not depend on the step size when turnRate is set', () => {
    for (const rate of [12, 40]) {
      const fixed = Flight.createCore(tables, { turnRate: rate });
      const banked = { ...fixed.start('air'), bank: 10923 };              // 60 degrees
      const headings = [1, 2, 5].map((dt) => run(banked, 500 / dt, {}, dt, fixed).heading);
      assert.strictEqual(headings[1], headings[0]);
      assert.strictEqual(headings[2], headings[0]);
      assert.notStrictEqual(headings[0], banked.heading);
    }
    // Without it, the original: one turn step a frame.
    const banked = { ...core.start('air'), bank: 10923 };
    const [a, b] = [1, 2].map((dt) => (run(banked, 100 / dt, {}, dt).heading - banked.heading) & 0xffff);
    assert.ok(Math.abs(a - 2 * b) < 100, `${a} ${b}`);
  });

  await t.test('resting on the runway does not end the mission', () => {
    let s = run(core.start('runway'), 1500);
    assert.strictEqual(s.ending, 0);
    assert.strictEqual(s.speed, 0);
    s = run(s, 200, { up: true });
    s = run(s, 200, { down: true });
    assert.strictEqual(s.reason, null);
    assert.strictEqual(s.alt, 20);
  });

  await t.test('takes off from the runway', () => {
    assert.ok(core.start('runway').modes & 2, 'brakes on');
    let s = press(core.start('runway'), 'flaps', 'brake', 'full');
    for (let i = 0; i < 1500 && s.speed < 2200; i++) s = core.advance(s, {}, 2);
    s = run(s, 60, { down: true });
    s = press(s, 'gear', 'flaps');
    s = run(s, 250);
    assert.strictEqual(s.reason, null);
    assert.ok(s.alt > 100, `altitude ${s.alt}`);
  });

  await t.test('a good landing, braked to a stop', () => {
    let s = onRunway({ alt: 60, speed: 1500, autoSpeed: 1500, pitch: 0x10000 - 700, auto: 1 });
    for (let i = 0; i < 500 && s.alt > 20; i++) s = core.advance(s, {}, 2);
    assert.strictEqual(s.alt, 20);
    assert.strictEqual(s.reason, null);
    s = run(press(s, 'brake'), 1000);
    assert.strictEqual(s.reason, null);
    assert.strictEqual(s.speed, 0);
  });

  await t.test('each way of ending on the ground', () => {
    const end = (over) => core.advance(onRunway({ auto: 1, speed: 1200, ...over }), {}, 2);
    assert.strictEqual(end({}).reason, null);
    const cases = [
      [{ x: 0, xExt: 0 }, 'runway', 7], [{ bank: 2000 }, 'bank', 7], [{ pitch: 0x10000 - 2200, auto: 0x11, speed: 3000, alt: 20 }, 'pitch', 7],
      [{ speed: 30 }, 'slow', 7], [{ devices: 2 }, 'gear', 7], [{ modes: 2, throttle: 400 }, 'brake', 15],
    ];
    for (const [over, reason, code] of cases) {
      // Pitch decays on the ground, so that case arrives from just above it.
      let s = reason === 'pitch' ? run(onRunway({ alt: 24, speed: 1200, pitch: 0x10000 - 2200, auto: 1 }), 100) : end(over);
      assert.strictEqual(s.reason, reason);
      assert.strictEqual(s.ending, code);
      const after = core.advance(s, { events: ['full'] }, 2);
      assert.deepStrictEqual(after, s, 'nothing moves after the end');
    }
  });

  await t.test('gear cannot be raised on the ground; flaps can', () => {
    const s = press(core.start('runway'), 'gear', 'flaps');
    assert.strictEqual(s.devices, 0x0202);
  });

  await t.test('pose is in the renderer\'s units', () => {
    const p = Flight.pose(core.start('air'));
    assert.deepStrictEqual([p.x, p.z, p.altitude, p.heading, p.speed], [0, -2533, 3000, 180, 400]);
    assert.ok(Flight.pose({ ...core.start('air'), bank: 0x10000 - 8192 }).bank > 0, 'right bank is positive');
  });
});
