// Flat-shaded renderer, shared by build.js (PNG) and index.html.
// Model axes: x right, y DOWN, z forward.
//
// The model program holds one painting order per viewing octant, and stores a
// thin surface twice: once per side, with opposite winding and often another
// colour. We collect every side once, draw the sides that face the viewer and
// let a depth buffer sort them. A few surfaces were stored with one side only;
// from behind they are drawn too, set back a little so that they block the view
// into the hull but never cover a facing side lying flush with them. They take
// the hull colour: the F-22 has a gap in its belly that shows the bright glass
// of the canopy from the inside.
// All of this happens after loading: the game files need no correction.
const BACKGROUND = [22, 30, 42];
// Lines and points name a palette entry directly; surfaces go through the face
// colour table. The 16 palette entries follow that table's 34 in `colours`.
const LINE_COLOURS = 34;
const SET_BACK = 0.03; // share of the model's radius

// Every distinct primitive of the model; sides differ by winding.
function modelSurfaces(model) {
  const seen = new Map();
  for (const op of Object.values(model.code)) {
    if (!op.face) continue;
    const v = op.face.v;
    const at = v.indexOf(Math.min(...v));
    const key = v.length > 2 ? [...v.slice(at), ...v.slice(0, at)].join() : [...v].sort((a, b) => a - b).join();
    if (!seen.has(key)) seen.set(key, op.face);
  }
  return [...seen.values()];
}

// The game draws a primitive of one point and a size as a filled circle. Here it becomes a small
// faceted ball, so every picture shows it. The scale from size to radius is an estimate from the
// gaps it fills, not decoded. colour: the face colour number that is this palette entry, plain.
const BALL_SCALE = 1.35 / 256;
function solidModel(model, faceColours) {
  const verts = [...model.verts], faces = [];
  for (const { v, c, size } of modelSurfaces(model)) {
    const colour = size ? faceColours.findIndex(([a, b]) => a === (c & 15) && b === (c & 15)) : -1;
    if (colour < 0) { faces.push({ v, c }); continue; }
    const [x, y, z] = model.verts[v[0]], r = size * BALL_SCALE, first = verts.length, N = 8;
    for (const tilt of [-0.25, 0, 0.25]) for (let i = 0; i < N; i++) { // rings, upper first (y is down)
      const a = (i / N) * 2 * Math.PI, t = tilt * Math.PI;
      verts.push([x + r * Math.cos(t) * Math.cos(a), y + r * Math.sin(t), z + r * Math.cos(t) * Math.sin(a)].map(Math.round));
    }
    const top = verts.push([x, Math.round(y - r), z]) - 1, bottom = verts.push([x, Math.round(y + r), z]) - 1;
    for (let i = 0; i < N; i++) {
      const at = (ring, k) => first + ring * N + (k % N);
      faces.push({ v: [top, at(0, i), at(0, i + 1)], c: colour }, { v: [bottom, at(2, i + 1), at(2, i)], c: colour });
      for (const ring of [0, 1]) faces.push({ v: [at(ring, i), at(ring + 1, i), at(ring + 1, i + 1), at(ring, i + 1)], c: colour });
    }
  }
  return { verts, faces };
}

function renderModel(model, colours, yaw, pitch, w, h, rgba, zoom) {
  for (let i = 0; i < w * h; i++) rgba.set([...BACKGROUND, 255], 4 * i);
  const lo = [0, 1, 2].map((k) => Math.min(...model.verts.map((v) => v[k])));
  const hi = [0, 1, 2].map((k) => Math.max(...model.verts.map((v) => v[k])));
  const radius = Math.hypot(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) / 2 || 1;
  const scale = (0.48 * Math.min(w, h) / radius) * (zoom || 1);
  const cy = Math.cos(yaw), sy = Math.sin(yaw), cp = Math.cos(pitch), sp = Math.sin(pitch);
  const pts = model.verts.map((v) => {
    const x = v[0] - (lo[0] + hi[0]) / 2, y = (lo[1] + hi[1]) / 2 - v[1], z = v[2] - (lo[2] + hi[2]) / 2;
    const x1 = x * cy + z * sy, z1 = z * cy - x * sy;
    return [w / 2 + x1 * scale, h / 2 - (y * cp - z1 * sp) * scale, (y * sp + z1 * cp) * scale]; // last: distance from the eye
  });
  const depth = new Float32Array(w * h).fill(Infinity);
  const front = new Uint8Array(w * h); // 1 = a side facing the viewer covers this pixel
  const cross = (a, b, x, y) => (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
  const plot = (x, y, z, col, facing) => {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    const i = y * w + x;
    if (z >= depth[i]) return;
    front[i] = facing;
    depth[i] = z;
    rgba.set(col, 4 * i);
  };
  const triangle = (a, b, c, col, facing) => {
    const area = cross(a, b, c[0], c[1]);
    if (!area) return;
    const x0 = Math.max(0, Math.floor(Math.min(a[0], b[0], c[0]))), x1 = Math.min(w - 1, Math.ceil(Math.max(a[0], b[0], c[0])));
    const y0 = Math.max(0, Math.floor(Math.min(a[1], b[1], c[1]))), y1 = Math.min(h - 1, Math.ceil(Math.max(a[1], b[1], c[1])));
    for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) {
      const wa = cross(b, c, x + 0.5, y + 0.5) / area, wb = cross(c, a, x + 0.5, y + 0.5) / area, wc = 1 - wa - wb;
      if (wa >= 0 && wb >= 0 && wc >= -1e-9) plot(x, y, wa * a[2] + wb * b[2] + wc * c[2], col, facing);
    }
  };
  const line = (a, b, col) => { // edges lie on surfaces: nudge them towards the viewer
    const n = Math.ceil(Math.max(Math.abs(b[0] - a[0]), Math.abs(b[1] - a[1]), 1));
    for (let i = 0; i <= n; i++) {
      const at = (k) => a[k] + (b[k] - a[k]) * i / n;
      plot(Math.round(at(0)), Math.round(at(1)), at(2) - radius * scale * 0.004, col, 1);
    }
  };
  const surfaces = modelSurfaces(model);
  const corners = (f) => [...f.v].sort((a, b) => a - b).join();
  const sides = {};
  for (const f of surfaces) sides[corners(f)] = (sides[corners(f)] || 0) + 1;
  const uses = {}; // the hull colour is the one most surfaces have
  for (const f of surfaces) if (f.v.length > 2) uses[f.c] = (uses[f.c] || 0) + 1;
  const hull = Object.keys(uses).sort((a, b) => uses[b] - uses[a])[0];
  for (const f of surfaces) {
    const col = [...colours[f.v.length < 3 ? LINE_COLOURS + (f.c & 15) : f.c], 255];
    const p = f.v.map((i) => pts[i]);
    if (p.length < 3) { line(p[0], p[p.length - 1], col); continue; }
    let area = 0;
    p.forEach((a, i) => { const b = p[(i + 1) % p.length]; area += a[0] * b[1] - a[1] * b[0]; });
    const facing = area > 0 ? 1 : 0;
    if (!facing && sides[corners(f)] > 1) continue; // its other side is drawn instead
    const q = facing ? p : p.map(([x, y, z]) => [x, y, z + radius * scale * SET_BACK]);
    for (let i = 2; i < q.length; i++) triangle(q[0], q[i - 1], q[i], facing ? col : [...colours[hull], 255], facing);
  }
  // For tests: pixels drawn, and those where only a side facing away was found.
  let covered = 0, fromBehind = 0;
  for (let i = 0; i < w * h; i++) if (depth[i] < Infinity) { covered++; if (!front[i]) fromBehind++; }
  return { covered, fromBehind };
}
if (typeof module !== 'undefined') module.exports = { renderModel, modelSurfaces, solidModel };
