'use strict';
// The outside view as palette indexes. No Node or browser dependency.
// Game axes: x east, y down, z north; angles in degrees (bearing, nose up +,
// right wing down +).
if (typeof require === 'function') var { buildMesh } = require('../../tools/trial/mesh');
if (typeof require === 'function') var { RANGE, viewReach, outsideZone } = require('./range');

const VIEW_W = 320, WINDOW_ROWS = 112;
let VIEW_H = WINDOW_ROWS; // 200 after ejecting, see viewRows
// Projection, fitted to screenshots of the original.
const CAMERA = { cx: 160, cy: 56, fx: 256, fy: 256, eye: 0, parity: 0, seeParity: 0, near: 8, detail: 4, snap: 0 };
// The reach is in range.js. Clouds reach a little farther than it, up to a limit.
const CLOUD_EXTRA = 4096, CLOUD_MAX = 16383;
// Ground reference dots on a 512 unit grid, seen on the original: reach and colour.
const GRID = 512, GRID_REACH = 3584, GRID_COLOUR = 2;
const gridColour = (theatre) => (theatre === 1 ? 15 : GRID_COLOUR); // white over the Pacific
// With unlimited view distance the dots reach only a fifth farther: more looks cluttered.
// Outside the war zone the original draws no dots either.
const groundReach = (unlimited, state) => (unlimited ? GRID_REACH * 1.2 : outsideZone(state.x, state.z) ? 0 : GRID_REACH);
const GROUND = 11, SKY = 13;
// An explosion's clear colour, and how far in front of its point it is drawn.
const CLEAR_SPRITE = 3, BURST_PULL = 400;

// Camera matrix: rows are the view's right, up and forward in (east, up, north).
function basis(state) {
  const r = Math.PI / 180, h = state.heading * r, p = state.pitch * r, b = state.bank * r;
  const f = [Math.sin(h) * Math.cos(p), Math.sin(p), Math.cos(h) * Math.cos(p)];
  const right = [Math.cos(h), 0, -Math.sin(h)];
  const up = [-Math.sin(h) * Math.sin(p), Math.cos(p), -Math.cos(h) * Math.sin(p)];
  const c = Math.cos(b), s = Math.sin(b);
  return [right.map((v, i) => v * c - up[i] * s), up.map((v, i) => v * c + right[i] * s), f];
}

// Game position of a file position, taking the copy nearest to the eye
// (game = file + 32768, the map wraps at 65536).
const near = (v, at) => at + ((((v + 32768 - at + 32768) % 65536) + 65536) % 65536) - 32768;

// Which form of an object is drawn at a depth. Beyond the first distance a small dot,
// beyond the second a bigger one; then each level is used beyond its own distance, and
// the last one for everything nearer.
function levelFor(object, distance, unlimited) {
  const l = object.levels;
  if (unlimited) for (let i = l.length - 1; i >= 0; i--) if (l[i][1] !== null) return l[i];
  return l.find((v) => distance > v[0]) || l[l.length - 1];
}

// The rows of a projectile's frame: its right, down and nose in (east, down, north), from
// angles in 1/2048 of a circle (pitch + nose down, bank + left wing down).
function frameOf({ pitch, heading, bank }) {
  const turn = Math.PI / 1024, p = pitch * turn, h = heading * turn, b = bank * turn;
  const nose = [Math.sin(h) * Math.cos(p), Math.sin(p), Math.cos(h) * Math.cos(p)];
  const level = [Math.cos(h), 0, -Math.sin(h)], up = [Math.sin(h) * Math.sin(p), -Math.cos(p), Math.cos(h) * Math.sin(p)];
  const right = level.map((v, i) => v * Math.cos(b) + up[i] * Math.sin(b));
  const down = level.map((v, i) => v * Math.sin(b) - up[i] * Math.cos(b));
  return [right, down, nose];
}
// Which of the sprite sizes and frames shows an explosion at this depth along the view; null
// when it is too near or too far to be drawn. The game compares half the depth.
function burst(depth, kind, remaining) {
  let c = Math.floor(depth / 2);
  if (c < 0x20) return null;
  if (kind === 1) c *= 2;
  if (kind === 3) c *= 8;
  if (c >= 0x2000) return null;
  let size = 0;
  if (c >= 0x900) { size = 4; c >>= 2; }
  if (c >= 0x480) { size += 2; c >>= 1; }
  if (c >= 0x300) size += 1;
  return { size, frame: remaining > 50 ? 0 : Math.min(5, Math.floor((50 - remaining) / 10) + 1) };
}

// The objects to draw this frame as a mesh (see mesh.js), with face colour
// numbers in place of colours, the dots of far objects, and the explosions, farthest first.
// state.combat (combat/core.js view) adds the damaged scenery and whatever is in the air.
// Clouds drift southwest with the wind: state.wind = distance so far { west, south }.
// Objects whose shadow looks wrong and is left out (owner, 2026-12-28): by type code, the
// submarine, the SAM site and a mission's ground launchers. Enemy missiles throw none either.
const NO_SHADOW = new Set([16, 63, 100]);
function visible(data, state, unlimited, cam = CAMERA) {
  const theatre = data.theatres[state.theatre];
  const records = [], clouds = [], dots = [];
  const eye = state.altitude, fwd = basis(state)[2];
  const range = unlimited ? Infinity : viewReach(eye);
  // The map does not wrap: nothing on the ground is seen across its edge, only clouds. From
  // outside the war zone the original draws no land at all; unlimited distance does.
  const pick = (object, pos, list, reach, across) => {
    const x = near(pos[0], across ? state.x : 0), z = near(pos[2], across ? state.z : 0), dx = x - state.x, dz = z - state.z;
    if (Math.max(Math.abs(dx), Math.abs(dz)) > reach) return;
    // The game compares the depth along the view, not the distance.
    const depth = dx * fwd[0] + (-pos[1] - eye) * fwd[1] + dz * fwd[2];
    const level = levelFor(object, depth / cam.detail, unlimited);
    if (level[1] === null) { if (level[2]) dots.push({ pos: [x, pos[1], z], colour: level[2] & 15, big: level !== object.levels[0] }); }
    else {
      // A ruin stands on the ground in each of its forms, which differ in height.
      const y = object.stand ? -Math.max(0, ...data.models[level[1]].verts.map((v) => v[1])) : pos[1];
      list.push({ type: turned(level[1], object.turn), pos: [x, y, z] });
    }
  };
  const combat = state.combat, extra = [];
  // A projectile's model, turned the way it flies.
  const turned = (type, rows) => {
    if (!rows) return type;
    const m = data.models[type], [r, d, n] = rows;
    extra.push({ faces: m.faces, verts: m.verts.map(([x, y, z]) => [0, 1, 2].map((i) => r[i] * x + d[i] * y + n[i] * z)) });
    return data.models.length + extra.length - 1;
  };
  const outside = outsideZone(state.x, state.z), hidden = !unlimited && outside;
  // The enemy is not seen from outside the war zone. While a look fades it out or back in
  // (enemyShade between 0 and 1) it is drawn apart, in a pass of its own (ghosts).
  const ghosts = state.ghosts, noEnemy = !ghosts && (outside || state.enemyShade < 1);
  if (!hidden && !ghosts) theatre.scenery.forEach((r, i) => {
    const changed = combat && combat.scenery[i];
    if (changed && changed.removed) return;
    // A vehicle looks the way it is going until it is wrecked.
    const moved = combat && combat.moved && combat.moved[i], own = moved && moved.shape !== undefined ? moved.shape : r.type;
    const shape = changed && changed.shape !== r.type ? changed.shape : own;
    const drawn = records.length;
    // A wreck is moved down to the ground.
    const at = moved ? [(Math.round(moved.x) - 32768 << 16) >> 16, r.pos[1], (Math.round(moved.z) - 32768 << 16) >> 16] : r.pos;
    const pos = changed && changed.y !== undefined ? [at[0], (changed.y << 16) >> 16, at[2]] : at;
    pick(shape < data.scenery.length ? data.scenery[shape] : { ...data.wrecks[shape - data.scenery.length], stand: true }, pos, records, range);
    if (shape !== own && records.length > drawn) records[drawn].wreck = true;
    else if (records.length > drawn && NO_SHADOW.has(data.scenery[r.type].code)) records[drawn].noShadow = true;
  });
  const sprites = [], grounded = records.length;
  if (combat) {
    // Positions in the air are the game's own, 16.16: half a map off the files'.
    const place = (p) => [p.x / 65536 - 32768, p.y / 65536, p.z / 65536 - 32768];
    // Our own shadows, for the enhanced looks only (state.ownShadows): the 320x200 picture stays
    // as the original's. (Drawing them there too needs only that flag: parked, not offered.)
    // Where the look throws shadows (state.sunFall) real shapes in the air throw them, and are
    // not themselves drawn; elsewhere flat ones lie straight below.
    if (state.ownShadows) {
      const thrown = state.sunFall, level = [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
      const cast = (model, x, z, height, turn) => {
        const count = records.length;
        pick({ levels: [[0, model]], turn }, [x - 32768, thrown ? -height : 0, z - 32768], records, range);
        if (thrown && records.length > count) records[count].shadowOnly = true;
      };
      const angle = (degrees) => degrees * 2048 / 360;
      const which = thrown ? 'air' : 'ground';
      if (state.ejected) { // the pilot hangs a little way ahead of the eye, the canopy above
        const h = state.heading * Math.PI / 180, x = state.x + 13 * Math.sin(h), z = state.z + 13 * Math.cos(h);
        // The figure faces the sun, so that its whole outline is thrown.
        const [east, north] = thrown || [0, 1], run = Math.hypot(east, north), e = east / run, n = north / run;
        cast(data.ownShadows.canopy[which], x, z, state.altitude + 4.5, level);
        cast(data.ownShadows.pilot[which], x, z, state.altitude + 0.8, [[n, 0, -e], [0, 1, 0], [e, 0, n]]);
      } else if (state.own !== false) {
        const turn = frameOf({ heading: angle(state.heading), pitch: thrown ? -angle(state.pitch) : 0, bank: thrown ? -angle(state.bank) : 0 });
        cast(thrown ? data.plane.levels.at(-1)[1] : data.planeShadow, state.x, state.z, state.altitude, turn);
      }
      // (A thrown-shadow look shades the falling plane as it does any other.)
      if (state.abandoned && !thrown) cast(data.planeShadow, state.abandoned.x, state.abandoned.z, 0, frameOf({ heading: angle(state.abandoned.heading), pitch: 0, bank: 0 }));
    }
    // The plane left behind, nose first: pose values, degrees.
    const left = state.abandoned;
    if (left) {
      const turn = frameOf({ heading: left.heading * 2048 / 360, pitch: -left.pitch * 2048 / 360, bank: -(left.bank * 2048 / 360) });
      pick({ ...data.plane, turn }, [left.x - 32768, -left.altitude, left.z - 32768], records, range);
    }
    for (const r of ghosts ? [] : combat.rounds) pick(data.weapons[9], place(r), records, range, true);
    for (const m of ghosts ? [] : combat.missiles) pick({ ...data.weapons[m.weapon], turn: frameOf(m) }, place(m), records, range, true);
    for (const a of noEnemy ? [] : combat.aircraft || []) pick({ ...data.aircraft, turn: frameOf(a) }, place(a), records, range);
    for (const m of noEnemy ? [] : combat.incoming || []) {
      const drawn = records.length;
      pick({ ...data.weapons[m.seeker === 'infrared' ? 3 : 1], turn: frameOf(m) }, place(m), records, range);
      if (records.length > drawn) records[drawn].noShadow = true;
    }
    for (const d of ghosts ? [] : combat.decoys) {
      const drawn = records.length;
      pick(data.decoys[d.kind === 'chaff' ? 0 : 1], place(d), records, range, true);
      // The flare's ball is too small to show beside its three lines, which are always a pixel
      // wide: a big dot stands in for it.
      if (d.kind === 'flare' && records.length > drawn) {
        const p = records[drawn].pos;
        dots.push({ pos: p, colour: 15, big: true });
      }
    }
    for (const e of ghosts ? [] : combat.explosions) {
      const p = place(e), x = near(p[0], state.x), z = near(p[2], state.z), dx = x - state.x, dz = z - state.z;
      if (Math.max(Math.abs(dx), Math.abs(dz)) > range) continue;
      const depth = dx * fwd[0] + (-p[1] - eye) * fwd[1] + dz * fwd[2];
      const shown = burst(depth, e.kind, e.expiry - combat.clock);
      if (shown) sprites.push({ pos: [x, p[1], z], depth, sprite: data.explosions[shown.size][shown.frame] });
    }
    sprites.sort((a, b) => b.depth - a.depth);
  }
  for (let i = grounded; i < records.length; i++) records[i].airborne = true;
  const wind = state.wind || { west: 0, south: 0 };
  const mod = (a, b) => ((Math.round(a) % b) + b) % b;
  for (const pos of ghosts ? [] : theatre.clouds) pick(data.cloud, [pos[0] - wind.west, pos[1], pos[2] - wind.south], clouds, unlimited ? Infinity : Math.min(range + CLOUD_EXTRA, CLOUD_MAX), true);
  // mesh.js takes one cloud shape: group the chosen ones into the scenery too.
  const colours = Array.from({ length: 50 }, (_, i) => [i * 255, 0, 0]);
  const mesh = buildMesh({ theatres: [{ scenery: [...records, ...clouds], clouds: [], missions: [] }], scenery: extra.length ? data.models.concat(extra) : data.models, colours: [colours] }, 0, -1);
  return { mesh, dots, sprites, puffs: clouds.map((c) => [...c.pos, mod(c.pos[0] + wind.west, 65536) * 7 + mod(c.pos[2] + wind.south, 65536) * 13]) };
}

function renderWorld(data, state, pixels, options = {}) {
  const cam = { ...CAMERA, ...options.camera };
  const [right, up, fwd] = basis(state);
  const eyeY = state.altitude + cam.eye;
  const depth = new Float32Array(VIEW_W * VIEW_H);
  // Sky or ground by the direction of each pixel's ray.
  for (let y = 0; y < VIEW_H; y++) {
    for (let x = 0; x < VIEW_W; x++) {
      const u = (x + 0.5 - cam.cx) / cam.fx, v = (cam.cy - y - 0.5) / cam.fy;
      pixels[y * 320 + x] = u * right[1] + v * up[1] + fwd[1] < 0 ? GROUND : SKY;
    }
  }
  const { mesh, dots, sprites } = visible(data, state, options.unlimited, cam);
  const toView = (x, y, z) => {              // game y is down
    const d = [x - state.x, -y - eyeY, z - state.z];
    return [right, up, fwd].map((m) => m[0] * d[0] + m[1] * d[1] + m[2] * d[2]);
  };
  // A vertex of the mesh is in GL axes: (x, -y, -z).
  const vertex = (l, i) => toView(l[i], -l[i + 1], -l[i + 2]);
  const snap = (v) => (cam.snap ? Math.floor(v) + 0.5 : v);
  const screen = (p) => [snap(cam.cx + p[0] * cam.fx / p[2]), snap(cam.cy - p[1] * cam.fy / p[2]), 1 / p[2]];
  const pair = (c) => (c < 34 ? data.faceColours[c] : [c - 34, c - 34]).map((v) => v & 15);
  const clip = (pts) => {
    const out = [];
    for (let i = 0; i < pts.length; i++) {
      const p = pts[i], q = pts[(i + 1) % pts.length];
      if (p[2] >= cam.near) out.push(p);
      if ((p[2] >= cam.near) !== (q[2] >= cam.near)) {
        const t = (cam.near - p[2]) / (q[2] - p[2]);
        out.push(p.map((v, k) => v + (q[k] - v) * t));
      }
    }
    return out;
  };
  // mode 0: paint over; 1: depth test and write; 2: see-through (every other pixel)
  const plot = (x, y, d, colours, mode) => {
    const o = y * 320 + x, odd = (x + y) & 1;
    if (mode) { if (d < depth[o]) return; if (mode === 1) depth[o] = d; }
    if (mode === 2) { if (odd === cam.seeParity) pixels[o] = colours[2]; return; }
    pixels[o] = colours[odd === cam.parity ? 0 : 1];
  };
  const triangle = (pts, colours, mode) => {
    const s = clip(pts).map(screen);
    for (let i = 2; i < s.length; i++) {
      const A = s[0], B = s[i - 1], C = s[i];
      const area = (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]);
      if (area <= 0) continue;               // facing sides only
      const y0 = Math.max(0, Math.floor(Math.min(A[1], B[1], C[1]))), y1 = Math.min(VIEW_H - 1, Math.ceil(Math.max(A[1], B[1], C[1])));
      for (let y = y0; y <= y1; y++) {
        const x0 = Math.max(0, Math.floor(Math.min(A[0], B[0], C[0]))), x1 = Math.min(VIEW_W - 1, Math.ceil(Math.max(A[0], B[0], C[0])));
        for (let x = x0; x <= x1; x++) {
          const X = x + 0.5 - A[0], Y = y + 0.5 - A[1];
          const b = (X * (C[1] - A[1]) - Y * (C[0] - A[0])) / area, c = ((B[0] - A[0]) * Y - (B[1] - A[1]) * X) / area;
          if (b >= 0 && c >= 0 && b + c <= 1) plot(x, y, A[2] + b * (B[2] - A[2]) + c * (C[2] - A[2]), colours, mode);
        }
      }
    }
  };
  const line = (a, b, colour, mode) => {
    if (a[2] < cam.near && b[2] < cam.near) return;
    const cut = (p, q) => (p[2] >= cam.near ? p : p.map((v, k) => v + (q[k] - v) * (cam.near - p[2]) / (q[2] - p[2])));
    const A = screen(cut(a, b)), B = screen(cut(b, a));
    // Keep to the view before stepping: a clipped end can be very far off it.
    let t0 = 0, t1 = 1;
    for (const [p, q] of [[A[0] - B[0], A[0]], [B[0] - A[0], VIEW_W - 0.01 - A[0]], [A[1] - B[1], A[1]], [B[1] - A[1], VIEW_H - 0.01 - A[1]]]) {
      if (p === 0) { if (q < 0) return; } else if (p < 0) t0 = Math.max(t0, q / p); else t1 = Math.min(t1, q / p);
    }
    if (t0 > t1) return;
    const at = (t) => [0, 1, 2].map((k) => A[k] + (B[k] - A[k]) * t);
    const P = at(t0), Q = at(t1), n = Math.max(1, Math.ceil(Math.max(Math.abs(Q[0] - P[0]), Math.abs(Q[1] - P[1]))));
    for (let i = 0; i <= n; i++) {
      const x = Math.floor(P[0] + (Q[0] - P[0]) * i / n), y = Math.floor(P[1] + (Q[1] - P[1]) * i / n);
      if (x >= 0 && x < VIEW_W && y >= 0 && y < VIEW_H) plot(x, y, (P[2] + (Q[2] - P[2]) * i / n) * 1.002, [colour, colour], mode);
    }
  };
  const colourAt = (l, i) => Math.round(l[i + 3]);
  const reach = groundReach(options.unlimited, state);
  for (let x = Math.ceil((state.x - reach) / GRID) * GRID; x < state.x + reach; x += GRID) {
    for (let z = Math.ceil((state.z - reach) / GRID) * GRID; z < state.z + reach; z += GRID) {
      const p = toView(x, 0, z);
      line(p, p, gridColour(state.theatre), 0);
    }
  }
  const list = (l, kind, from, count, mode) => {
    const per = { tris: 3, lines: 2, points: 1 }[kind];
    for (let v = from; v < from + count; v += per) {
      const i = v * 7, c = colourAt(l, i);
      // Face colours 32 (shadow) and 33 (cloud) are see-through black and white.
      if (per === 3 && (c === 32 || c === 33)) {
        triangle([0, 7, 14].map((k) => vertex(l, i + k)), [0, 0, c === 33 ? 15 : 0], 2);
        continue;
      }
      if (per === 3) triangle([0, 7, 14].map((k) => vertex(l, i + k)), pair(c), mode);
      else if (per === 2) line(vertex(l, i), vertex(l, i + 7), pair(c)[0], mode);
      else line(vertex(l, i), vertex(l, i), pair(c)[0], mode);
    }
  };
  const flat = { tris: mesh.ground, lines: mesh.groundLines, points: mesh.groundPoints };
  for (const r of mesh.runs) list(flat[r.kind], r.kind, r.first, r.count, 0);
  list(mesh.solid, 'tris', 0, mesh.solid.length / 7, 1);
  list(mesh.lines, 'lines', 0, mesh.lines.length / 7, 1);
  list(mesh.points, 'points', 0, mesh.points.length / 7, 1);
  for (const d of dots) { const p = toView(...d.pos);
    if (p[2] < cam.near) continue;
    const [x, y, w] = screen(p).map((v, k) => (k < 2 ? Math.floor(v) : v));
    for (let k = 0; k < (d.big ? 4 : 1); k++) {
      const X = x + (k & 1), Y = y + (k >> 1);
      if (X >= 0 && X < VIEW_W && Y >= 0 && Y < VIEW_H) plot(X, Y, w * 1.002, [d.colour, d.colour], 1);
    }
  }
  list(mesh.shadows, 'tris', 0, mesh.shadows.length / 7, 2);
  // Explosions: flat pictures about the point, pulled towards the eye so that the object they
  // are on does not hide them.
  for (const e of sprites) {
    const p = toView(e.pos[0], e.pos[1], e.pos[2]);
    if (p[2] < cam.near) continue;
    const { w, h, px } = e.sprite;
    const x0 = Math.floor(cam.cx + p[0] * cam.fx / p[2]) - w / 2, y0 = Math.floor(cam.cy - p[1] * cam.fy / p[2]) - h / 2;
    const d = 1 / Math.max(cam.near, p[2] - BURST_PULL);
    for (let y = Math.max(0, y0); y < Math.min(VIEW_H, y0 + h); y++) {
      for (let x = Math.max(0, x0); x < Math.min(VIEW_W, x0 + w); x++) {
        const c = px[(y - y0) * w + x - x0];
        if (c !== CLEAR_SPRITE && d >= depth[y * 320 + x]) pixels[y * 320 + x] = c;
      }
    }
  }
  return pixels;
}

// The same rules for other renderers (a function, so the bundled page has no clashing names).
// The view is the window above the cockpit, or the whole screen; the horizon sits at its middle.
function viewRows(rows = WINDOW_ROWS) { VIEW_H = rows; CAMERA.cy = rows / 2; }
function viewRules() { return { CAMERA, VIEW_W, VIEW_H, GRID, groundReach, gridColour, GROUND, SKY, CLEAR_SPRITE, BURST_PULL }; }
if (typeof module !== 'undefined') module.exports = { viewRows, RANGE, renderWorld, burst, frameOf, groundReach, visible, levelFor, basis, near, viewRules, CAMERA, VIEW_W, VIEW_H, GROUND, SKY };
