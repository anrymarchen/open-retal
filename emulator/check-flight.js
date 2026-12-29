'use strict';
// Tests the rules in docs/flight.md against the recordings in capture/flights.
//   node check-flight.js [run ...]       one step at a time, from each recorded frame to the next
//   node check-flight.js --free [run ...] whole runs from the first frame, fed only time and input
// The arithmetic is src/flight/core.js; lookup tables are read from the player's own X.EXE.
const fs = require('fs'), path = require('path');
const Flight = require('../src/flight/core.js');

const tables = Flight.loadTables(fs.readFileSync(path.join(__dirname, 'game/RETAL/X.EXE')));
const s16 = (v) => (v << 16) >> 16, s8 = (v) => (v << 24) >> 24;

// Key events (flaps, gear, speed brake, full throttle, autopilot, throttle keys) take effect just before
// or just after the flight step of their frame; a recording cannot tell which in advance.
function events(s, n) {
  s.devices ^= (n.devices ^ s.devices) & 0x0202;
  s.auto |= n.auto & 0x22; s.autoSpeed = n.autoSpeed; s.pilot = n.pilot;
  if (!(n.pilot & 2)) s.modes = (s.modes & ~2) | (n.modes & 2);
  if (keyed(n.throttle, s.throttle)) s.throttle = n.throttle;
}

// One frame. p: state after the previous frame. n: supplies what is input only (dt, keys, key events).
function step(p, n, early = false) {
  // The game reads the keys early in the frame: what was held at the end of the previous one,
  // unless a key changed in between, which its stored target shows.
  const got = Flight.input(p, n.dt << 8, p.keys, p.shift & 4);
  const held = got.rollTarget !== n.rollTarget || got.pitchTarget !== n.pitchTarget ? n : p;
  const apply = (s) => events(s, n);
  return Flight.step(tables, p, { dt: n.dt, keys: held.keys, shift: held.shift & 4, [early ? 'before' : 'after']: apply });
}

const RULES = {
  'keys -> roll command': ['rollCmd'], 'keys -> pitch command': ['pitchCmd', 'pitchSlew'], 'load factor': ['g'],
  'pitch': ['pitch'], 'bank': ['bank'], 'heading': ['heading'], 'airspeed': ['speed', 'speedFrac'],
  'speed ceiling': ['ceiling'], 'altitude': ['alt', 'altFrac'], 'ground X': ['x', 'xLo', 'xExt'], 'ground Z': ['z', 'zLo', 'zExt'],
  'throttle': ['throttle'], 'fuel': ['fuel', 'fuelLo'], 'stall flag': ['flags'], 'flap/gear damage': ['devices'],
};
const ANGLES = new Set(['pitch', 'bank', 'heading', 'rollCmd', 'pitchCmd', 'pitchSlew']);
const diff = (k, a, b) => (k === 'flags' ? (a ^ b) & 8 : ANGLES.has(k) ? Math.abs(s16(a - b)) : k === 'g' ? Math.abs(s8(a - b)) : Math.abs(a - b));

const dir = path.join(__dirname, 'capture/flights');
function load(name) {
  const d = JSON.parse(fs.readFileSync(path.join(dir, name + '.json')));
  return d.frames.map((f) => Object.fromEntries(d.columns.map((k, i) => [k, f[i]])));
}
const consecutive = (p, n) => ((n.frame - p.frame) & 255) === n.dt && n.ending === 0;
// Throttle keys move it by 5 or 20 between flight steps.
const keyed = (got, want) => [5, 10, 20, 40].includes(Math.abs(got - want));
const feet = (a, b) => 4 * ((a.x - b.x) ** 2 + (a.z - b.z) ** 2) ** 0.5;

const wrong = (s, n) => Object.values(RULES).flat().reduce((c, k) => c + (diff(k, s[k], n[k]) ? 1 : 0), 0);
// Which side of the step this frame's key events fell on, judged from the recorded frame before it.
function isEarly(p, n) {
  const late = wrong(step(p, n), n);
  return late > 0 && wrong(step(p, n, true), n) < late;
}
const outside = (n) => ({ engine: n.engine, state: n.state });      // not flight state

if (require.main === module) {
  const args = process.argv.slice(2), free = args.includes('--free');
  let names = args.filter((a) => a !== '--free');
  if (!names.length) names = fs.readdirSync(dir).filter((f) => f.endsWith('.json')).map((f) => f.slice(0, -5));
  if (free) {
    console.log('run            frames  seconds  speed(kt)  altitude(ft)  ground(ft)  pitch/bank/heading (deg)');
    for (const name of names) {
      const f = load(name);
      let s = f[0], i = 1, t = 0;
      for (; i < f.length && consecutive(f[i - 1], f[i]); i++) {
        s = step({ ...s, keys: f[i - 1].keys, shift: f[i - 1].shift, options: f[i - 1].options, ...outside(f[i]) }, f[i], isEarly({ ...f[i - 1], ...outside(f[i]) }, f[i]));
        t += f[i].dt;
      }
      const l = f[i - 1], deg = (k) => (diff(k, s[k], l[k]) * 360 / 65536).toFixed(2);
      console.log(name.padEnd(14), String(i).padStart(6), (t / 100).toFixed(1).padStart(8), (Math.abs(s.speed - l.speed) / 8).toFixed(2).padStart(10),
        String(4 * Math.abs(s.alt - l.alt)).padStart(13), feet(s, l).toFixed(0).padStart(11), ` ${deg('pitch')} / ${deg('bank')} / ${deg('heading')}`);
    }
  } else {
    const stat = {};
    for (const k of Object.keys(RULES)) stat[k] = { n: 0, bad: 0, max: 0, where: '' };
    let pairs = 0, skipped = 0, earlies = 0;
    for (const name of names) {
      const f = load(name);
      for (let i = 1; i < f.length; i++) {
        if (!consecutive(f[i - 1], f[i])) { skipped++; continue; }
        pairs++;
        const p = { ...f[i - 1], ...outside(f[i]) }, early = isEarly(p, f[i]);
        const s = step(p, f[i], early);
        if (early) earlies++;
        for (const [rule, keys] of Object.entries(RULES)) {
          const t = stat[rule];
          const e = keys.map((k) => diff(k, s[k], f[i][k]));
          t.n++;
          if (e.some((v) => v)) t.bad++;
          if (e[0] > t.max) { t.max = e[0]; t.where = `${name}#${i}`; }
        }
      }
    }
    console.log(`${names.length} runs, ${pairs} frame steps (${skipped} skipped: missed frame or mission over; key events taken before the step in ${earlies})`);
    console.log('rule                    exact      wrong   largest error (raw units)');
    for (const [rule, t] of Object.entries(stat)) console.log(rule.padEnd(22), `${(100 * (t.n - t.bad) / t.n).toFixed(2)}%`.padStart(8), String(t.bad).padStart(7), `  ${t.max} ${t.where}`);
  }
}
module.exports = { step, load, isEarly, consecutive, outside, wrong };
