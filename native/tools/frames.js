'use strict';
// Compares the C picture with the JavaScript's, pixel for pixel, for poses in all four areas. Run
// native\build.cmd first, then:   node native/tools/frames.js [--png n]
// --png n also writes the first n differing frames (or n samples) to build/frames/ to look at.
const fs = require('fs'), path = require('path');
const { execFileSync } = require('child_process');
const root = path.join(__dirname, '..', '..');
const R = require(path.join(root, 'tools/trial/retal'));
const { locate } = require(path.join(root, 'tools/trial/files'));
const { loadClassicData } = require(path.join(root, 'src/classic/load'));
const { renderFrame } = require(path.join(root, 'src/classic/frame'));
const { indexedPng } = require(path.join(root, 'src/classic/indexed-png'));
const { snapshots } = require('./fight');
const Flight = require(path.join(root, 'src/flight/core'));

const found = locate(root);
const data = loadClassicData(R.openGame(found.dir, found.files));
const tables = Flight.loadTables(fs.readFileSync(found.files['X.EXE']));
const core = Flight.createCore(tables);

let seed = 1;
const random = () => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) / 16777216; };
const between = (a, b) => a + random() * (b - a);
const pick = (list) => list[Math.floor(random() * list.length)];

// Placed objects are in the file's positions; the eye, and all else here, in the game's: half a map on.
const inGame = (v) => ((v + 65536) % 65536) - 32768;
const placed = (t) => { const r = pick(t.scenery); return { pos: [inGame(r.pos[0]), r.pos[1], inGame(r.pos[2])] }; };
const poses = [];
function add(kind, theatre, over = {}) {
  poses.push({
    kind, theatre, x: between(-32000, 32000), z: between(-32000, 32000), altitude: between(20, 3000), heading: between(0, 360),
    pitch: between(-20, 20), bank: between(-60, 60), speed: Math.floor(between(0, 900)), g: Math.round(between(-30, 90)) / 10,
    throttle: between(0, 1), fuel: between(0, 1), fuelLeft: Math.floor(between(0, 8340)), lamps: Math.floor(random() * 256),
    wind: random() < 0.5 ? { west: 0, south: 0 } : { west: between(0, 90000), south: between(0, 90000) },
    unlimited: false, ejected: false, ejectArmed: false, abandoned: null, ...over,
  });
}
data.theatres.forEach((t, theatre) => {
  // The quick mission's start and the runway.
  for (const where of ['air', 'runway']) {
    const p = Flight.pose(core.start(where, theatre));
    add(where, theatre, { x: p.x, z: p.z, altitude: p.altitude, heading: p.heading, pitch: p.pitch, bank: p.bank });
  }
  // Looking at things: a little away from a random object, facing it.
  for (let i = 0; i < 90; i++) {
    const r = placed(t), away = between(60, 4000), heading = between(0, 360), a = heading * Math.PI / 180;
    const altitude = between(20, 900);
    add('object', theatre, {
      x: r.pos[0] - away * Math.sin(a), z: r.pos[2] - away * Math.cos(a), altitude, heading,
      pitch: -Math.atan2(altitude + r.pos[1], away) * 180 / Math.PI + between(-4, 4), bank: i % 3 ? 0 : between(-180, 180),
    });
  }
  for (let i = 0; i < 40; i++) add('anywhere', theatre);
  for (let i = 0; i < 10; i++) add('attitude', theatre, { pitch: between(-90, 90), bank: between(-180, 180), altitude: between(20, 16000) });
  // The edge of the war zone and beyond it.
  for (let i = 0; i < 8; i++) add('outside', theatre, { x: pick([-1, 1]) * between(31000, 40000), z: between(-40000, 40000) });
  for (let i = 0; i < 8; i++) {
    const r = placed(t);
    add('unlimited', theatre, { x: r.pos[0], z: r.pos[2] - 1500, heading: between(-30, 30), pitch: -10, bank: 0, altitude: 600, unlimited: true });
  }
  for (let i = 0; i < 4; i++) add('armed', theatre, { ejectArmed: true });
  for (let i = 0; i < 8; i++) {
    const r = placed(t), x = r.pos[0], z = r.pos[2] - 800, altitude = between(20, 2000), heading = between(-20, 20);
    add('ejected', theatre, {
      x, z, altitude, heading, pitch: 0, bank: 0, ejected: true,
      abandoned: i % 2 ? { x, z: z + 732, altitude: altitude * 0.6, heading: between(0, 360), pitch: -30, bank: between(-90, 90) } : null,
    });
  }
});

// The wreck of the plane left behind, exploding: seen from the parachute, at every size and frame.
data.theatres.forEach((t, theatre) => {
  for (let i = 0; i < 24; i++) {
    const r = placed(t), x = r.pos[0], z = r.pos[2], away = between(100, 12000), altitude = between(20, 1500);
    add('wreck', theatre, {
      x, z: z - away, altitude, heading: between(-15, 15), pitch: 0, bank: 0, ejected: true,
      clock: 1000, wreck: { x, z, clock: 1000 - Math.floor(between(0, 300)) },
    });
  }
});
const out = path.join(root, 'build/frames');
fs.mkdirSync(out, { recursive: true });
// Fights: the picture, the HUD and the panel with what combat adds.
snapshots(out, 3, 2500, ({ theatre, script, step, world, view, eye }) => {
  add(eye.kind, theatre, { ...eye, fight: { script, step }, world, combat: view, clock: view.clock });
});
const n = (v) => String(v);
fs.writeFileSync(path.join(out, 'poses.txt'), poses.map((p) => [p.theatre, p.x, p.z, p.altitude, p.heading, p.pitch, p.bank, p.speed, p.g, p.throttle, p.fuel,
  p.fuelLeft, p.lamps, p.wind.west, p.wind.south, +p.unlimited, +p.ejected, +p.ejectArmed, +!!p.abandoned,
  ...(p.abandoned ? ['x', 'z', 'altitude', 'heading', 'pitch', 'bank'].map((k) => p.abandoned[k]) : [])].map(n).join(' ') + ` ${p.clock || 0} ${p.wreck ? `1 ${p.wreck.x} ${p.wreck.z} ${p.wreck.clock}` : '0 0 0 0'} ${p.fight ? `1 ${p.fight.step} ${p.fight.script}` : '0'}`).join('\n') + '\n');
const exeName = process.platform === 'win32' ? 'openretal_frames.exe' : 'openretal_frames';
execFileSync(path.join(root, 'build/native', exeName), [root, path.join(out, 'poses.txt'), path.join(out, 'c.bin')], { stdio: 'inherit' });
const c = fs.readFileSync(path.join(out, 'c.bin'));
if (c.length !== 64000 * poses.length) throw new Error(`the C program drew ${c.length / 64000} of ${poses.length} frames`);

// The same state as the JavaScript takes it.
function state(p) {
  const s = {
    ...p, lamps: { stall: !!(p.lamps & 1), gear: p.lamps & 2 ? (p.lamps & 64 ? 6 : p.lamps & 128 ? 7 : 2) : 0, flaps: p.lamps & 4 ? (p.lamps & 128 ? 6 : p.lamps & 64 ? 7 : 2) : 0, brakes: !!(p.lamps & 8), auto: !!(p.lamps & 16) },
    threat: !!(p.lamps & 32),
  };
  // The plane left behind is drawn with the fight's things: an empty fight, which the view after
  // ejecting shows nothing else of.
  if (p.abandoned) s.combat = { scenery: [], rounds: [], missiles: [], decoys: [], explosions: [], aircraft: [], incoming: [], clock: 0, hud: {} };
  // As the trial page's wrecked() adds it to the fight.
  if (p.wreck) {
    const age = p.clock - p.wreck.clock;
    const blast = { x: p.wreck.x * 65536, y: 0, z: p.wreck.z * 65536, kind: 0, expiry: p.clock + 63 - (age % 64) };
    s.combat = { scenery: [], rounds: [], missiles: [], decoys: [], aircraft: [], incoming: [], hud: {}, clock: p.clock, explosions: age < 250 ? [blast] : [] };
  }
  return s;
}
const draw = (p) => renderFrame(p.world || data, state(p), { unlimited: p.unlimited });
const want = +(process.argv[process.argv.indexOf('--png') + 1] || 0) * (process.argv.includes('--png') ? 1 : 0);
// The C version has the original's own lamps and warning receiver (panel.c), the JavaScript does not.
const LATER = [[32, 116, 52, 7], [88, 116, 132, 21], [208, 115, 80, 24], [0, 139, 32, 60], [296, 138, 24, 12]]; // x, y, width, height
const later = new Uint8Array(64000);
for (const [x, y, w, h] of LATER) for (let r = y; r < y + h; r++) later.fill(1, r * 320 + x, r * 320 + x + w);
const bad = [];
let pixelsOff = 0, written = 0, booms = 0;
poses.forEach((p, i) => {
  const { pixels, palette } = draw(p);
  const mine = c.subarray(64000 * i, 64000 * (i + 1));
  if (p.wreck && Buffer.compare(Buffer.from(renderFrame(data, state({ ...p, wreck: null }), {}).pixels), Buffer.from(pixels))) booms++;
  let off = 0;
  for (let k = 0; k < 64000; k++) if (pixels[k] !== mine[k] && !(later[k] && !p.ejected)) off++;
  if (off) { bad.push({ i, kind: p.kind, theatre: p.theatre, off }); pixelsOff += off; }
  if (written < want && (off || (!bad.length && i % Math.floor(poses.length / want) === 0))) {
    written++;
    fs.writeFileSync(path.join(out, `${i}-js.png`), indexedPng(pixels, palette, 3, 3));
    fs.writeFileSync(path.join(out, `${i}-c.png`), indexedPng(mine, palette, 3, 3));
  }
});
console.log(`${poses.length} frames in ${data.theatres.length} areas: ${bad.length ? `${bad.length} differ, ${pixelsOff} pixels` : 'all the same, pixel for pixel'}`);
for (const b of bad.slice(0, 15)) console.log(`  #${b.i} ${b.kind} area ${b.theatre}: ${b.off} pixels`);
console.log(`the wreck's explosion shows in ${booms} of them; ${poses.filter((p) => p.fight).length} are of fights`);
process.exitCode = bad.length || !booms ? 1 : 0;
