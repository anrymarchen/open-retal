'use strict';
// Records weapons, projectiles, decoys, effects and hit objects of the running
// original, one row per game frame. See docs/combat.md.
//   node record-combat.js all | NAME [...]
// Start the emulator and enter the quick mission first (docs/emulator.md).
// Memory-only patches used here (the game files are untouched):
//   - freeze.js holds the plane's position (NOPs over the position writes);
//   - weapon, target, decoy counts and weapon damage are written before a run.
// Output: capture/combat/NAME.json
const fs = require('fs'), path = require('path'), http = require('http');
const { spawn, spawnSync } = require('child_process');
const { exe, at, adr, api, base } = require('./state.js');

const SS = 0x20000; // the object records are in the stack segment, this far above the program
const word = (o) => exe.readUInt16LE(o);
const operand = (pattern, skip) => word(at(pattern) + skip);
// Addresses, each taken from an instruction that uses it.
const A = {
  tick: operand('a0 ?? ?? 8a c8 2a 06 ?? ?? 3c 1a 72', 1),
  dt: operand('3c 1a 72 02 b0 19 a2 ?? ??', 7),
  weapon: operand('8b 1e ?? ?? 38 bf ?? ?? 74', 2),
  ammo: operand('8b 1e ?? ?? 38 bf ?? ?? 74', 6),
  cannon: operand('b9 06 00 bd ?? ?? b0 80', 4) + 0x51,
  target: operand('8b 0e ?? ?? 89 4e 58', 2),
  chaff: operand('bf ?? ?? 80 3d 00 74 ?? c6 06', 1),
  missiles: operand('be ?? ?? e8 ?? ?? b0 04 f6 06', 1),
  chaffList: operand('be ?? ?? e8 ?? ?? be ?? ?? e8 ?? ?? be ?? ?? 2b ed', 1),
  rangeIndex: operand('8a 0e ?? ?? 80 e9 07 80 e1 03', 2),
  radarRange: operand('b8 00 0a d3 e0 80 c1 06 a3 ?? ??', 9),
};
A.flare = operand('bf ?? ?? 80 3d 00 74 ?? c6 06 ?? ?? 01', 1);
A.chaff = A.flare - 8; // the two counters are 8 bytes apart
A.level = operand('1a c0 02 06 ?? ??', 4);
A.enemy = A.missiles + 6;
A.flareList = A.chaffList + 6;
const DAMAGE = operand('f7 06 ?? ?? 02 00 75 ?? be', 2), EFFECTS = 0xe88, SHAPE_SEGMENT = 0xfd76, WEAPON_SHAPES = operand('d1 e3 8b b7 ?? ?? 03 06', 4), PLOTTED = operand('80 0e ?? ?? 01 b4 0f', 2), LAUNCH_LAMP = operand('80 0e ?? ?? 10 f6 06', 2);
const SCORE = operand('26 8b 45 1e 99 01 06 ?? ?? 10 16', 7), MISSION_END = 0xf3b0, HIT_TREES = 0x318c;

const agent = new http.Agent({ keepAlive: true, maxSockets: 1 });
const get = (address, length) => new Promise((resolve, reject) => {
  http.get(`${api}memory/${address}/${length}`, { agent, headers: { Accept: 'application/octet-stream' } }, (r) => {
    const parts = [];
    r.on('data', (d) => parts.push(d));
    r.on('end', () => resolve(Buffer.concat(parts)));
  }).on('error', reject);
});
const snapshot = async (b) => { const m = await get(b, SS + 0x10000); return { d: m.subarray(0, 0x10000), r: m.subarray(SS) }; };
const list = (M, head) => { const out = []; for (let p = M.d.readUInt16LE(head); p && out.length < 40 && !out.includes(p); p = M.r.readUInt16LE(p)) out.push(p); return out; };
function tree(M, root) {
  const out = [], seen = new Set(), stack = [M.d.readUInt16LE(root)];
  while (stack.length) {
    const p = stack.pop();
    if (!p || seen.has(p)) continue;
    seen.add(p); out.push(p); stack.push(M.r.readUInt16LE(p + 4), M.r.readUInt16LE(p + 6));
  }
  return out;
}
const hex = (M, p, n) => M.r.toString('hex', p, p + n);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const emu = (keys) => spawn('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(__dirname, 'emu.ps1'), 'keys', keys], { stdio: 'ignore' });
const freeze = (...args) => { const r = spawnSync('node', [path.join(__dirname, 'freeze.js'), ...args.map(String)]); if (r.status) throw new Error(String(r.stderr)); };

async function put(b, address, value, size = 2) {
  const d = Buffer.alloc(size);
  if (size === 1) d[0] = value & 0xff; else d.writeUInt16LE(value & 0xffff);
  const r = await fetch(`${api}memory/${b + address}`, { method: 'PUT', headers: { 'Content-Type': 'application/octet-stream' }, body: d });
  if (!r.ok) throw new Error(`write refused: ${r.status}`);
  await r.arrayBuffer();
}

// Leave a finished mission and start the quick mission again.
async function fly(b) {
  const frame = async () => (await get(b + A.tick, 1))[0];
  const moving = async () => { const a = await frame(); await sleep(250); return a !== await frame(); };
  if (await moving() && !(await get(b + MISSION_END, 1))[0]) return;
  freeze('off');
  for (let i = 0; i < 60 && await moving(); i++);
  for (const keys of ['space wait:2500 6 wait:3000 space wait:2000', '6 wait:3000 space wait:2500']) {
    await new Promise((r) => emu(keys).on('exit', r));
    if (await moving() && !(await get(b + MISSION_END, 1))[0]) return;
  }
  throw new Error('the game is not in flight: go to the quick mission first');
}

// weapon: index in the game's list (0-8 stores, 9 cannon).
// target: { type: scenery code, far, height } or { air: true, far }: the plane
// is put `far` units north of it, heading south, looking at it.
const RUNS = {
  cannon: { weapon: 9, keys: 'wait:300 space wait:100 space wait:100 space space space space space space space wait:2000' },
  cannon_held: { weapon: 9, keys: 'wait:300 hold:space:1500 wait:2000' },
  cannon_hit: { weapon: 9, target: { type: 0x3f, far: 1200, height: 200 }, keys: 'wait:500 space wait:300 space wait:300 space wait:300 space wait:1800' },
  aam0: { weapon: 0, keys: 'wait:300 space wait:5000' },
  aam1: { weapon: 1, keys: 'wait:300 space wait:3500' },
  aam2: { weapon: 2, keys: 'wait:300 space wait:3500' },
  aam3: { weapon: 3, keys: 'wait:300 space wait:3500' },
  rear4: { weapon: 4, keys: 'wait:300 space wait:2500' },
  maverick: { weapon: 5, keys: 'wait:300 space wait:5500' },
  csw: { weapon: 6, keys: 'wait:300 space wait:6500' },
  mrasm: { weapon: 7, keys: 'wait:300 space wait:4000' },
  asalm: { weapon: 8, keys: 'wait:300 space wait:4000' },
  maverick_hit: { weapon: 5, target: { type: 0x0d, far: 2500, height: 300 }, keys: 'wait:800 space wait:4500' },
  asalm_hit: { weapon: 8, target: { type: 0x4d, far: 3000, height: 500 }, keys: 'wait:800 space wait:4500' },
  mrasm_hit: { weapon: 7, target: { type: 0x18, far: 2500, height: 300 }, keys: 'wait:800 space wait:4500' },
  csw_hit: { weapon: 6, target: { type: 0x3f, far: 1500, height: 250 }, keys: 'wait:800 space wait:4500' },
  air_hit: { weapon: 1, target: { air: true, far: 1800 }, keys: 'wait:800 space wait:4000' },
  air_cannon: { weapon: 9, target: { air: true, far: 900 }, keys: 'wait:500 hold:space:900 wait:2000' },
  salvo: { weapon: 5, keys: 'wait:300 space space space space space space space space space space wait:2000' },
  chaff: { weapon: 9, keys: 'wait:300 c wait:600 c wait:600 c wait:2500' },
  flare: { weapon: 9, keys: 'wait:300 v wait:600 v wait:600 v wait:2500' },
  // the lock is cleared while recording, so that the game takes it again
  lock_ground: { weapon: 5, unlock: true, target: { type: 0x0d, far: 2500, height: 300 }, keys: 'wait:2000' },
  lock_view: { weapon: 5, unlock: true, target: { type: 0x0d, far: 1800, height: 300 }, keys: 'wait:7000' },
  lock_air: { weapon: 1, unlock: true, target: { air: true, far: 1500 }, keys: 'wait:12000' },
  cycle: { weapon: 9, ammo: true, keys: 'wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:300 enter wait:500' },
  radar: { weapon: 9, keys: 'wait:300 r wait:700 r wait:700 r wait:700 r wait:700 r wait:500' },
};

async function record(name, run, b) {
  await fly(b);
  freeze('on', 0, 0, 3000, 180, 0, 0);
  await sleep(300);
  let M = await snapshot(b);
  let watch = [];
  const info = {};
  if (run.target) {
    let found;
    if (run.target.air) found = list(M, 0x2f1a)[0];
    else {
      const all = tree(M, word(HIT_TREES));
      found = all.filter((p) => M.r.readUInt16LE(p + 48) === run.target.type && M.r.readInt16LE(p + 46) > 0).sort((p, q) => p - q)[0];
    }
    if (!found) throw new Error(`${name}: no target`);
    const tx = M.r.readUInt16LE(found + 14), ty = M.r.readInt16LE(found + 18), tz = M.r.readUInt16LE(found + 22);
    const h = run.target.air ? -ty : run.target.height;
    // Behind an aircraft along its course, so that it stays ahead; north of anything else.
    const vx = run.target.air ? M.r.readInt16LE(found + 0x41) / 32768 : 0, vz = run.target.air ? M.r.readInt16LE(found + 0x45) / 32768 : -1;
    const bearing = Math.atan2(vx, vz) * 180 / Math.PI;
    const pitch = run.target.air ? 0 : -Math.atan2(h - -ty, run.target.far) * 180 / Math.PI;
    freeze('on', Math.round(tx - vx * run.target.far) & 0xffff, Math.round(tz - vz * run.target.far) & 0xffff, h, bearing.toFixed(1), pitch.toFixed(2), 0);
    Object.assign(info, { target: found, placed: { far: run.target.far, height: h, pitch } });
    watch = run.target.air ? [found, ...list(M, 0x2f1a).filter((p) => p !== found)] : [found];
    await sleep(500);
  }
  await put(b, DAMAGE, 0); // weapons undamaged: enemies keep shooting
  await put(b, A.weapon, run.weapon, 2);
  await put(b, A.target, 0);
  await put(b, A.chaff, 9, 1); await put(b, A.flare, 9, 1);
  await sleep(300);
  M = await snapshot(b);
  // Everything near a watched object can be damaged too.
  if (info.target && !run.target.air) {
    const x = M.r.readUInt16LE(info.target + 14), z = M.r.readUInt16LE(info.target + 22);
    for (const p of tree(M, word(HIT_TREES))) {
      const near = (v, w) => Math.abs((v - w) << 16 >> 16) < 2000;
      if (p !== info.target && M.r.readInt16LE(p + 46) >= 0 && near(M.r.readUInt16LE(p + 14), x) && near(M.r.readUInt16LE(p + 22), z) && watch.length < 60) watch.push(p);
    }
  }
  // What each watched object turns into when destroyed: hit points and wreck word of every step.
  const shapes = await get(M.d.readUInt16LE(SHAPE_SEGMENT) * 16, 0x10000);
  const chain = (p) => {
    const out = [];
    for (let s = M.r.readUInt16LE(p + 0x2a); out.length < 6;) {
      const wreck = shapes.readUInt16LE(s + 0x22);
      out.push({ shape: s, strength: shapes.readInt16LE(s + 0x20), wreck, points: shapes.readInt16LE(s + 0x1e), half: [0x16, 0x18, 0x1a].map((o) => shapes.readUInt16LE(s + o)), code: shapes.readUInt16LE(s + 0x1c) });
      if (!(wreck & 0x8000)) break;
      s = M.d.readUInt16LE(0x2f5a + ((~wreck << 1) & 0x3fff));
      if (s <= 1) break;
    }
    return out;
  };
  info.shapes = Object.fromEntries(watch.map((p) => [p, chain(p)]));
  // The damage a projectile does is the strength word of its own shape, per weapon.
  info.strength = [...Array(10)].map((_, i) => shapes.readInt16LE(M.d.readUInt16LE(WEAPON_SHAPES + 2 * i) + 0x20));
  const keys = emu(run.keys);
  let done = 0;
  keys.on('exit', () => { done = Date.now(); });
  const frames = [];
  let last = null;
  const start = Date.now();
  let cleared = false;
  while ((!done || Date.now() - done < 500) && Date.now() - start < 40000) {
    if (run.unlock && !cleared && frames.length > 10) { await put(b, A.target, 0); cleared = true; info.clearedAt = frames.length; }
    M = await snapshot(b);
    const tick = M.d.readUInt16LE(A.tick);
    const u8 = (a) => M.d[a], u16 = (a) => M.d.readUInt16LE(a);
    const row = {
      tick, frameTick: u8(word(at('a0 ?? ?? 8a c8 2a 06 ?? ?? 3c 1a 72') + 7)), dt: u8(A.dt),
      weapon: u16(A.weapon), ammo: [...M.d.subarray(A.ammo, A.ammo + 10)], chaff: u8(A.chaff), flare: u8(A.flare),
      target: u16(A.target), plotted: u8(PLOTTED), launch: u8(LAUNCH_LAMP), end: u8(MISSION_END),
      rangeIndex: u8(A.rangeIndex), radarRange: u16(A.radarRange), level: u8(A.level), damage: u16(DAMAGE), score: M.d.toString('hex', SCORE, SCORE + 4),
      plane: hex(M, 0xc00, 0x51),
      cannon: [0, 1, 2, 3, 4, 5].map((i) => hex(M, A.cannon + 0x51 * i, 0x51)),
      effects: [0, 1, 2, 3, 4, 5, 6, 7].map((i) => hex(M, EFFECTS + 0x35 * i, 0x35)),
      missiles: list(M, A.missiles).map((p) => [p, hex(M, p, 0x5c)]),
      decoys: [...list(M, A.chaffList), ...list(M, A.flareList)].map((p) => [p, hex(M, p, 0x35)]),
      enemy: list(M, A.enemy).map((p) => [p, hex(M, p, 0x5c)]),
      watch: watch.map((p) => [p, hex(M, p, 0x5c)]),
    };
    // The last sample of a frame is taken while it is being drawn, after the update.
    if (last && row.frameTick !== last.frameTick) frames.push(last);
    last = row;
  }
  const dir = path.join(__dirname, 'capture/combat');
  fs.mkdirSync(dir, { recursive: true });
  const out = { name, keys: run.keys, weapon: run.weapon, ...info, frames };
  fs.writeFileSync(path.join(dir, `${name}.json`), JSON.stringify(out).replace(/\},\{"tick"/g, '},\n{"tick"'));
  const f = frames[frames.length - 1];
  console.log(name, 'frames', frames.length, 'end', f.end, 'max missiles', Math.max(...frames.map((r) => r.missiles.length)),
    'target', f.target, 'watch hp', watch.length ? `${Buffer.from(frames[0].watch[0][1], 'hex').readInt16LE(46)}->${Buffer.from(f.watch[0][1], 'hex').readInt16LE(46)}` : '-');
}

module.exports = { A, RUNS };
if (require.main === module) (async () => {
  const want = process.argv.slice(2);
  const names = want[0] === 'all' ? Object.keys(RUNS) : want;
  if (!names.length || names.some((n) => !RUNS[n])) throw new Error('runs: all ' + Object.keys(RUNS).join(' '));
  const { base: b } = await base();
  for (const n of names) await record(n, RUNS[n], b);
  freeze('off');
})().catch((e) => { console.error(e.message); process.exit(1); });
