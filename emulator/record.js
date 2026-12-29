'use strict';
// Records the running original's flight state, one row per game frame, while a
// key script is sent to it. See docs/flight.md.
//   node record.js all            every run in RUNS
//   node record.js NAME [...]     chosen runs
// Start the emulator and enter the quick mission first (docs/emulator.md).
// Output: capture/flights/NAME.json
const fs = require('fs'), path = require('path'), { spawn } = require('child_process');
const http = require('http');
const { exe, at, api, mem, base } = require('./state.js');
// Sampling reuses one connection: thousands of new ones run the PC out of local ports.
const agent = new http.Agent({ keepAlive: true, maxSockets: 1 });
const sample = (address, length) => new Promise((resolve, reject) => {
  http.get(`${api}memory/${address}/${length}`, { agent, headers: { Accept: 'application/octet-stream' } }, (r) => {
    const parts = [];
    r.on('data', (d) => parts.push(d));
    r.on('end', () => resolve(Buffer.concat(parts)));
  }).on('error', reject);
});

// name: [pattern in X.EXE, offset of the address inside the match, size in bytes]
const P = {
  speed: ['8b 0e ?? ?? 81 f9 d0 07 7d 03', 2], speedFrac: ['01 06 ?? ?? 13 16 ?? ??', 2],
  bank: ['b8 ?? ?? e8 ?? ?? 8b f0', 1, 'imm'], pitch: ['b8 ?? ?? 03 c2 84', 1, 'imm'],
  heading: ['8b 0e ?? ?? f7 ad ?? ??', 2], g: ['8a e0 2a 26 ?? ?? 79 02 f6 dc', 4, 1],
  alt: ['05 ?? ?? 8b e8 81 d2 ?? ?? 52', 7, 'imm'], altFrac: ['05 ?? ?? 8b e8 81 d2 ?? ?? 52', 1, 'imm'],
  xLo: ['01 06 ?? ?? a1 ?? ?? 89 46 4b', 2], x: ['01 06 ?? ?? a1 ?? ?? 89 46 4b', 5],
  zLo: ['01 06 ?? ?? a1 ?? ?? 89 46 4f', 2], z: ['01 06 ?? ?? a1 ?? ?? 89 46 4f', 5],
  xExt: ['8a c6 98 10 26 ?? ?? 8b', 5, 1],
  rollCmd: ['b8 ?? ?? 8b 0e ?? ?? 3b c1', 1, 'imm'], pitchCmd: ['b8 ?? ?? 74 0b f6 06', 1, 'imm'],
  throttle: ['a1 ?? ?? 2d 87 00', 1], fuelLo: ['29 06 ?? ?? 19 16 ?? ??', 2], fuel: ['29 06 ?? ?? 19 16 ?? ??', 6],
  ceiling: ['ba ?? ?? 3b c2 7e', 1, 'imm'], dt: ['2a 26 ?? ?? 76 0a', 2, 1], frame: ['a0 ?? ?? 8a c8 2a 06 ?? ?? 3c 1a 72', 7, 1],
  tick: ['a0 ?? ?? 8a c8 2a 06 ?? ?? 3c 1a 72', 1], devices: ['a1 ?? ?? 25 03 03', 1], modes: ['f6 06 ?? ?? 02 74 08 81 3e', 2, 1],
  auto: ['f6 06 ?? ?? 20 74 ?? f6 06 ?? ?? 08 75', 2, 1],
  // input processing: previous target and slewed command for each axis
  rollTarget: ['b8 ?? ?? 89 1e ?? ?? 2b d8', 1, 'imm'], pitchTarget: ['b8 ?? ?? 89 0e ?? ?? 2b c8', 1, 'imm'],
  rollSlew: ['b8 ?? ?? 3b c3 7f', 1, 'imm'], pitchSlew: ['b8 ?? ?? 3b c1 7f', 1, 'imm'],
  shift: ['f6 06 ?? ?? 04 74 ?? b5 18', 2, 1], engine: ['f7 06 ?? ?? 08 00 75 ?? 50 d1 e0', 2, 1],
  options: ['f6 06 ?? ?? 80 74 ?? f6 06 ?? ?? 02 74', 2, 1], autoSpeed: ['81 3e ?? ?? ?? ?? 72 05', 4, 'imm'],
  pilot: ['f6 06 ?? ?? 02 74 ?? 83 3e', 2, 1], state: ['80 3e ?? ?? 0c 74 44', 2, 1], ending: ['38 06 ?? ?? 73 03 a2', 2, 1], flags: ['80 26 ?? ?? f7', 2, 1], keys: ['a1 ?? ?? 24 94', 1],
};
const adr = {};
for (const [k, [pattern, off, size]] of Object.entries(P)) {
  const i = at(pattern) + off;
  adr[k] = { a: size === 'imm' ? i : exe.readUInt16LE(i), size: size === 1 ? 1 : 2 };
}
adr.xExt.size = 1;
adr.zExt = { a: adr.xExt.a + 1, size: 1 };
const names = Object.keys(adr);
// runway list: five (x, z) word pairs per theatre
const runways = exe.readUInt16LE(at('be ?? ?? 03 f0 ad') + 1), theatre = exe.readUInt16LE(at('f6 26 ?? ?? be ?? ?? 03 f0') + 2);

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const send = (keys) => spawn('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', path.join(__dirname, 'emu.ps1'), 'keys', keys], { stdio: 'ignore' });
// From the main menu back into the quick mission, when the last run ended it.
async function fly(b) {
  const frame = async () => (await sample(b + adr.frame.a, 1))[0];
  const moving = async () => { const a = await frame(); await sleep(300); return a !== await frame(); };
  const over = async () => (await sample(b + adr.ending.a, 1))[0];
  if (await moving() && !await over()) return;
  for (let i = 0; i < 100 && await moving(); i++); // let the end sequence finish
  await sleep(3000);
  // The second try first clears the mission report left on screen.
  for (const keys of ['6 wait:3000 space wait:2500', 'space wait:2500 6 wait:3000 space wait:2500']) {
    await new Promise((r) => send(keys).on('exit', r));
    if (await moving()) return;
  }
  throw new Error('the game is not in flight: go to the quick mission first');
}

const ALT = 3000, SPEED = 3200;
// state written before each run (raw game units); unnamed values stay as they are
const level = { flags: 0, fuel: 8000, auto: 0, rollSlew: 0, pitchSlew: 0, alt: ALT, speed: SPEED, speedFrac: 0, pitch: 0, bank: 0, heading: 0x8000, g: 10, throttle: 300, devices: 0, modes: 0 };
// written after every run so that the plane does not hit anything before the next one
const park = { alt: ALT, pitch: 0, bank: 0, speed: SPEED, throttle: 300, flags: 0, fuel: 8000, auto: 0, devices: 0, modes: 0, pitchSlew: 0, rollSlew: 0 };
const RUNS = {
  level: { keys: 'wait:8000', setup: level },
  accelerate: { keys: 'wait:10000', setup: { ...level, speed: 1600, throttle: 500 } },
  decelerate: { keys: 'wait:10000', setup: { ...level, speed: 4800, throttle: 135 } },
  throttle_keys: { keys: 'wait:300 plus wait:400 plus wait:400 plus wait:600 minus wait:400 minus wait:400 minus wait:600 z wait:2500 minus wait:400', setup: level },
  roll: { keys: 'wait:800 hold:right:900 wait:1500 hold:left:1800 wait:1500 hold:right:900 wait:1000', setup: level },
  pitch: { keys: 'wait:800 hold:down:1500 wait:2000 hold:up:2500 wait:2000 hold:down:900 wait:800', setup: level },
  turn: { keys: 'wait:500 hold:right:500 wait:400 hold:down:5000 wait:4000', setup: { ...level, throttle: 500 } },
  stall: { keys: 'wait:500 hold:down:3500 wait:3000 hold:down:2000 wait:6000', setup: { ...level, speed: 2000, throttle: 135 } },
  devices: { keys: 'wait:700 g wait:2000 f wait:2000 b wait:2000 b wait:1000 f wait:1000 g wait:1500', setup: { ...level, speed: 1800 } },
  autopilot: { keys: 'wait:300 hold:right:500 hold:down:500 wait:500 a wait:6000 a wait:500', setup: level },
  // Placed on the first runway of the theatre, heading south (the runway runs south from its listed point).
  takeoff: { keys: 'wait:600 z wait:2500 hold:left:300 hold:right:300 wait:1400 hold:down:700 wait:1200 g wait:1200', setup: { ...level, alt: 20, speed: 160, throttle: 135, devices: 0x0200, auto: 0x10 }, runway: true },
  touchdown: { keys: 'wait:2500 b wait:1500 b wait:800 hold:right:400 wait:1500', setup: { ...level, alt: 60, speed: 1500, pitch: -700, throttle: 135, devices: 0x0202, auto: 0 }, runway: true },
  fuel_out: { keys: 'wait:4000', setup: { ...level, fuel: 1, throttle: 500 } },
  fast_devices: { keys: 'wait:500 g wait:700 f wait:1500 b wait:2500', setup: { ...level, speed: 3400, throttle: 500 } },
};

async function record(name, run, b) {
  await fly(b);
  const put = async (k, v) => {
    const d = Buffer.alloc(adr[k].size);
    if (adr[k].size === 1) d[0] = v & 0xff; else d.writeUInt16LE(v & 0xffff);
    const r = await fetch(`${api}memory/${b + adr[k].a}`, { method: 'PUT', headers: { 'Content-Type': 'application/octet-stream' }, body: d });
    if (!r.ok) throw new Error(`write refused: ${r.status}`);
    await r.arrayBuffer();
  };
  const setup = { ...run.setup };
  if (run.runway) {
    const all = await sample(b, 65536), r = runways + 20 * all[theatre];
    Object.assign(setup, { x: all.readUInt16LE(r), z: all.readUInt16LE(r + 2) - 100, xLo: 0, zLo: 0 });
  }
  // Altitude goes last, after a few frames: the ground test must see the new place and attitude.
  const { alt, ...first } = setup;
  for (const [k, v] of Object.entries(first)) await put(k, v);
  await sleep(150);
  if (alt !== undefined) await put('alt', alt);
  await sleep(200);
  const keys = send(run.keys);
  let done = 0;
  keys.on('exit', () => { done = Date.now(); });
  const frames = [];
  let last = null;
  const start = Date.now();
  while ((!done || Date.now() - done < 500) && Date.now() - start < 40000) {
    const all = await sample(b, 65536);
    const row = names.map((k) => (adr[k].size === 1 ? all[adr[k].a] : all.readUInt16LE(adr[k].a)));
    // The last sample of a frame is taken while it is being drawn, after the update.
    if (last && row[names.indexOf('frame')] !== last[names.indexOf('frame')]) frames.push(last);
    last = row;
  }
  for (const [k, v] of Object.entries(park)) await put(k, v);
  const dir = path.join(__dirname, 'capture/flights');
  fs.mkdirSync(dir, { recursive: true });
  const out = { name, tickRate: 100, keys: run.keys, setup, columns: names, frames };
  fs.writeFileSync(path.join(dir, `${name}.json`), JSON.stringify(out).replace(/\],\[/g, '],\n['));
  const c = (k) => names.indexOf(k), f = frames[0], l = frames[frames.length - 1];
  console.log(name, 'frames', frames.length, 'speed', f[c('speed')], '->', l[c('speed')], 'alt', f[c('alt')], '->', l[c('alt')]);
}

module.exports = { exe, at, adr, runways };
if (require.main === module) (async () => {
  const want = process.argv.slice(2);
  const list = want[0] === 'all' ? Object.keys(RUNS) : want;
  if (!list.length || list.some((n) => !RUNS[n])) throw new Error('runs: all ' + Object.keys(RUNS).join(' '));
  const { base: b } = await base();
  for (const n of list) await record(n, RUNS[n], b);
})().catch((e) => { console.error(e.message); process.exit(1); });
