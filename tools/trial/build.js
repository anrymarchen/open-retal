'use strict';
// node tools/trial/build.js  ->  build/trial/
const fs = require('fs');
const path = require('path');
const R = require('./retal');
const { openPlayerGame, loadOverrides } = require('./files');
const { renderModel } = require('./view');
const { encodePng } = require('./png');

const root = path.join(__dirname, '..', '..');
const out = path.join(root, 'build', 'trial');
let player;
try {
  player = openPlayerGame(root);
} catch (error) {
  console.error(error.message);
  process.exit(1);
}
const game = player.game;
const override = loadOverrides(root);
const notes = [...player.notes, ...override.notes];
console.log(`game files from ${path.basename(player.dir)}/`);
for (const { file } of Object.values(override.gfx)) console.log(`using ${file}`);
for (const note of notes) console.warn(note);
fs.mkdirSync(out, { recursive: true });
const write = (name, data) => fs.writeFileSync(path.join(out, name), data);

// Indexed pixels -> PNG, each pixel sx wide and sy high.
function picture(px, w, h, palette, sx, sy) {
  const rgba = new Uint8Array(w * sx * h * sy * 4);
  for (let y = 0; y < h * sy; y++) {
    for (let x = 0; x < w * sx; x++) {
      rgba.set([...palette[px[Math.floor(y / sy) * w + Math.floor(x / sx)]], 255], 4 * (y * w * sx + x));
    }
  }
  return encodePng(w * sx, h * sy, rgba);
}
const flight = game.palettes.flight(0);
const title = R.decodePlanar(game.resource(0, 1), 320, 200);
const sheet = R.decodePlanar(game.resource(0, 8), 320, 276);   // top 88 rows: instrument panel
const pictures = [
  { id: 'title', name: 'Title picture', w: 320, h: 200, px: title, palette: game.palettes.palette(3) },
  { id: 'cockpit', name: 'Cockpit: instrument panel', w: 320, h: 88, px: sheet.subarray(0, 320 * 88), palette: flight },
  { id: 'cockpit-sheet', name: 'Whole cockpit image set (RETAL.00 #8)', w: 320, h: 276, px: sheet, palette: flight },
];
for (const p of pictures) write(`${p.id}.png`, picture(p.px, p.w, p.h, p.palette, 4, 5));

// A face colour is a dither of two palette entries; show their average.
// Values above 15 (entries 32, 33: shadow faces) are reduced to 4 bits.
const colours = game.faceColours.map(([a, b]) => [0, 1, 2].map((k) => (flight[a & 15][k] + flight[b & 15][k]) >> 1)).concat(flight); // then the palette itself, for lines
// The two 112-vertex models of the player library are the flyable aircraft at
// full detail. Which is which is judged by the shape.
const library = R.scanModels(game.resource(1, 8));
const full = library.filter((m) => m.verts.length === 112);
if (full.length !== 2) throw new Error(`expected 2 detailed player models, found ${full.length}`);
const aircraft = [{ name: 'Forward-swept wing', model: full[1] }, { name: 'Delta wing', model: full[0] }];
const views = { front: [2.4, -0.45], top: [0, -Math.PI / 2] };
for (const [name, [yaw, pitch]] of Object.entries(views)) {
  const rgba = new Uint8ClampedArray(800 * 600 * 4);
  renderModel(aircraft[0].model, colours, yaw, pitch, 800, 600, rgba);
  write(`aircraft-${name}.png`, encodePng(800, 600, rgba));
}

// (archive, index) -> what it is. "?" = taken from third-party notes or
// guessed from the size, not looked at here.
const WHAT = [
  ['publisher logo ?', 'title screen', 'credits screen ?', 'credit titles ?', 'Cheyenne Mountain screen ?', 'Tactical Air Command screen ?',
    'enrolment screen ?', 'cloud backdrop ?', 'cockpit set', 'MFD overlays ?', 'F-22 overlay ?', 'sprites ?', 'cockpit labels, fonts ?',
    'canopy, sights, weapons ?', 'pilot, explosions ?', 'code overlay ?'],
  ['theatre map Arizona ?', 'theatre map Pacific ?', 'theatre map Middle East ?', 'theatre map Europe ?', 'briefing screen Arizona ?',
    'briefing screen Pacific ?', 'briefing screen Middle East ?', 'briefing screen Europe ?', 'player models library', 'scenery models ?',
    'unit models ?', 'destroyed scenery models ?', 'object placement Arizona ?', 'object placement Pacific ?',
    'object placement Middle East ?', 'object placement Europe ?', 'ending: USA defeated ?', 'ending: peace ?', 'ending: Russia defeated ?'],
];
const inventory = game.archives.flatMap((a, n) => a.entries.map((e, i) => ({
  archive: a.name, index: i, type: e.type, packed: e.packed, unpacked: game.resource(n, i).length,
  what: (WHAT[n] && WHAT[n][i]) || 'unknown',
})));
write('inventory.json', JSON.stringify(inventory, null, 1));

const json = JSON.stringify({
  colours,
  aircraft: aircraft.map(({ name, model }) => ({ name, entry: model.entry, verts: model.verts, code: model.code })),
});
const figures = pictures.map((p) => `<h2>${p.name}</h2>
<img class="pixels" data-w="${p.w}" data-h="${p.h}" alt="${p.name}" src="data:image/png;base64,${picture(p.px, p.w, p.h, p.palette, 1, 1).toString('base64')}">`);
const script = fs.readFileSync(path.join(__dirname, 'view.js'), 'utf8');
const page = fs.readFileSync(path.join(__dirname, 'page.html'), 'utf8')
  .replace('<!--PICTURES-->', () => figures.join('\n'))
  .replace('/*RENDERER*/', () => script)
  .replace('/*DATA*/null', () => json);
write('index.html', page);
console.log(`wrote ${out}: ${inventory.length} resources, ${library.length} player library models`);

// ---- world.html: the four theatres ----------------------------------------
const { loadWorld } = require('./world');
const { solidModel } = require('./view');
const world = loadWorld(game);
const slim = (model) => solidModel(model, game.faceColours);
// A face colour is a dither of two entries of the theatre's flight palette.
const theatreColours = world.theatres.map((_, t) => {
  const p = game.palettes.flight(t);
  return game.faceColours.map(([a, b]) => [0, 1, 2].map((k) => (p[a & 15][k] + p[b & 15][k]) >> 1)).concat(p);
});
const worldData = JSON.stringify({
  colours: theatreColours,
  // Face colour numbers. Ground: the entry that uses palette slot 11, which
  // differs per theatre (sand, sea blue, sand, green). Sky: slot 13, confirmed in the original.
  groundColour: game.faceColours.findIndex(([a, b]) => a === 11 && b === 11),
  skyColour: game.faceColours.findIndex(([a, b]) => a === 13 && b === 13),
  scenery: world.scenery.map((o) => slim(o.model)),
  units: world.units.map((o) => slim(o.model)),
  cloud: slim(world.cloud),
  theatres: world.theatres.map(({ name, scenery, clouds, missions }) => ({ name, scenery, clouds, missions })),
});
write('world.html', fs.readFileSync(path.join(__dirname, 'world-page.html'), 'utf8')
  .replace('/*MESH*/', () => fs.readFileSync(path.join(__dirname, 'mesh.js'), 'utf8'))
  .replace('/*DATA*/null', () => worldData));
console.log(`world.html: ${world.theatres.map((t) => `${t.name} ${t.scenery.length}+${t.clouds.length} clouds`).join(', ')}`);

// The classic 320x200 picture: the renderer's modules and the data in one page.
const { loadClassicData, toJson } = require('../../src/classic/load');
const modules = [path.join(__dirname, 'mesh.js'),
  ...['draw', 'replaced', 'range', 'world', 'hud', 'panel', 'eject', 'frame', 'outcome', 'mission'].map((n) => path.join(root, 'src', 'classic', `${n}.js`)),
  ...['scene', 'overlay', 'looks', 'wall', 'soft', 'renderer'].map((n) => path.join(root, 'src', 'highres', `${n}.js`)),
  ...['rules', 'threat', 'routes', 'core'].map((n) => path.join(root, 'src', 'combat', `${n}.js`)),
  ...['campaign', 'menu'].map((n) => path.join(root, 'src', 'menu', `${n}.js`)),
  path.join(root, 'src', 'flight', 'core.js')];
// The flight tables come from the player's X.EXE, like the art.
const { loadTables } = require('../../src/flight/core');
const flightTables = loadTables(player.exe);
const flightPage = fs.readFileSync(path.join(__dirname, 'classic-page.html'), 'utf8')
  .replace('/*CODE*/', () => modules.map((f) => fs.readFileSync(f, 'utf8')).join('\n'))
  .replace('/*DATA*/null', () => toJson({ ...loadClassicData(game), flight: flightTables }))
  .replace('/*OVERRIDE*/null', () => JSON.stringify({ gfx: override.gfx, notes }).replace(/</g, '\\u003c'));
// classic.html is the test page with its toolbar; game.html is the same with the start menu.
const { loadMenu } = require('../../src/menu/load');
const { encode, ...menu } = loadMenu(game);
const forPage = (value) => JSON.stringify(value, (k, v) => (k === 'px' ? encode(v) : v)).replace(/</g, '\\u003c');
write('classic.html', flightPage);
write('game.html', flightPage.replace('/*MENU*/null', () => forPage(menu)));
console.log('classic.html');
console.log('game.html (start menu)');
