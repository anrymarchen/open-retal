'use strict';
// Compares what the C version reads from the game files with what the JavaScript reads, section by
// section (hashes). Run native\build.cmd first, then:   node native/tools/dump.js
// The dumps hold game data: they stay in build/.
const fs = require('fs'), path = require('path'), crypto = require('crypto');
const { execFileSync } = require('child_process');
const root = path.join(__dirname, '..', '..');
const R = require(path.join(root, 'tools/trial/retal'));
const { locate } = require(path.join(root, 'tools/trial/files'));
const { loadWorld, parseLibrary } = require(path.join(root, 'tools/trial/world'));
const { loadClassicData } = require(path.join(root, 'src/classic/load'));
const { buildMesh } = require(path.join(root, 'tools/trial/mesh'));

const dirs = { c: path.join(root, 'build/dump/c'), js: path.join(root, 'build/dump/js') };
for (const d of Object.values(dirs)) { fs.rmSync(d, { recursive: true, force: true }); fs.mkdirSync(d, { recursive: true }); }
const exeName = process.platform === 'win32' ? 'openretal_dump.exe' : 'openretal_dump';
execFileSync(path.join(root, 'build/native', exeName), [root, dirs.c], { stdio: 'inherit' });

let chunks = [], current = null;
const close = () => { if (current) fs.writeFileSync(path.join(dirs.js, `${current}.bin`), Buffer.concat(chunks)); chunks = []; };
const section = (name) => { close(); current = name; };
const bytes = (b) => chunks.push(Buffer.from(b));
const i32 = (v) => { const b = Buffer.alloc(4); b.writeInt32LE(v | 0); chunks.push(b); };
const f64 = (v) => { const b = Buffer.alloc(8); b.writeDoubleLE(v); chunks.push(b); };
const str = (s) => { i32(s.length); bytes(Buffer.from(s, 'latin1')); };
const sprite = (s) => { i32(s.w); i32(s.h); bytes(s.px); };

function rawModel(m) {
  i32(m.offset); i32(m.end); i32(m.entry); i32(m.verts.length);
  m.verts.forEach((v) => v.forEach(i32));
  i32(m.faces.length);
  for (const f of m.faces) { i32(f.c); i32(f.v.length); f.v.forEach(i32); i32(f.size || 0); }
  const ops = Object.keys(m.code).map(Number).sort((a, b) => a - b);
  i32(ops.length);
  for (const at of ops) {
    const o = m.code[at];
    i32(at); i32(o.next ?? -1); i32(o.also ?? -1); i32(o.branch ?? -1);
    (o.test || [-1, -1, -1]).forEach(i32);
    i32(o.face ? m.faces.indexOf(o.face) : -1);
  }
}
function rawLibrary(lib) {
  i32(lib.length);
  for (const o of lib) {
    o.size.forEach(i32); i32(o.code); i32(o.points); i32(o.strength); i32(o.wreck);
    for (const l of o.levels) { i32(l.distance); i32(l.model ? 1 : 0); if (l.model) rawModel(l.model); else i32(l.dot); }
  }
}

const found = locate(root);
const game = R.openGame(found.dir, found.files);
const data = loadClassicData(game);
const world = loadWorld(game);

section('directory');
for (const a of game.archives) { i32(a.entries.length); for (const e of a.entries) { i32(e.offset); i32(e.type); i32(e.packed); } }
game.archives.forEach((a, n) => a.entries.forEach((e, i) => {
  section(`res-${n}-${String(i).padStart(2, '0')}`);
  try { bytes(game.resource(n, i)); } catch { bytes('unreadable'); }
}));

const palette = (p) => p.forEach((c) => bytes(c));
section('palettes');
for (let n = 1; n <= 16; n++) palette(game.palettes.palette(n));
data.palettes.forEach(palette);
game.faceColours.forEach((c) => bytes(c));
section('font');
Object.keys(data.font).map((c) => c.charCodeAt(0)).sort((a, b) => a - b).forEach((c) => { i32(c); bytes(data.font[String.fromCharCode(c)]); });
section('names');
[...data.names.hud, ...data.names.panel].forEach(str);
section('texts');
['eject', 'infrared', 'radar', 'splash', 'closing', 'structure', 'outside', 'vector', 'forZone', 'outcome', 'ejected', 'altitude', 'ejecting', 'crashed', 'score', 'kills']
  .forEach((k) => str(data.text[k]));

section('library-scenery'); rawLibrary(world.scenery);
section('library-units'); rawLibrary(world.units);
section('library-player'); rawLibrary(parseLibrary(game.resource(1, 8)));
section('library-wrecks'); rawLibrary(parseLibrary(game.resource(1, 11)));
section('cloud-model'); rawModel(world.cloud);
section('theatres');
const group = (g) => { i32(g.length); for (const r of g) { i32(r.type); r.pos.forEach(i32); } };
for (const t of world.theatres) {
  group(t.scenery);
  i32(t.clouds.length); t.clouds.forEach((c) => c.forEach(i32));
  i32(t.missions.length); t.missions.forEach(group);
  i32(t.end);
}

function object(o) {
  i32(o.code); i32(o.points); i32(o.strength); i32(o.wreck); o.size.forEach(i32);
  for (const l of o.levels) {
    i32(l[0]); i32(l[1] === null ? 0 : 1);
    if (l[1] === null) { i32(l[2]); continue; }
    const m = data.models[l[1]];
    i32(m.verts.length); m.verts.forEach((v) => v.forEach(f64));
    i32(m.faces.length); for (const f of m.faces) { i32(f.c); i32(f.v.length); f.v.forEach(i32); }
  }
}
for (const name of ['scenery', 'units', 'wrecks', 'weapons', 'decoys']) { section(`objects-${name}`); i32(data[name].length); data[name].forEach(object); }
section('objects-single'); [data.cloud, data.plane, data.aircraft].forEach(object);
section('explosions');
data.explosions.forEach((size) => size.forEach(sprite));
section('pictures');
[data.cockpit, data.screens, data.eject].forEach(sprite);
data.maps.forEach((m) => { i32(m.px.length); bytes(m.px); });
[data.cornerLeft, data.cornerRight, data.hudBar, data.canopy, data.pilot].forEach(sprite);

const colours = Array.from({ length: 50 }, (_, i) => [i * 255, 0, 0]);
data.theatres.forEach((t, k) => {
  const all = [...t.scenery.map((r) => ({ o: data.scenery[r.type], pos: r.pos })), ...t.clouds.map((pos) => ({ o: data.cloud, pos }))];
  const records = [];
  all.forEach(({ o, pos }, i) => {
    const level = [...o.levels].reverse().find((l) => l[1] !== null);
    if (level) records.push({ type: level[1], pos, wreck: i % 3 === 0 });
  });
  const mesh = buildMesh({ theatres: [{ scenery: records, clouds: [], missions: [] }], scenery: data.models, colours: [colours] }, 0, -1);
  section(`mesh-${k}`);
  for (const l of ['ground', 'groundLines', 'groundPoints', 'solid', 'lines', 'points', 'shadows']) { i32(mesh[l].length); mesh[l].forEach(f64); }
  i32(mesh.runs.length);
  for (const r of mesh.runs) { i32(['tris', 'lines', 'points'].indexOf(r.kind)); i32(r.first); i32(r.count); }
});
close();

const hash = (file) => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
const names = fs.readdirSync(dirs.js).sort(), theirs = fs.readdirSync(dirs.c).sort();
const bad = names.filter((n) => !theirs.includes(n) || hash(path.join(dirs.js, n)) !== hash(path.join(dirs.c, n)));
for (const n of theirs) if (!names.includes(n)) bad.push(n);
const size = names.reduce((s, n) => s + fs.statSync(path.join(dirs.js, n)).size, 0);
console.log(`${names.length} sections, ${(size / 1e6).toFixed(1)} MB: ${bad.length ? `${bad.length} DIFFER: ${bad.slice(0, 20).join(', ')}` : 'all the same'}`);
process.exitCode = bad.length ? 1 : 0;
