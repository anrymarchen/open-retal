'use strict';
// Applies the rules of docs/combat.md to the recordings of record-combat.js,
// one frame to the next, and prints the worst error of each rule.
//   node check-combat.js            all recordings in capture/combat
//   node check-combat.js --plant        change one constant per rule: every rule listed must fail
//   node check-combat.js --plant-cone   the same for the guidance cone, which would hide others
// Tables are read from the player's X.EXE. The arithmetic itself is src/combat/rules.js.
const fs = require('fs'), path = require('path');
const rules_ = require('../src/combat/rules');

const plant = process.argv.includes('--plant'), plantCone = process.argv.includes('--plant-cone');
const k = (right, wrong) => (plant ? wrong : right);
const T = rules_.loadTables(fs.readFileSync(path.join(__dirname, 'game/RETAL/X.EXE')));
const s16 = (v) => (v << 16) >> 16;
// The rules' constants; --plant gives each a wrong value.
const C = { ...rules_.K, ...(plant ? { rateMax: 0x02ff, pitchShift: 4, bankShift: 2, leanShift: 3, speedShift: 17, cannonShift: 2, carry: 0x7fff } : {}), ...(plantCone ? { cone: 0x600 } : {}) };

const rec = (hex) => {
  const b = Buffer.from(hex, 'hex');
  const u = (o) => (o + 2 <= b.length ? b.readUInt16LE(o) : 0), s = (o) => (o + 2 <= b.length ? b.readInt16LE(o) : 0);
  return { u, s, byte: (o) => b[o], x: b.readInt32LE(12), y: b.readInt32LE(16), z: b.readInt32LE(20) };
};
const add32 = (a, b) => (a + b) | 0;
const turn = (a, b) => Math.abs(s16(a - b));

let current = '', current_i = 0, mixed = 0;
const rules = {};
const note = (rule, error) => {
  const r = rules[rule] || (rules[rule] = { n: 0, worst: 0, bad: 0 });
  r.n++; r.worst = Math.max(r.worst, error); if (error) r.bad++;
  if (error && process.argv.includes('-v')) console.log(current, rule, error, current_i);
};

// One guided or straight step of a missile: the state the rules predict from a record.
function missileStep(m, frame, target) {
  const missile = { x: m.x, y: m.y, z: m.z, pitch: m.u(0x24), heading: m.u(0x26), bank: m.u(0x28), pa: m.u(0x51), ha: m.u(0x53), ra: m.u(0x55),
    v: [m.s(0x41), m.s(0x43), m.s(0x45)], speed: m.u(0x47), target: m.u(0x58), start: m.u(0x5a), limit: m.byte(0x57) };
  let aim = null;
  if (target !== undefined && (target !== null || missile.target)) {
    const r = target === null ? rec(frame.plane) : target;
    const lead = missile.target === 0xc00 || (r.u(0x30) - 0x52 & 0xffff) <= k(1, -1);
    aim = { x: r.u(0x0e), y: r.u(0x12), z: r.u(0x16), lead: [0x42, 0x44, 0x46].map((o) => (lead ? (r.byte(o) << 24) >> 24 : 0)) };
  }
  return rules_.missileStep(T, missile, frame.dt, frame.tick, aim, C);
}

// The box test on records: obj and the projectile's two positions.
const whole = (r) => [r.u(0x0e), r.u(0x12), r.u(0x16)];
const crosses = (obj, half, cur, prev) => rules_.crosses(whole(obj), half, cur, whole(prev));

function check(run) {
  current = run.name;
  const F = run.frames, ticked = (i) => F[i].tick;
  const dir = F.map((f) => f.watch.map(([p, h]) => [p, rec(h)]));
  // A sample can fall in the middle of a launch, with the new record half written:
  // flight is checked from the second sample of a record on.
  const settled = (kind, key, i) => {
    if (i < 2) return false;
    const find = (f) => (kind === 'cannon' ? f.cannon[key] : (f.missiles.find(([p]) => p === key) || [])[1]);
    const a = find(F[i - 2]), b = find(F[i - 1]);
    return !!a && !!b && rec(a).u(0x33) === rec(b).u(0x33) && !(kind === 'cannon' && rec(a).byte(0x32) & 0x80);
  };
  const launched = new Set(F[0].missiles.map(([p, h]) => p + ':' + rec(h).u(0x33)));
  for (let i = 1; i < F.length; i++) {
    current_i = i;
    const f = F[i], g = F[i - 1], player = rec(g.plane);
    const dt88 = f.dt << 8;
    // cannon rounds
    for (let s = 0; s < 6; s++) {
      const a = rec(g.cannon[s]), b = rec(f.cannon[s]);
      const alive = !(b.byte(0x32) & 0x80), was = !(a.byte(0x32) & 0x80);
      const fresh = alive && (!was || a.u(0x33) !== b.u(0x33));
      if (fresh) {
        const age = (b.u(0x33) - f.tick) & 0xffff;
        note('cannon: life 110 ticks', age <= k(110, 90) && age >= k(110, 90) - 8 ? 0 : age);
        const p = player.u(0x24), h = player.u(0x26), pi = ~p & 0x7fe, hi = ~h & 0x7fe;
        const v = rules_.cannonDirection(T, pi, hi);
        note('cannon: direction is the nose', Math.max(...[0x41, 0x43, 0x45].map((o, j) => Math.abs(b.s(o) - k(v[j], v[j] >> 1)))));
      } else if (alive && was && settled('cannon', s, i)) {
        const step = rules_.cannonStep(f.dt, C);
        const err = ['x', 'y', 'z'].map((c, j) => Math.abs((b[c] - add32(a[c], a.s(0x41 + 2 * j) * step)) | 0));
        note('cannon: flight (48 units a tick)', Math.max(...err));
      } else if (was && !alive) {
        const over = s16(f.tick - a.u(0x33));
        const hit = run.target && f.effects.some((e, j) => e !== g.effects[j]);
        if (!hit) note('cannon: removed when time is up', over > k(0, 20) && over <= f.dt + 4 ? 0 : Math.abs(over) + 1);
      }
    }
    // missiles
    const before = new Map(g.missiles);
    for (const [p, h] of f.missiles) {
      const b = rec(h), w = f.weapon;
      
      if (!settled('missiles', p, i)) {
        // the launch is judged on the second sample of the record
        const first = before.get(p);
        if (!first || launched.has(p + ':' + b.u(0x33)) || rec(first).u(0x33) !== b.u(0x33)) continue;
        launched.add(p + ':' + b.u(0x33));
        const age = (b.u(0x33) - f.tick) & 0xffff;
        const life = k(T.life[w], T.life[w] - 40);
        note('missile launch: life from table', age <= life && age >= life - 15 ? 0 : Math.abs(life - age));
        note('missile launch: guidance starts 5 ticks in', Math.abs(((b.u(0x33) - b.u(0x5a)) & 0xffff) - (T.life[w] - k(5, 30))));
        note('missile launch: speed from table', Math.abs(b.u(0x47) - k(Math.abs(T.speed[w]), Math.abs(T.speed[w]) + 100)));
        const rear = T.speed[w] < 0;
        const shooter = rec(F[Math.max(i - 2, 0)].plane);
        if (!b.u(0x58)) {
          const want = [shooter.u(0x24) ^ (rear ? k(0x7fe, 0) : 0), shooter.u(0x26) ^ (rear ? k(0x400, 0) : k(0, 0x100))];
          note('missile launch: pitch and heading of the plane', Math.max(turn(b.u(0x24), want[0]), turn(b.u(0x26), want[1])));
          // 84 units to one side (stores 0-5, alternating), measured before the first moves
          const off = ['x', 'z'].map((c) => (b[c] - player[c]) / 65536);
          const nose = rules_.forward(T, b.u(0x24), b.u(0x26)).map((v) => v / 32768);
          const along = off[0] * nose[0] + off[1] * nose[2];
          const aside = Math.hypot(off[0] - along * nose[0], off[1] - along * nose[2]);
          note('missile launch: side offset', Math.max(0, Math.round(Math.abs(aside - (w < 6 ? k(42, 60) : 0))) - 3));
        }
        continue;
      }
      if (!before.has(p)) continue;
      const a = rec(before.get(p));
      if (a.s(0x12) >= 0) continue; // reached the ground
      const t = a.u(0x58) ? (a.u(0x58) === 0xc00 ? rec(f.plane) : (dir[i].find(([q]) => q === a.u(0x58)) || [])[1]) : null;
      if (a.u(0x58) && !t) continue; // target not recorded
      // the delay is compared with the clock inside the frame: skip the boundary frame
      if (a.u(0x58) && Math.abs(s16(a.u(0x5a) - f.tick)) <= f.dt) continue;
      const n = missileStep(a, f, t);
      const pos = Math.max(Math.abs((b.x - n.x) | 0), Math.abs((b.y - n.y) | 0), Math.abs((b.z - n.z) | 0));
      let off = pos;
      if (pos && !n.guided && [f.dt - 1, f.dt + 1, g.dt].some((dt) => { const m = missileStep(a, { ...f, dt }, t); return m.x === b.x && m.y === b.y && m.z === b.z; })) {
        off = 0;
        if (!plant) mixed++;
      }
      note(n.guided ? 'missile: position, guided' : 'missile: position, unguided', off);
      if (n.guided) {
        note('missile guidance: pitch', turn(b.u(0x24), n.pitch));
        note('missile guidance: bank', turn(b.u(0x28), n.bank));
        note('missile guidance: heading', turn(b.u(0x26), n.heading));
      }
      if (a.u(0x58)) note('missile: keeps or drops its target', b.u(0x58) === n.target ? 0 : 1);
    }
    for (const [p, h] of g.missiles) {
      if (f.missiles.some(([q]) => q === p)) continue;
      const a = rec(h);
      if (a.s(0x12) < -200 && !run.target) note('missile: removed when time is up', s16(f.tick - a.u(0x33)) > k(0, 40) ? 0 : 1);
    }
    // decoys
    const old = new Map(g.decoys);
    for (const [p, h] of f.decoys) {
      const b = rec(h);
      if (!old.has(p)) {
        const age = (b.u(0x33) - f.tick) & 0xffff;
        note('decoy: life 256 ticks', age <= k(256, 128) && age > k(256, 128) - 8 ? 0 : age);
        const dy = b.s(0x12) - player.s(0x12) - k(0, 40);
        note('decoy: starts at the plane', Math.abs(b.u(0x0e) - player.u(0x0e)) + Math.abs(b.u(0x16) - player.u(0x16)) + (dy >= 0 && dy <= 2 * f.dt ? 0 : Math.abs(dy)));
      } else {
        const a = rec(old.get(p));
        note('decoy: falls 1 unit a tick', Math.abs(b.s(0x12) - a.s(0x12) - f.dt * k(1, 2)) + Math.abs(b.x - a.x) + Math.abs(b.z - a.z));
      }
    }
    for (const c of ['chaff', 'flare']) if (f[c] !== g[c]) note('decoy: one of the count each launch', Math.abs(g[c] - f[c] - k(1, 2)));
    // radar range
    if (f.rangeIndex !== g.rangeIndex) {
      const next = ((g.rangeIndex - 7) & 3) + k(6, 5);
      note('radar: R steps the range', Math.abs(f.rangeIndex - next) + Math.abs(f.radarRange - (0x0a00 << (f.rangeIndex - 6))));
    }
    // weapon selection
    if (f.weapon !== g.weapon && run.name === 'cycle') {
      let w = g.weapon;
      do { w = w >= 9 ? 0 : w + 1; } while (!f.ammo[w] && w !== g.weapon);
      note('weapons: Enter takes the next one', Math.abs(f.weapon - k(w, w + 1)));
    }
    // lock
    if (f.target && (f.target !== g.target || i === run.clearedAt + 3)) {
      const t = (dir[i].find(([q]) => q === f.target) || [])[1];
      if (t) {
        const w = f.weapon, type = t.u(0x30), cls = T.lockClass[w];
        const range = T.range[w];
        const eligible = cls === 0 ? type === 0x52 || type === 0x53 || type === 0x44 : type < 0x69 && T.eligible[type] !== 0;
        const box = cls === 0 ? k(120, 4) : k(40, 4);
        const inside = Math.abs(t.s(0x1a)) <= box && Math.abs(t.s(0x1e)) <= box && t.s(0x22) < range + (range >> 1);
        note('lock: right kind, in the box, within 1.5 x range', eligible && inside ? 0 : 1);
      }
    }
  }
  // hits and damage
  const watched = run.shapes ? Object.keys(run.shapes).map(Number) : [];
  let struck = false;
  for (let i = 1; i < F.length && watched.length; i++) {
    current_i = i;
    const f = F[i], g = F[i - 1];
    for (const p of watched) {
      const a = dir[i - 1].find(([q]) => q === p)[1], b = dir[i].find(([q]) => q === p)[1];
      if (a.s(0x2e) < 0) continue;
      const chain = run.shapes[p], step = chain.findIndex((c) => c.shape === a.u(0x2a));
      if (step < 0) continue;
      const hits = [];
      for (const [q, h] of g.missiles) {
        if (!settled('missiles', q, i)) continue;
        const after = f.missiles.find(([r]) => r === q);
        const cur = missileStep(rec(h), f, rec(h).u(0x58) ? (dir[i].find(([r]) => r === rec(h).u(0x58)) || [])[1] : null);
        const at_ = (n) => [n.x >>> 16, n.y >>> 16, n.z >>> 16];
        if (crosses(a, chain[step].half.map((v) => v - (v >> k(5, 0))), at_(cur), rec(h))) hits.push({ weapon: f.weapon, gone: !after });
      }
      for (let s = 0; s < 6; s++) {
        const c = rec(g.cannon[s]);
        if (c.byte(0x32) & 0x80) continue;
        const stepped = (f.dt << 8 >> 1) - (f.dt << 8 >> 3);
        const next = [[c.x, 0x41], [c.y, 0x43], [c.z, 0x45]].map(([p, o]) => add32(p, c.s(o) * stepped) >>> 16);
        if (crosses(a, chain[step].half, next, c)) hits.push({ weapon: 9, gone: !!(rec(f.cannon[s]).byte(0x32) & 0x80) });
      }
      const flat = chain[step].half[1] === 0 && chain[step].code !== 0x2a;
      const damaged = b.s(0x2e) !== a.s(0x2e);
      if (hits.length && !flat) {
        note('hit test: box crossed means a hit', damaged ? 0 : 1);
        struck = true;
      } else if (damaged) { note('hit test: box crossed means a hit', 1); }
      if (damaged && hits.length) {
        const damage = hits.reduce((sum, h) => sum + exe_strength(run, h.weapon), 0) * k(1, 2);
        const after = chain[step + 1];
        const result = rules_.strike(a.s(0x2e), damage, chain[step].points, after ? after.strength : null, true, C);
        // The loop keeps reading the shape that was hit, so it scores that shape again.
        const n = result.destroyed && after ? step + 1 : step;
        const hp = result.hp, points = result.destroyed && after ? result.score : 0;
        note('damage: hit points and wreck', Math.abs(b.s(0x2e) - hp) + (b.u(0x2a) === chain[n].shape ? 0 : 1));
        const score = (x) => Buffer.from(x, 'hex').readUInt32LE(0);
        note('damage: points added to the score', Math.abs(((score(f.score) - score(g.score)) | 0) - points * k(1, 2)));
      }
    }
  }
  return struck;
}
// A projectile's damage is the strength word of its own shape (recorded per run).
function exe_strength(run, weapon) {
  return run.strength[weapon];
}

const dir = path.join(__dirname, 'capture/combat');
const runs = fs.readdirSync(dir).filter((f) => f.endsWith('.json')).map((f) => JSON.parse(fs.readFileSync(path.join(dir, f))));
let frames = 0;
for (const run of runs) { frames += run.frames.length; check(run); }
console.log(`${runs.length} recordings, ${frames} frames${plant ? ', one constant of each rule changed' : ''}`);
console.log(`missile frames that moved by a neighbouring time step (sample taken mid-frame): ${mixed}`);
for (const [name, r] of Object.entries(rules)) console.log(`${r.bad ? 'FAIL' : ' ok '} ${name}: ${r.n} checks, ${r.bad} wrong, worst ${r.worst}`);
