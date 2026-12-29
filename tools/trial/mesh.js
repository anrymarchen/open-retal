// Turns one theatre into WebGL vertex lists; runs in world.html and in tests.
// Game axes: x east, y DOWN, z north. GL axes here: (x, -y, -z).
// Vertex: x, y, z, r, g, b, bias (depth bias in world units, + = farther).
//
// LAYERING. Surfaces whose corners all lie at ground height (roads, rivers,
// runways, fields, markings) are coplanar, so depth cannot order them. They are
// drawn first, without depth test or writes, in a fixed painter's order:
// objects with the larger ground area first (ties: placement list order), and
// inside one object in the model's own surface order. So small things (roads,
// markings) lie on top of large patches. Solid surfaces are drawn afterwards
// with a depth buffer; where two of them are flush, the later one in the
// model's order wins by a tiny bias. Clouds are kept apart: they are drawn last
// and see-through, tested against depth but not written to it.
const GROUND_TOLERANCE = 2;
// Face colour 32 is the original's shadow: black on every other pixel. Shadows are
// kept apart like clouds, so they can be drawn see-through over ground and buildings.
const SHADOW = 32;
// Lines and points name a palette entry directly; surfaces go through the face
// colour table. The 16 palette entries follow that table's 34 in `colours`.
const LINES_FROM = 34;

function buildMesh(data, theatre, mission) {
  const t = data.theatres[theatre];
  const colours = data.colours[theatre];
  const out = { ground: [], groundLines: [], groundPoints: [], solid: [], clouds: [], shadows: [], lines: [], points: [] };
  const put = (list, p, c, bias) => list.push(p[0], -p[1], -p[2], c[0] / 255, c[1] / 255, c[2] / 255, bias);
  const flats = [];
  const place = (model, pos, order, solid = out.solid, wreck = false, standing = false) => {
    // A wreck is marked in the green of its colour numbers (visible() in src/classic/world.js).
    const tint = (c) => (wreck ? [c[0], 255, c[2]] : c);
    const world = model.verts.map((v) => [v[0] + pos[0], v[1] + pos[1], v[2] + pos[2]]);
    const corners = (f) => [...f.v].sort((a, b) => a - b).join();
    const sides = {}, uses = {};
    for (const f of model.faces) {
      sides[corners(f)] = (sides[corners(f)] || 0) + 1;
      if (f.v.length > 2) uses[f.c] = (uses[f.c] || 0) + 1;
    }
    const hull = Object.keys(uses).sort((a, b) => uses[b] - uses[a])[0];
    const radius = Math.max(1, ...model.verts.map((v) => Math.hypot(...v)));
    const flat = { area: 0, order, tris: [], lines: [], points: [] };
    model.faces.forEach((f, n) => {
      const p = f.v.map((i) => world[i]);
      const col = tint(colours[p.length < 3 ? LINES_FROM + (f.c & 15) : f.c]);
      const onGround = !standing && p.every((q) => Math.abs(q[1]) <= GROUND_TOLERANCE);
      const bias = -0.15 * Math.min(n, 100);
      if (p.length === 1) return put(onGround ? flat.points : out.points, p[0], col, bias);
      if (p.length === 2) return p.forEach((q) => put(onGround ? flat.lines : out.lines, q, col, bias - 2));
      const lone = sides[corners(f)] === 1;
      if (f.c === SHADOW) {
        for (let i = 2; i < p.length; i++) {
          for (const q of [p[0], p[i - 1], p[i]]) put(out.shadows, q, col, bias);
          if (lone) for (const q of [p[0], p[i], p[i - 1]]) put(out.shadows, q, col, bias);
        }
        return;
      }
      for (let i = 2; i < p.length; i++) {
        const tri = [p[0], p[i - 1], p[i]];
        const back = [p[0], p[i], p[i - 1]];
        if (onGround) {
          // Seen from above only; a surface stored once shows either way.
          for (const q of tri) put(flat.tris, q, col, 0);
          if (lone) for (const q of back) put(flat.tris, q, col, 0);
          const [a, b, c] = tri;
          flat.area += Math.abs((b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0])) / 2;
        } else {
          for (const q of tri) put(solid, q, col, bias);
          // One-sided surfaces block the view from behind, set back (view.js).
          if (lone) for (const q of back) put(solid, q, tint(colours[hull]), 0.03 * radius);
        }
      }
    });
    flats.push(flat);
  };
  let order = 0;
  // Where in solid and lines the objects that throw no shadow lie (noShadow): [from, to].
  out.unshadowed = { solid: [], lines: [] };
  // And those that only throw one, without being seen (shadowOnly).
  out.shadowOnly = { solid: [], lines: [] };
  // And those in the air.
  out.airborne = { solid: [], lines: [] };
  for (const r of t.scenery) {
    const from = [out.solid.length, out.lines.length];
    place(data.scenery[r.type], r.pos, order++, out.solid, r.wreck, r.shadowOnly);
    ['solid', 'lines'].forEach((list, i) => {
      if (r.noShadow) out.unshadowed[list].push([from[i], out[list].length]);
      if (r.shadowOnly) out.shadowOnly[list].push([from[i], out[list].length]);
      if (r.airborne) out.airborne[list].push([from[i], out[list].length]);
    });
  }
  if (mission >= 0) for (const r of t.missions[mission]) place(data.units[r.type], r.pos, order++);
  for (const pos of t.clouds) place(data.cloud, pos, order++, out.clouds);
  flats.sort((a, b) => b.area - a.area || a.order - b.order);
  for (const f of flats) {
    for (const [from, to] of [['tris', 'ground'], ['lines', 'groundLines'], ['points', 'groundPoints']]) {
      for (const n of f[from]) out[to].push(n);
    }
  }
  // Ground layers interleave by object: keep one list of runs in paint order.
  out.runs = [];
  const at = { tris: 0, lines: 0, points: 0 };
  for (const f of flats) {
    for (const kind of ['tris', 'lines', 'points']) {
      const n = f[kind].length / 7;
      if (!n) continue;
      const last = out.runs[out.runs.length - 1];
      if (last && last.kind === kind) last.count += n; else out.runs.push({ kind, first: at[kind], count: n });
      at[kind] += n;
    }
  }
  return out;
}

// Interesting places: middle of the scenery, the object with the most ground
// area among those with many painted surfaces (an airfield), and the spot with
// the most solid objects nearby.
function viewpoints(data, theatre) {
  const t = data.theatres[theatre];
  const xs = t.scenery.map((r) => r.pos[0]), zs = t.scenery.map((r) => r.pos[2]);
  const mid = (a) => (Math.min(...a) + Math.max(...a)) / 2;
  const info = t.scenery.map((r) => {
    const m = data.scenery[r.type];
    const height = Math.max(...m.verts.map((v) => -(v[1] + r.pos[1])));
    const length = Math.max(...m.verts.map((a) => Math.hypot(a[0], a[2])));
    return { r, height, faces: m.faces.length, score: height <= GROUND_TOLERANCE ? m.faces.length * length : 0 };
  });
  const near = (a, b) => Math.hypot(a.r.pos[0] - b.r.pos[0], a.r.pos[2] - b.r.pos[2]) < 1500;
  const buildings = info.filter((o) => o.height > 40 && o.height < 800);
  let dense = buildings[0] || info[0], most = 0;
  for (const a of buildings) {
    const n = buildings.filter((b) => near(a, b)).reduce((sum, b) => sum + b.faces, 0);
    if (n > most) { most = n; dense = a; }
  }
  const field = info.reduce((a, b) => (b.score > a.score ? b : a));
  return {
    overview: { target: [mid(xs), 0, mid(zs)], distance: 52000, pitch: -1.0, yaw: 0 },
    airfield: { target: [field.r.pos[0], 0, field.r.pos[2]], distance: 3500, pitch: -0.45, yaw: 0.6 },
    buildings: { target: [dense.r.pos[0], 0, dense.r.pos[2]], distance: 2200, pitch: -0.35, yaw: 0.7 },
  };
}
if (typeof module !== 'undefined') module.exports = { buildMesh, viewpoints, GROUND_TOLERANCE };
