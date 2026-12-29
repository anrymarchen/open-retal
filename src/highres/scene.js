'use strict';
// What the high resolution picture draws this frame, as one vertex array. No page, no GPU.
// What is seen (levels of detail, ranges, wind) is decided by src/classic/world.js.
if (typeof require === 'function') var { visible, basis, viewRules } = require('../classic/world');

// A vertex: x, y, z (GL axes: x east, y up, z south), r, g, b, depth bias, and a shift on the
// screen in original pixels (right, down), which widens lines and dots, and 1 for a wreck.
var STRIDE = 10; // var: the renderer names it again in the bundled page
const SHADOW_COLOUR = 32, CLOUD_COLOUR = 33, PALETTE_FROM = 34;
// Lines, points and dots win over surfaces at the same depth, as in the 320x200 picture.
const MARK_BIAS = 0.002;
// The looks give raised lines (poles, girders) a thickness in the world, so they thin with
// distance. Never wider than the original's one pixel; below one device pixel they turn faint.
const LINE_WIDTH = 3, FAINTEST = 0.2;

// Clip coordinates from view coordinates: x = ax X + bx Z, y = ay Y + by Z, w = Z.
function projection() {
  const { CAMERA: c, VIEW_W: w, VIEW_H: h } = viewRules();
  return { ax: 2 * c.fx / w, bx: 2 * c.cx / w - 1, ay: 2 * c.fy / h, by: 1 - 2 * c.cy / h, near: c.near };
}
// Where a view point lands on a picture of width x height pixels, from the top left.
function toPixels(point, width, height) {
  const p = projection(), [X, Y, Z] = point;
  return [((p.ax * X + p.bx * Z) / Z + 1) / 2 * width, (1 - (p.ay * Y + p.by * Z) / Z) / 2 * height];
}
function viewOf(state) {
  const [right, up, forward] = basis(state);
  return { eye: [state.x, state.altitude + viewRules().CAMERA.eye, state.z], right, up, forward };
}
// A point in GL axes as (right, up, ahead) of the eye.
function toView({ eye, right, up, forward }, x, y, z) {
  const a = x - eye[0], b = y - eye[1], c = -z - eye[2];
  return [right[0] * a + right[1] * b + right[2] * c, up[0] * a + up[1] * b + up[2] * c, forward[0] * a + forward[1] * b + forward[2] * c];
}

// One colour per face colour number: the two dithered palette entries averaged, as the theatre
// viewer does. Shadow and cloud are black and white; 34.. are the palette itself.
function colourTable(data, theatre) {
  const p = data.palettes[theatre];
  const table = data.faceColours.map(([a, b]) => [0, 1, 2].map((k) => ((p[a & 15][k] + p[b & 15][k]) >> 1) / 255));
  table[SHADOW_COLOUR] = p[0].map((v) => v / 255);
  table[CLOUD_COLOUR] = p[15].map((v) => v / 255);
  for (let i = 0; i < 16; i++) table[PALETTE_FROM + i] = p[i].map((v) => v / 255);
  return table;
}

// A vertex array that grows and is filled again every frame.
function createStream(floats = 1 << 16) {
  return { data: new Float32Array(floats), length: 0 };
}
function push(s, x, y, z, colour, bias, right, down, wreck = 0) {
  if (s.length + STRIDE > s.data.length) {
    const bigger = new Float32Array(s.data.length * 2);
    bigger.set(s.data);
    s.data = bigger;
  }
  const d = s.data, n = s.length;
  d[n] = x; d[n + 1] = y; d[n + 2] = z; d[n + 3] = colour[0]; d[n + 4] = colour[1]; d[n + 5] = colour[2];
  d[n + 6] = bias; d[n + 7] = right; d[n + 8] = down; d[n + 9] = wreck;
  s.length = n + STRIDE;
}

// A square of size x size original pixels around a point.
function dot(s, view, x, y, z, colour, size, bias = 0) {
  const depth = toView(view, x, y, z)[2];
  if (depth < viewRules().CAMERA.near) return;
  const b = bias - MARK_BIAS * depth, h = size / 2;
  // Clockwise on the screen: the facing side.
  push(s, x, y, z, colour, b, -h, -h); push(s, x, y, z, colour, b, h, -h); push(s, x, y, z, colour, b, h, h);
  push(s, x, y, z, colour, b, -h, -h); push(s, x, y, z, colour, b, h, h); push(s, x, y, z, colour, b, -h, h);
}

// A line one original pixel wide: thick downwards when it is flat, sideways when it is steep,
// which is the shape of the 320x200 line scaled up.
function line(s, view, a, b, colour, bias, pixel) {
  const { CAMERA: cam } = viewRules();
  let va = toView(view, a[0], a[1], a[2]), vb = toView(view, b[0], b[1], b[2]);
  if (va[2] < cam.near && vb[2] < cam.near) return;
  const cut = (p, q, vp, vq) => {
    const t = (cam.near - vp[2]) / (vq[2] - vp[2]);
    return [p.map((v, k) => v + (q[k] - v) * t), vp.map((v, k) => v + (vq[k] - v) * t)];
  };
  if (va[2] < cam.near) [a, va] = cut(a, b, va, vb);
  else if (vb[2] < cam.near) [b, vb] = cut(b, a, vb, va);
  const screen = (v) => [cam.cx + v[0] * cam.fx / v[2], cam.cy - v[1] * cam.fy / v[2]];
  const A = screen(va), B = screen(vb), du = B[0] - A[0], dv = B[1] - A[1];
  // pixel: the size of a device pixel in original pixels, or 0 for the original's fixed width.
  const end = (depth) => {
    if (!pixel) return [0.5, 0];
    const wide = Math.min(1, LINE_WIDTH * cam.fx / depth), drawn = Math.max(wide, pixel);
    return [drawn / 2, wide < drawn ? -Math.max(wide / drawn, FAINTEST) : 0]; // negative: how solid
  };
  const [ha, sa] = end(va[2]), [hb, sb] = end(vb[2]);
  const flat = Math.abs(du) >= Math.abs(dv), sign = (flat ? du : dv) < 0 ? -1 : 1;
  // Corners as shifts: two at the start, two at the end, reaching half a pixel past each.
  const a1 = flat ? [-ha * sign, -ha] : [-ha, -ha * sign], a2 = flat ? [-ha * sign, ha] : [ha, -ha * sign];
  const b1 = flat ? [hb * sign, -hb] : [-hb, hb * sign], b2 = flat ? [hb * sign, hb] : [hb, hb * sign];
  const ba = bias - MARK_BIAS * va[2], bb = bias - MARK_BIAS * vb[2];
  // Keep every line clockwise on the screen, whichever way it runs.
  const turn = (B[0] + b1[0] - A[0] - a1[0]) * (B[1] + b2[1] - A[1] - a1[1]) - (B[1] + b1[1] - A[1] - a1[1]) * (B[0] + b2[0] - A[0] - a1[0]);
  const A1 = [a, ba, a1, sa], A2 = [a, ba, a2, sa], B1 = [b, bb, b1, sb], B2 = [b, bb, b2, sb];
  const order = turn >= 0 ? [A1, B1, B2, A1, B2, A2] : [A1, B2, B1, A1, A2, B2];
  for (const [p, w, shift, solid] of order) push(s, p[0], p[1], p[2], colour, w, shift[0], shift[1], solid);
}

function burstQuads(s, view, e, table) {
  const { CLEAR_SPRITE, BURST_PULL, CAMERA } = viewRules();
  const x = e.pos[0], y = -e.pos[1], z = -e.pos[2], depth = toView(view, x, y, z)[2];
  if (depth < CAMERA.near) return;
  const { w, h, px } = e.sprite, bias = -Math.min(BURST_PULL, depth - CAMERA.near) - MARK_BIAS * depth;
  for (let row = 0; row < h; row++) {
    for (let from = 0; from < w;) {
      const c = px[row * w + from];
      let to = from + 1;
      while (to < w && px[row * w + to] === c) to++;
      if (c !== CLEAR_SPRITE) {
        const l = from - w / 2, r = to - w / 2, t = row - h / 2, b = t + 1, colour = table[PALETTE_FROM + c];
        for (const [right, down] of [[l, t], [r, t], [r, b], [l, t], [r, b], [l, b]]) push(s, x, y, z, colour, bias, right, down);
      }
      from = to;
    }
  }
}

// Fills the stream. Returns the ranges to draw, in order, each as [first vertex, count]:
// flat (no depth test), solid, shadows and clouds (see-through).
function buildScene(data, state, options, stream) {
  const { CAMERA, GRID, groundReach, gridColour } = viewRules();
  const { mesh, dots, sprites, puffs } = visible(data, state, options.unlimited, CAMERA);
  const view = viewOf(state), table = colourTable(data, state.theatre);
  const colourAt = (l, i) => table[Math.round(l[i + 3])];
  stream.length = 0;
  const end = () => stream.length / STRIDE;
  const corner = (l, i) => push(stream, l[i], l[i + 1], l[i + 2], colourAt(l, i), l[i + 6], 0, 0, l[i + 4] > 0.5 ? 1 : 0);
  const triangle = (l, i) => { corner(l, i); corner(l, i + 7); corner(l, i + 14); };
  const lineAt = (l, i, pixel) => line(stream, view, [l[i], l[i + 1], l[i + 2]], [l[i + 7], l[i + 8], l[i + 9]], colourAt(l, i), l[i + 6], pixel);
  const pointAt = (l, i) => dot(stream, view, l[i], l[i + 1], l[i + 2], colourAt(l, i), 1, l[i + 6]);

  // Ground dots first, then the ground in its painting order over them.
  // The looks draw the ground dots further out and fade them.
  const near = groundReach(options.unlimited, state), reach = near && Math.max(near, options.clutterReach || 0);
  for (let x = Math.ceil((state.x - reach) / GRID) * GRID; x < state.x + reach; x += GRID) {
    for (let z = Math.ceil((state.z - reach) / GRID) * GRID; z < state.z + reach; z += GRID) {
      dot(stream, view, x, 0, -z, table[PALETTE_FROM + gridColour(state.theatre)], 1);
    }
  }
  const clutter = [0, end()];
  const flats = { tris: [mesh.ground, triangle, 3], lines: [mesh.groundLines, (l, i) => lineAt(l, i), 2], points: [mesh.groundPoints, pointAt, 1] };
  for (const run of mesh.runs) {
    const [list, add, per] = flats[run.kind];
    for (let v = run.first; v < run.first + run.count; v += per) add(list, v * 7);
  }
  const flat = [0, end()];

  // Cloud shapes arrive among the solid triangles; they are see-through and drawn last.
  // part: null for all of them, false for those that throw a shadow, true for the rest.
  const inPart = (list, i) => !!(mesh.unshadowed && mesh.unshadowed[list].some(([a, b]) => i >= a && i < b));
  const unseen = (list, i) => !!(mesh.shadowOnly && mesh.shadowOnly[list].some(([a, b]) => i >= a && i < b));
  const flying = (list, i) => !!(mesh.airborne && mesh.airborne[list].some(([a, b]) => i >= a && i < b));
  const solidTriangles = (wanted, part = null, hidden = false, air = null) => {
    for (let i = 0; i < mesh.solid.length; i += 21) {
      if (air !== null && flying('solid', i) !== air) continue;
      if (unseen('solid', i) !== hidden) continue;
      if (part !== null && inPart('solid', i) !== part) continue;
      const c = Math.round(mesh.solid[i + 3]);
      if ((c === SHADOW_COLOUR || c === CLOUD_COLOUR ? c : 0) === wanted) triangle(mesh.solid, i);
    }
  };
  // What throws shadows first (casters), then what does not.
  const lines = (part, air = null) => { for (let i = 0; i < mesh.lines.length; i += 14) if (!unseen('lines', i) && inPart('lines', i) === part && (air === null || flying('lines', i) === air)) lineAt(mesh.lines, i, options.linePixel || 0); };
  solidTriangles(0, null, true); // thrown with the casters, left out of the solid ones
  const seen = end();
  solidTriangles(0, false, false, true);
  lines(false, true);
  const grounded = end();
  solidTriangles(0, false, false, false);
  lines(false, false);
  const casting = end();
  solidTriangles(0, true);
  lines(true);
  for (let i = 0; i < mesh.points.length; i += 7) pointAt(mesh.points, i);
  for (const d of dots) dot(stream, view, d.pos[0], -d.pos[1], -d.pos[2], table[PALETTE_FROM + d.colour], d.big ? 2 : 1);
  const solid = [seen, end() - seen], casters = [flat[1], casting - flat[1]];
  const airCasters = [flat[1], grounded - flat[1]], groundCasters = [grounded, casting - grounded];
  // Explosions, one quad for each run of a colour in a row: apart, as they throw no shadows.
  let first = end();
  for (const e of sprites) burstQuads(stream, view, e, table);
  const bursts = [first, end() - first];
  first = end();
  for (let i = 0; i < mesh.shadows.length; i += 21) triangle(mesh.shadows, i);
  solidTriangles(SHADOW_COLOUR);
  const shadows = [first, end() - first];
  first = end();
  solidTriangles(CLOUD_COLOUR);
  return { view, puffs, clutter, flat, solid, casters, airCasters, groundCasters, bursts, shadows, clouds: [first, end() - first] };
}
if (typeof module !== 'undefined') module.exports = { buildScene, createStream, colourTable, projection, toPixels, viewOf, toView, STRIDE };
