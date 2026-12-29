'use strict';
// Compares the C fight with the JavaScript's: long flights with random keys over the quick mission
// and the areas' missions, flown with and without counted stores. Everything the picture and the
// cockpit take is compared after every step. Run native\build.cmd first, then:
//   node native/tools/combat.js
const path = require('path');
const { spawnSync } = require('child_process');
const { fight, fights, found, root } = require('./fight');

const num = (v) => (+v).toFixed(6).replace(/^-0\.000000$/, '0.000000');
const REASONS = [null, 'runway', 'bank', 'pitch', 'slow', 'gear', 'brake', 'overspeed', 'object'];
function dump(v, f) {
  const out = [];
  const line = (...a) => out.push(a.join(' '));
  const t = v.hud.target;
  line('c', v.clock, v.weapon, v.score, v.kills, v.damage, v.broken, v.fireLamps, +v.crashed, +v.threat, +v.hudDead);
  line('h', v.hud.sight, v.hud.count, t ? `${t.x} ${t.y} ${t.z}` : '-', +v.hud.ready, +v.hud.near, v.cannon, v.chaff, v.flare, v.range, +v.arm);
  line('m', v.message || '');
  for (const r of v.rounds) line('R', r.x, r.y, r.z);
  for (const m of v.missiles) line('M', m.x, m.y, m.z, m.heading, m.pitch, m.weapon, m.target ?? -1);
  for (const m of v.incoming) line('I', m.x, m.y, m.z, m.heading, m.pitch);
  for (const a of v.aircraft) line('A', a.x, a.y, a.z, a.heading, a.pitch, a.bank, a.hp);
  for (const d of v.decoys) line('D', d.x, d.y, d.z, +(d.kind === 'flare'));
  for (const e of v.explosions) line('E', e.x, e.y, e.z, e.kind, e.expiry);
  for (const i of Object.keys(v.scenery).map(Number).sort((a, b) => a - b)) {
    const s = v.scenery[i];
    line('S', i, s.shape, +!!s.removed, s.hp, s.y === undefined ? '-' : s.y);
  }
  for (const i of Object.keys(v.moved).map(Number).sort((a, b) => a - b)) line('V', i, num(v.moved[i].x), num(v.moved[i].z), v.moved[i].shape ?? -1);
  line('G', v.aircraft.length + v.ground.length);
  for (const g of v.ground) line('g', g.x, g.y, g.z);
  line('F', f.x, f.z, f.alt, f.speed, f.heading, f.pitch, f.bank, f.fuel, f.engine, f.ending, Math.max(0, REASONS.indexOf(f.reason ?? null)));
  return out;
}

const exeName = process.platform === 'win32' ? 'openretal_combat.exe' : 'openretal_combat';
let lines = 0, frames = 0, done = 0, failed = false;
const seen = { kills: 0, missiles: 0, incoming: 0, damaged: 0, crashed: 0, vehicles: 0, wrecks: 0 };

for (const { theatre, group, counted, from } of fights()) {
  const want = [];
  let damaged = false, last = null;
  const input = fight(theatre, group, counted, from, 2500, ({ flight, view: v }) => {
    want.push(...dump(v, flight));
    frames++;
    seen.missiles += v.missiles.length ? 1 : 0;
    seen.incoming += v.incoming.length ? 1 : 0;
    seen.vehicles += Object.keys(v.moved).length ? 1 : 0;
    if (v.damage) damaged = true;
    if (flight.ending && v.crashed) seen.crashed++;
    last = v;
  });
  seen.kills += last.kills;
  seen.wrecks += Object.keys(last.scenery).length;
  if (damaged) seen.damaged++;
  done++;
  lines += want.length;

  const run = spawnSync(path.join(root, 'build/native', exeName), [root], { input, encoding: 'utf8', maxBuffer: 1 << 29 });
  if (run.status !== 0) throw new Error(run.stderr || `openretal_combat failed (${run.status})`);
  const got = run.stdout.replace(/\r/g, '').split('\n');
  got.pop();
  for (let i = 0; i < Math.max(got.length, want.length) && !failed; i++) {
    if (got[i] === want[i]) continue;
    let step = 0;
    for (let k = 0; k <= i && k < want.length; k++) if (want[k].startsWith('c ')) step++;
    console.log(`DIFFERS: area ${theatre + 1}, mission ${group}, counted ${counted}, step ${step}\n js: ${want[i]}\n  c: ${got[i]}`);
    failed = true;
  }
  if (failed) break;
}
console.log(`${done} fights, ${frames} steps, ${lines} lines compared${failed ? '' : ': all the same as the JavaScript'}`);
console.log(`reached: ${seen.kills} aircraft shot down, ${seen.wrecks} objects changed, ${seen.missiles} steps with own missiles, ${seen.incoming} with incoming ones, `
  + `${seen.vehicles} with vehicles driving, ${seen.damaged} fights with damage, ${seen.crashed} crashes into objects`);
process.exitCode = failed ? 1 : 0;
