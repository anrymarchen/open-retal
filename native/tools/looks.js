'use strict';
// Compares the C version's enhanced pictures with the JavaScript's at the Git tag looks-reference.
// Everything it writes is in build/looks/ (it holds game art: never commit it). After
// native\build.cmd:
//   node native/tools/looks.js streams   the vertex lists the graphics card gets, number for number
//   node native/tools/looks.js c         draws the C pictures
//   node native/tools/looks.js serve     then open http://localhost:8129 to draw the JavaScript's
//   node native/tools/looks.js compare   the differences, per picture, and side-by-side images
const fs = require('fs'), path = require('path'), http = require('http'), zlib = require('zlib');
const { execFileSync } = require('child_process');
const root = path.join(__dirname, '..', '..');
const { snapshots } = require('./fight');
const out = path.join(root, 'build/looks'), ref = path.join(out, 'ref');
const PORT = 8129, TAG = 'looks-reference';
const SX = 3, SY = 3, W = 320 * SX, H = 200 * SY; // the picture as on a window of 960x600
const dir = (name) => { const d = path.join(out, name); fs.mkdirSync(d, { recursive: true }); return d; };

function reference() {
  if (!fs.existsSync(path.join(ref, 'src'))) {
    fs.mkdirSync(ref, { recursive: true });
    // Without its tests: node --test would find them here.
    execFileSync('git', ['archive', '-o', path.join(out, 'ref.tar'), TAG, '--', 'src', 'tools', ':(exclude,glob)**/*.test.js'], { cwd: root });
    execFileSync('tar', ['-xf', '../ref.tar'], { cwd: ref });
  }
  const load = (file) => require(path.join(ref, file));
  const R = load('tools/trial/retal'), { locate } = load('tools/trial/files');
  const { loadClassicData, toJson } = load('src/classic/load');
  const found = locate(root);
  const data = loadClassicData(R.openGame(found.dir, found.files));
  return { load, data, toJson };
}

// ---- the poses ---------------------------------------------------------------
function poses({ load, data }) {
  const Flight = load('src/flight/core');
  const { locate } = load('tools/trial/files');
  const core = Flight.createCore(Flight.loadTables(fs.readFileSync(locate(root).files['X.EXE'])));
  const { settings } = load('src/menu/menu');
  const base = { speed: 420, g: 1.2, throttle: 0.7, fuel: 0.6, fuelLeft: 5000, lamps: 0, wind: { west: 0, south: 0 }, ejected: false, ejectArmed: false,
    abandoned: null, clock: 0, wreck: null };
  // Objects are in file positions; the eye is in game positions, half a map on.
  const placed = (v) => ((v + 65536) % 65536) - 32768;
  const facing = (fileX, fileZ, away, heading, altitude, pitch, bank = 0) => {
    const a = heading * Math.PI / 180, x = placed(fileX), z = placed(fileZ);
    return { x: x - away * Math.sin(a), z: z - away * Math.cos(a), altitude, heading, pitch, bank };
  };
  const scenes = data.theatres.map((t, theatre) => {
    const model = (r) => data.models[data.scenery[r.type].levels.filter((l) => l[1] !== null).pop()?.[1]];
    const height = (r) => Math.max(0, ...(model(r)?.verts || []).map((v) => -(v[1] + r.pos[1])));
    const buildings = t.scenery.filter((r) => height(r) > 40 && height(r) < 800);
    const close = (a, b) => Math.hypot(a.pos[0] - b.pos[0], a.pos[2] - b.pos[2]) < 1500;
    const town = buildings.reduce((best, r) => { const n = buildings.filter((b) => close(r, b)).length; return n > best.n ? { r, n } : best; }, { r: t.scenery[0], n: 0 }).r;
    // The largest water-coloured surface lying on the ground.
    const blue = (c) => { const p = data.palettes[theatre], [a, b] = data.faceColours[c] || [0, 0]; const [r, g, u] = [0, 1, 2].map((k) => (p[a & 15][k] + p[b & 15][k]) / 2); return u > r * 1.25 && u > g * 1.05; };
    let water = { x: town.pos[0] + 9000, z: town.pos[2] + 9000, size: 0 };
    for (const r of t.scenery) for (const f of model(r)?.faces || []) {
      if (f.v.length < 3 || !blue(f.c)) continue;
      const pts = f.v.map((i) => model(r).verts[i]);
      if (pts.some((v) => Math.abs(v[1] + r.pos[1]) > 2)) continue;
      const xs = pts.map((v) => v[0] + r.pos[0]), zs = pts.map((v) => v[2] + r.pos[2]);
      const size = (Math.max(...xs) - Math.min(...xs)) * (Math.max(...zs) - Math.min(...zs));
      if (size > water.size) water = { x: xs.reduce((a, b) => a + b) / xs.length, z: zs.reduce((a, b) => a + b) / zs.length, size };
    }
    const cloud = t.clouds[0] || [0, -3000, 0];
    const start = Flight.pose(core.start('runway', theatre));
    const list = {
      runway: { x: start.x, z: start.z, altitude: start.altitude, heading: start.heading, pitch: start.pitch, bank: start.bank, lamps: 2 | 4 | 64 }, // strained gear, broken flaps
      buildings: facing(town.pos[0], town.pos[2], 1500, 35, 220, -7),
      water: { ...facing(water.x, water.z, 900, 200, 90, -6), wind: { west: 130 * 41, south: 177 * 41 } },
      high: facing(town.pos[0], town.pos[2], 6000, 300, 7000, -28),
      banked: facing(town.pos[0], town.pos[2], 2500, 120, 1100, -16, 62),
      cloud: facing(cloud[0], cloud[2], 2600, 10, -cloud[1] - 150, 3),
      edge: { x: 31000, z: placed(town.pos[2]), altitude: 900, heading: 80, pitch: -4, bank: 0 },
      outside: { x: 36500, z: 2000, altitude: 1500, heading: 265, pitch: -7, bank: 8 },
      ejected: { ...facing(town.pos[0], town.pos[2], 800, 15, 600, 0), ejected: true, clock: 1000,
        abandoned: { x: town.pos[0] + 32768 + 150, z: town.pos[2] + 32768 + 100, altitude: 330, heading: 70, pitch: -30, bank: 40 } },
      // Just landing: the pilot's and canopy's shadow shapes are then at ground height.
      landed: { ...facing(town.pos[0], town.pos[2], 800, 15, 0, 0), ejected: true, clock: 1000 },
      wreck: { ...facing(town.pos[0], town.pos[2], 900, 0, 450, 0), ejected: true, clock: 1000,
        wreck: { x: town.pos[0] + 32768, z: town.pos[2] + 32768, clock: 930 } },
    };
    return Object.entries(list).map(([name, p]) => ({ ...base, ...p, name, theatre }));
  });

  const list = [];
  const add = (scene, picture, changed = {}) => {
    const look = picture === 'original' ? undefined : picture;
    const own = picture === 'original' ? { resolution: 'full', ...changed } : changed;
    const s = settings({ advanced: { [picture]: own } }, picture);
    const label = Object.entries(changed).map(([k, v]) => `${k}=${v}`).join(' ');
    list.push({ ...scene, picture, look, set: s, label, unlimited: s.distance === 'unlimited', time: 12.5 });
  };
  const PICTURES = ['original', 'clear', 'evening', 'rich', 'rich2'];
  // Fights, from the cockpit, from low down and from the ground: two poses of each kind.
  const fights = [], kinds = {};
  snapshots(dir('fights'), 9, 2000, ({ theatre, group, script, step, view, eye }) => {
    if ((kinds[eye.kind] = (kinds[eye.kind] || 0) + 1) > 2) return;
    const { kind, ...at } = eye;
    fights.push({ ...base, ...at, name: `fight, ${kind}`, theatre, clock: view.clock, fight: { group, step, script, view } });
  });
  for (const picture of PICTURES) for (const area of scenes) for (const scene of area) add(scene, picture);
  // Each advanced setting the other way round.
  const tried = [scenes[1][1], scenes[2][2], scenes[3][5], scenes[0][3]];
  for (const picture of PICTURES) for (const scene of tried) {
    const s = settings({ advanced: {} }, picture);
    add(scene, picture, { distance: s.distance === 'unlimited' ? 'original' : 'unlimited' });
    if (picture === 'original') { add(scene, picture, { resolution: 'original' }); continue; }
    add(scene, picture, { resolution: 'original' });
    for (const key of ['shadows', 'shallows', 'ground', 'clouds']) add(scene, picture, { [key]: !s[key] });
  }
  // Each in the original's colours and in one look, the enemy wholly seen and half faded out.
  fights.forEach((scene, i) => {
    for (const picture of ['original', PICTURES[1 + (i % 4)]]) for (const enemyShade of [1, 0.4]) add({ ...scene, enemyShade }, picture, {});
  });
  return list;
}

const LOOK_NUMBERS = { clear: 0, evening: 1, rich: 2, rich2: 3 };
const line = (p) => [p.theatre, p.x, p.z, p.altitude, p.heading, p.pitch, p.bank, p.speed, p.g, p.throttle, p.fuel, p.fuelLeft, p.lamps, p.wind.west, p.wind.south,
  +p.unlimited, +p.ejected, +p.ejectArmed, +!!p.abandoned, ...(p.abandoned ? ['x', 'z', 'altitude', 'heading', 'pitch', 'bank'].map((k) => p.abandoned[k]) : []),
  p.clock, ...(p.wreck ? [1, p.wreck.x, p.wreck.z, p.wreck.clock] : [0, 0, 0, 0]),
  p.look ? LOOK_NUMBERS[p.look] : -1, +(p.set.resolution === 'full'), +p.set.shadows, +p.set.shallows, +p.set.ground, +p.set.clouds, p.time, SX, SY, 1 - (p.enemyShade ?? 1), ...(p.fight ? [1, p.fight.step, p.fight.script] : [0])].join(' ');

// The state the picture is drawn from, as the page's draw() puts it together. Runs in the browser too.
function stateOf(p) {
  const view = { theatre: p.theatre, x: p.x, z: p.z, altitude: p.altitude, heading: p.heading, pitch: p.pitch, bank: p.bank, speed: p.speed, g: p.g,
    throttle: p.throttle, fuel: p.fuel, fuelLeft: p.fuelLeft, clock: p.clock, wind: p.wind, threat: !!(p.lamps & 32),
    lamps: { stall: !!(p.lamps & 1), gear: p.lamps & 2 ? (p.lamps & 64 ? 6 : p.lamps & 128 ? 7 : 2) : 0, flaps: p.lamps & 4 ? (p.lamps & 128 ? 6 : p.lamps & 64 ? 7 : 2) : 0, brakes: !!(p.lamps & 8), auto: !!(p.lamps & 16) } };
  const down = p.ejected ? { ejected: true, pitch: 0, bank: 0, abandoned: p.abandoned } : { ejectArmed: p.ejectArmed, own: true };
  const age = p.wreck ? p.clock - p.wreck.clock : 250;
  const explosions = age < 250 ? [{ x: p.wreck.x * 65536, y: 0, z: p.wreck.z * 65536, kind: 0, expiry: p.clock + 63 - (age % 64) }] : [];
  const combat = p.fight ? p.fight.view : { scenery: [], rounds: [], missiles: [], decoys: [], aircraft: [], incoming: [], hud: {}, clock: p.clock, explosions };
  const fade = p.enemyShade === undefined ? {} : { enemyShade: p.enemyShade };
  return { shown: { ...view, ...down, ...(p.fight ? { combat } : {}) }, seen: { ...view, ...down, ...fade, combat } };
}

function runC(list, folder, ...args) {
  fs.writeFileSync(path.join(out, 'poses.txt'), list.map(line).join('\n') + '\n');
  const exe = path.join(root, 'build/native', process.platform === 'win32' ? 'openretal_looks.exe' : 'openretal_looks');
  process.stdout.write(execFileSync(exe, [root, path.join(out, 'poses.txt'), folder, ...args]));
}

// ---- the vertex lists, number for number -------------------------------------
function streams() {
  const r = reference(), list = poses(r), folder = dir('streams');
  runC(list, folder, '--streams');
  const { buildScene, createStream } = r.load('src/highres/scene');
  const { viewRows } = r.load('src/classic/world');
  const { LOOKS, CLUTTER_REACH, sunDirection } = r.load('src/highres/looks');
  const stream = createStream();
  const { missionData } = r.load('src/classic/mission');
  let bad = 0, worst = 0, faded = 0;
  list.forEach((p, i) => {
    const look = p.look && LOOKS[p.look];
    let { seen } = stateOf(p);
    if (look) seen = { ...seen, ownShadows: true };
    if (look && look.shadow) { const [e, u, n] = sunDirection(look.sun); seen.sunFall = [-e / u, -n / u]; }
    viewRows(p.ejected ? 200 : 112);
    const world = p.fight ? missionData(r.data, p.theatre, p.fight.group) : r.data;
    const c = fs.readFileSync(path.join(folder, `${i}.f32`));
    let from = 0;
    const why = [];
    // One vertex list, and one more of the enemy alone while it fades.
    const list1 = (state, options, label) => {
      const s = buildScene(world, state, options, stream);
      const ranges = [s.clutter[1], s.flat[1], s.solid[0], s.solid[1], s.casters[1], s.airCasters[1], s.groundCasters[0], s.groundCasters[1], s.bursts[1], s.shadows[1], s.clouds[1]];
      const theirs = ranges.map((_, k) => c.readInt32LE(from + 4 * k)), count = c.readInt32LE(from + 44), numbers = c.readInt32LE(from + 48);
      from += 52;
      const puffs = new Float64Array(Uint8Array.from(c.subarray(from, from + 32 * count)).buffer);
      from += 32 * count;
      const mine = new Float32Array(Uint8Array.from(c.subarray(from, from + 4 * numbers)).buffer);
      from += 4 * numbers;
      if (ranges.join() !== theirs.join()) why.push(`${label}ranges ${ranges} / ${theirs}`);
      if (s.puffs.flat().join() !== [...puffs].join()) why.push(`${label}clouds`);
      if (mine.length !== stream.length) why.push(`${label}${stream.length} / ${mine.length} numbers`);
      else {
        let off = 0;
        for (let k = 0; k < mine.length; k++) if (mine[k] !== stream.data[k]) { off++; worst = Math.max(worst, Math.abs(mine[k] - stream.data[k])); }
        if (off) why.push(`${label}${off} numbers differ`);
      }
    };
    const width = p.set.resolution === 'full' ? 320 * SX : 320, options = { unlimited: p.unlimited };
    list1(seen, { ...options, ...(look ? { clutterReach: CLUTTER_REACH, linePixel: 320 / width } : {}) }, '');
    if (seen.enemyShade > 0 && seen.enemyShade < 1) { list1({ ...seen, ghosts: true }, { ...options, linePixel: 320 / width }, 'fading: '); faded++; }
    if (from !== c.length) why.push('more in the C file');
    if (why.length && ++bad <= 12) console.log(`#${i} ${p.picture} ${p.name} area ${p.theatre} ${p.label}: ${why.join('; ')}`);
  });
  console.log(`${list.length} vertex lists (${list.filter((p) => p.fight).length} of fights, ${faded} with the enemy fading): ${bad ? `${bad} differ, by at most ${worst}` : 'all the same'}`);
  process.exitCode = bad ? 1 : 0;
}

// ---- the JavaScript's pictures, drawn in the browser ---------------------------
function page(r) {
  const modules = ['tools/trial/mesh', ...['draw', 'replaced', 'range', 'mission', 'world', 'hud', 'panel', 'eject', 'frame'].map((n) => `src/classic/${n}`),
    ...['scene', 'overlay', 'looks', 'wall', 'soft', 'renderer'].map((n) => `src/highres/${n}`)];
  const code = modules.map((m) => fs.readFileSync(path.join(ref, `${m}.js`), 'utf8')).join('\n');
  return `<!DOCTYPE html><meta charset="utf-8"><title>Reference pictures</title><p id="say">drawing</p>
<script>
${code}
</script><script>
const SX = ${SX}, SY = ${SY};
const data = ${r.toJson(r.data)};
function unpack(o) { for (const k in o) { if (k === 'px' && typeof o[k] === 'string') o[k] = Uint8Array.from(atob(o[k]), (c) => c.charCodeAt(0)); else if (o[k] && typeof o[k] === 'object') unpack(o[k]); } }
unpack(data);
const list = ${JSON.stringify(poses(r))};
${stateOf}
const say = (t) => { document.getElementById('say').textContent = t; };
const post = (url, body) => fetch(url, { method: 'POST', body });
(async () => {
  const world = document.createElement('canvas'), overlay = document.createElement('canvas'), picture = document.createElement('canvas');
  overlay.width = 320; overlay.height = 200; picture.width = ${W}; picture.height = ${H};
  const gl = createContext(world), renderer = createRenderer(gl), over = overlay.getContext('2d'), image = over.createImageData(320, 200);
  const whole = picture.getContext('2d', { willReadFrequently: true }), pixels = new Uint8Array(64000);
  const info = gl.getExtension('WEBGL_debug_renderer_info');
  await post('/info', JSON.stringify({ card: gl.getParameter(info ? info.UNMASKED_RENDERER_WEBGL : gl.RENDERER), samples: gl.getParameter(gl.SAMPLES), browser: navigator.userAgent }));
  const model = data.models[data.cloud.levels.filter((l) => l[1] !== null).pop()[1]];
  const outline = Soft.outline(model, document).canvas;
  await post('/outline', outline.getContext('2d').getImageData(0, 0, 256, 256).data);
  for (let i = 0; i < list.length; i++) {
    const p = list[i], rows = p.ejected ? 200 : 112, full = p.set.resolution === 'full';
    const drawn = p.fight ? missionData(data, p.theatre, p.fight.group) : data;
    const { shown, seen } = stateOf(p);
    viewRows(rows);
    world.width = full ? 320 * SX : 320; world.height = full ? rows * SY : rows;
    if (!p.look && !full) { // the game's own 320x200 drawing
      const frame = renderFrame(drawn, p.ejected || p.fight ? seen : shown, { unlimited: p.unlimited }); // the fight's things only matter after ejecting
      for (let k = 0; k < 64000; k++) image.data.set([...frame.palette[frame.pixels[k]], 255], 4 * k);
      over.putImageData(image, 0, 0);
      whole.imageSmoothingEnabled = false;
      whole.fillStyle = '#000'; whole.fillRect(0, 0, ${W}, ${H});
      whole.drawImage(overlay, 0, 0, ${W}, ${H});
      await post('/frame?i=' + i, whole.getImageData(0, 0, ${W}, ${H}).data);
      continue;
    }
    renderer.render(drawn, seen, { unlimited: p.unlimited, look: p.look && LOOKS[p.look], softShadows: p.set.shadows, softShallows: p.set.shallows, softGround: p.set.ground, softClouds: p.set.clouds, time: p.time });
    drawOverlay(drawn, shown, pixels);
    overlayRgba(pixels, data.palettes[p.theatre], image.data);
    over.putImageData(image, 0, 0);
    whole.imageSmoothingEnabled = false;
    whole.fillStyle = '#000'; whole.fillRect(0, 0, ${W}, ${H});
    whole.drawImage(world, 0, 0, ${W}, rows * SY);
    whole.drawImage(overlay, 0, 0, ${W}, ${H});
    await post('/frame?i=' + i, whole.getImageData(0, 0, ${W}, ${H}).data);
    if (i % 10 === 0) say(i + ' of ' + list.length);
  }
  say('done');
  await post('/done', '');
})().catch((e) => { say(String(e && e.stack || e)); post('/error', String(e && e.stack || e)); });
</script>`;
}

function serve() {
  const r = reference(), folder = dir('js'), html = page(r);
  http.createServer((req, res) => {
    const url = new URL(req.url, 'http://localhost');
    if (req.method === 'GET') { res.writeHead(url.pathname === '/' ? 200 : 404, { 'content-type': 'text/html' }); return res.end(url.pathname === '/' ? html : ''); }
    const parts = [];
    req.on('data', (d) => parts.push(d));
    req.on('end', () => {
      const body = Buffer.concat(parts);
      if (url.pathname === '/frame') fs.writeFileSync(path.join(folder, `${+url.searchParams.get('i')}.z`), zlib.deflateSync(body, { level: 1 }));
      else if (url.pathname === '/outline') fs.writeFileSync(path.join(folder, 'outline.z'), zlib.deflateSync(body));
      else if (url.pathname === '/info') { fs.writeFileSync(path.join(folder, 'info.json'), body); console.log(String(body)); }
      else if (url.pathname === '/done') console.log('all pictures drawn');
      else if (url.pathname === '/error') console.log(String(body));
      res.end('ok');
    });
  }).listen(PORT, '127.0.0.1', () => console.log(`http://localhost:${PORT}`));
}

// ---- the differences -----------------------------------------------------------
function difference(js, c) {
  const at = (buf, x, y, k) => buf[4 * (y * W + x) + k];
  let off = 0, inside = 0, most = 0;
  const sums = [0, 0, 0];
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    let d = 0;
    for (let k = 0; k < 3; k++) { const v = at(c, x, y, k) - at(js, x, y, k); sums[k] += v; d = Math.max(d, Math.abs(v)); }
    if (d <= 2) continue;
    off++;
    most = Math.max(most, d);
    // An edge: the JavaScript's own picture changes by more than 8 between neighbours here.
    let edge = false;
    for (let dy = -1; dy <= 1 && !edge; dy++) for (let dx = -1; dx <= 1 && !edge; dx++) {
      const X = Math.min(W - 1, Math.max(0, x + dx)), Y = Math.min(H - 1, Math.max(0, y + dy));
      for (let k = 0; k < 3; k++) if (Math.abs(at(js, X, Y, k) - at(js, x, y, k)) > 8) edge = true;
    }
    if (!edge) inside++;
  }
  return { off: off / (W * H), inside: inside / (W * H), most, mean: Math.max(...sums.map((s) => Math.abs(s) / (W * H))) };
}

function compare() {
  const r = reference(), list = poses(r);
  const { encodePng } = r.load('tools/trial/png');
  const read = (i) => [zlib.inflateSync(fs.readFileSync(path.join(out, 'js', `${i}.z`))), fs.readFileSync(path.join(out, 'c', `${i}.rgba`))];
  const results = list.map((p, i) => ({ i, p, ...difference(...read(i)) }));
  const percent = (v) => `${(100 * v).toFixed(2)}%`;
  const names = { original: 'Original (full and 320x200)', clear: 'Enhanced', evening: 'sunset ride', rich: 'misty morning', rich2: 'clear skies' };
  console.log('picture | frames | pixels off by more than 2: typical, worst | of those away from edges: worst | average colour: worst');
  for (const picture of Object.keys(names)) {
    const mine = results.filter((x) => x.p.picture === picture);
    const sorted = mine.map((x) => x.off).sort((a, b) => a - b);
    console.log(`${names[picture]} | ${mine.length} | ${percent(sorted[sorted.length >> 1])}, ${percent(sorted.at(-1))} | ${percent(Math.max(...mine.map((x) => x.inside)))} | ${Math.max(...mine.map((x) => x.mean)).toFixed(2)}`);
  }
  console.log('worst frames:');
  for (const x of [...results].sort((a, b) => b.inside - a.inside || b.off - a.off).slice(0, 12)) {
    console.log(`  #${x.i} ${x.p.picture} ${x.p.name} area ${x.p.theatre} ${x.p.label}: ${percent(x.off)} off, ${percent(x.inside)} away from edges, up to ${x.most}, average ${x.mean.toFixed(2)}`);
  }
  const outline = [zlib.inflateSync(fs.readFileSync(path.join(out, 'js/outline.z'))), fs.readFileSync(path.join(out, 'streams/outline.rgba'))];
  let most = 0, over = 0;
  for (let i = 0; i < outline[0].length; i += 4) { const d = Math.abs(outline[0][i] - outline[1][i]); most = Math.max(most, d); if (d > 2) over++; }
  console.log(`cloud outline: at most ${most} of 255 off, ${over} of 65536 pixels by more than 2`);
  fs.writeFileSync(path.join(out, 'results.json'), JSON.stringify(results.map((x) => ({ ...x, p: `${x.p.picture} ${x.p.name} ${x.p.theatre} ${x.p.label}` }))));

  // Side by side, halved: JavaScript, C, and the difference eight times as strong.
  const sheet = dir('side-by-side');
  const tile = (png, w, buffer, col, row, strong) => {
    for (let y = 0; y < H / 2; y++) for (let x = 0; x < W / 2; x++) {
      const to = 4 * ((row * (H / 2 + 6) + y) * w + col * (W / 2 + 6) + x), from = 4 * (2 * y * W + 2 * x);
      for (let k = 0; k < 3; k++) {
        const v = strong ? Math.min(255, 8 * Math.abs(buffer[0][from + k] - buffer[1][from + k])) : buffer[from + k];
        png[to + k] = v;
      }
      png[to + 3] = 255;
    }
  };
  const write = (name, chosen) => {
    const w = 3 * (W / 2 + 6), h = chosen.length * (H / 2 + 6), png = new Uint8Array(w * h * 4).fill(255);
    chosen.forEach((x, row) => { const [js, c] = read(x.i); tile(png, w, js, 0, row); tile(png, w, c, 1, row); tile(png, w, [js, c], 2, row, true); });
    fs.writeFileSync(path.join(sheet, `${name}.png`), encodePng(w, h, png));
  };
  const at = (picture, name, theatre) => results.find((x) => x.p.picture === picture && x.p.name === name && x.p.theatre === theatre && !x.p.label);
  for (const picture of Object.keys(names)) write(picture, [at(picture, 'buildings', 2), at(picture, 'water', 1), at(picture, 'cloud', 3), at(picture, 'high', 0)]);
  write('worst', [...results].sort((a, b) => b.inside - a.inside).slice(0, 4));
  console.log(`side by side: ${path.relative(root, sheet)}`);
}

const todo = { streams, c: () => runC(poses(reference()), dir('c')), serve, compare }[process.argv[2]];
if (!todo) { console.error('node native/tools/looks.js streams | c | serve | compare'); process.exitCode = 1; } else todo();
