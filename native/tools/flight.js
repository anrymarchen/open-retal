'use strict';
// Compares the C flight model with the JavaScript: the recorded flights (emulator/capture/flights,
// replayed as emulator/check-flight.js does) and long flights with random keys. Every state is
// compared. Run native\build.cmd first, then:   node native/tools/flight.js
const fs = require('fs'), path = require('path');
const { spawnSync } = require('child_process');
const root = path.join(__dirname, '..', '..');
const Flight = require(path.join(root, 'src/flight/core'));
const { locate } = require(path.join(root, 'tools/trial/files'));

const flights = path.join(root, 'emulator/capture/flights'), copy = path.join(root, 'emulator/game/RETAL/X.EXE');
const recorded = fs.existsSync(flights) && fs.existsSync(copy);
const exe = recorded ? copy : locate(root).files['X.EXE']; // the recordings were made with the emulator's copy
const tables = Flight.loadTables(fs.readFileSync(exe));

const FIELDS = ['theatre', 'speed', 'speedFrac', 'bank', 'pitch', 'heading', 'g', 'alt', 'altFrac', 'x', 'xLo', 'xExt', 'z', 'zLo', 'zExt',
  'rollCmd', 'pitchCmd', 'rollTarget', 'pitchTarget', 'rollSlew', 'pitchSlew', 'throttle', 'fuel', 'fuelLo', 'ceiling',
  'devices', 'modes', 'auto', 'pilot', 'autoSpeed', 'options', 'engine', 'state', 'flags', 'tick', 'turnCarry', 'groundBank',
  'ending', 'reason'];
const REASONS = [null, 'runway', 'bank', 'pitch', 'slow', 'gear', 'brake', 'overspeed'];
const line = (s) => `${FIELDS.map((k) => (k === 'reason' ? Math.max(0, REASONS.indexOf(s[k] ?? null)) : s[k] ?? 0)).join(' ')} \n`;

let input = '', expected = '', count = 0;
if (recorded) {
  const check = require(path.join(root, 'emulator/check-flight.js'));
  const COLUMNS = 'speed speedFrac bank pitch heading g alt altFrac xLo x zLo z xExt rollCmd pitchCmd throttle fuelLo fuel ceiling dt frame tick devices modes auto rollTarget pitchTarget rollSlew pitchSlew shift engine options autoSpeed pilot state ending flags keys zExt'.split(' ');
  for (const file of fs.readdirSync(flights).filter((f) => f.endsWith('.json'))) {
    const f = check.load(file.slice(0, -5));
    input += `r ${f.length}\n` + f.map((r) => COLUMNS.map((k) => r[k]).join(' ')).join('\n') + '\n';
    // The same fields the C program fills from a recording.
    const state = (r) => ({ ...r, theatre: 0, turnCarry: 0, groundBank: 0, reason: null });
    let free = state(f[0]), i = 1, bad = 0;
    for (; i < f.length && check.consecutive(f[i - 1], f[i]); i++) {
      const p = { ...state(f[i - 1]), ...check.outside(f[i]) }, early = check.isEarly(p, f[i]);
      const one = check.step(p, f[i], early);
      free = check.step({ ...free, keys: f[i - 1].keys, shift: f[i - 1].shift, options: f[i - 1].options, ...check.outside(f[i]) }, f[i], early);
      expected += line(one) + line(free);
      bad += (check.wrong(one, f[i]) !== 0) + (check.wrong(free, f[i]) !== 0);
      count += 2;
    }
    expected += `run ${f.length} steps ${i - 1} differ ${bad}\n`;
  }
}

let seed = 0;
const dice = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 16) % n; };
const SWITCHES = [null, 'gear', 'flaps', 'brake', 'full', 'level', 'autopilot'];
function random(from, frames, turnRate, runway, theatre) {
  input += `x ${from} ${frames} ${turnRate} ${runway} ${theatre}\n`;
  seed = from;
  const core = Flight.createCore(tables, { turnRate: turnRate || undefined });
  let s = core.start(runway ? 'runway' : 'air', theatre), held = {}, ticks = 2, restarts = 0;
  for (let i = 0; i < frames; i++) {
    if (dice(40) === 0) { const k = dice(32); held = { left: !!(k & 1), right: !!(k & 2), up: !!(k & 4), down: !!(k & 8), shift: !!(k & 16) }; }
    if (dice(100) === 0) ticks = 1 + dice(6);
    const events = [];
    if (dice(60) === 0) { const k = dice(10); events.push(k < 4 ? [5, 20, -5, -20][k] : SWITCHES[k - 3]); }
    s = core.advance(s, { ...held, events }, ticks);
    expected += line(s);
    count++;
    if (s.ending) s = core.start(restarts++ % 2 === 0 ? 'runway' : 'air', theatre);
  }
  const p = Flight.pose(s);
  expected += `pose ${[p.x, p.z, p.altitude, p.heading, p.pitch, p.bank].join(' ')}\n`;
}
let from = 1;
for (const turnRate of [0, 12, 20, 40]) for (const runway of [0, 1]) for (let theatre = 0; theatre < 4; theatre++) random(from++ * 7919, 4000, turnRate, runway, theatre);

const exeName = process.platform === 'win32' ? 'openretal_flight.exe' : 'openretal_flight';
const run = spawnSync(path.join(root, 'build/native', exeName), [exe], { input, encoding: 'utf8', maxBuffer: 1 << 28 });
if (run.status !== 0) throw new Error(run.stderr || 'openretal_flight failed');
// %.17g and JavaScript write the same number differently: compare the pose as numbers.
const same = (a, b) => a === b || (a.startsWith('pose') && b.startsWith('pose') && a.split(' ').slice(1).every((v, i) => Object.is(Number(v) + 0, Number(b.split(' ')[i + 1]) + 0)));
const got = run.stdout.replace(/\r/g, '').split('\n'), want = expected.split('\n');
let first = -1;
for (let i = 0; i < Math.max(got.length, want.length) && first < 0; i++) if (!same(want[i] ?? '', got[i] ?? '')) first = i;
if (recorded) {
  const runs = want.filter((l) => l.startsWith('run '));
  console.log(`${runs.length} recordings, ${runs.reduce((s, l) => s + +l.split(' ')[3], 0)} steps; differing from the recording: ${runs.reduce((s, l) => s + +l.split(' ')[5], 0)}`);
} else console.log('no recordings here: only random flights');
console.log(first < 0 ? `${count} states compared: all the same as the JavaScript`
  : `DIFFERS at line ${first}\n js: ${want[first]}\n  c: ${got[first]}\n fields: ${FIELDS.join(' ')}`);
process.exitCode = first < 0 ? 0 : 1;
