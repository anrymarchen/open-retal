'use strict';
// Draws the world view to a PNG without a browser, to compare with the original.
// node tools/trial/shot.js out.png "theatre x z height heading [pitch]" ...
// (theatre 0-3; x and z as in the running game, see docs/world-and-models.md; pitch up positive; three views a row)
const fs = require('fs'), path = require('path');
const { encodePng } = require('./png');
const { buildMesh } = require('./mesh');
const W = 480, H = 270; // the part of a 480x360 screen above the cockpit
const HORIZON = 106, CENTRE = 94, FOCAL = 410; // rows and focal length (about 61 degrees across), fitted to screenshots of the original

function draw(source, theatre, x, z, height, heading, pitch = 0) {
  const data = structuredClone(source);
  for (const t of data.theatres) for (const q of [...t.scenery.map((o) => o.pos), ...t.clouds]) {
    // File to game coordinates (half a map further), taking the copy nearest to the eye.
    for (const [k, at] of [[0, x], [2, z]]) q[k] = at + ((((q[k] + 32768 - at + 32768) % 65536) + 65536) % 65536) - 32768;
  }
  const tilt = pitch * Math.PI / 180, ct = Math.cos(tilt), st = Math.sin(tilt);
  const horizon = pitch ? CENTRE + FOCAL * Math.tan(tilt) : HORIZON;
  const m = buildMesh(data, theatre, -1), col = data.colours[theatre];
  const px = new Uint8Array(W * H * 4), depth = new Float32Array(W * H).fill(Infinity);
  for (let i = 0; i < W * H; i++) px.set([...(i < horizon * W ? col[data.skyColour] : col[data.groundColour]), 255], 4 * i);
  const a = heading * Math.PI / 180, s = Math.sin(a), c = Math.cos(a), NEAR = 8;
  const view = (l, i) => { const dx = l[i] - x, dz = -l[i + 2] - z; const up = l[i + 1] - height, on = dx * s + dz * c; return [dx * c - dz * s, up * ct - on * st, on * ct + up * st]; };
  const poly = (pts, rgb, useDepth, checker) => {
    const clip = [];
    pts.forEach((p, i) => { const q = pts[(i + 1) % pts.length];
      if (p[2] >= NEAR) clip.push(p);
      if ((p[2] >= NEAR) !== (q[2] >= NEAR)) { const t = (NEAR - p[2]) / (q[2] - p[2]); clip.push(p.map((v, k) => v + (q[k] - v) * t)); } });
    const sc = clip.map((p) => [W / 2 + p[0] * FOCAL / p[2], (pitch ? CENTRE : HORIZON) - p[1] * FOCAL / p[2], 1 / p[2]]);
    for (let i = 2; i < sc.length; i++) {
      const [A, B, C] = [sc[0], sc[i - 1], sc[i]];
      const area = (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]);
      if (area <= 0) continue; // facing sides only
      const y0 = Math.max(0, Math.floor(Math.min(A[1], B[1], C[1]))), y1 = Math.min(H - 1, Math.max(A[1], B[1], C[1]));
      const x0 = Math.max(0, Math.floor(Math.min(A[0], B[0], C[0]))), x1 = Math.min(W - 1, Math.max(A[0], B[0], C[0]));
      for (let py = y0; py <= y1; py++) for (let qx = x0; qx <= x1; qx++) {
        const X = qx + 0.5, Y = py + 0.5;
        const wb = ((X - A[0]) * (C[1] - A[1]) - (Y - A[1]) * (C[0] - A[0])) / area;
        const wc = ((B[0] - A[0]) * (Y - A[1]) - (B[1] - A[1]) * (X - A[0])) / area;
        if (wb < 0 || wc < 0 || wb + wc > 1) continue;
        const o = py * W + qx, d = 1 / (A[2] + wb * (B[2] - A[2]) + wc * (C[2] - A[2]));
        if (useDepth) { if (d >= depth[o]) continue; if (!checker) depth[o] = d; }
        if (checker && (qx + py) % 2) continue;
        px.set(rgb, 4 * o);
      }
    }
  };
  const list = (l, from, n, useDepth, checker) => { for (let i = from * 7; i < (from + n) * 7; i += 21) {
    poly([0, 7, 14].map((k) => view(l, i + k)), [l[i + 3] * 255, l[i + 4] * 255, l[i + 5] * 255], useDepth, checker); } };
  for (const r of m.runs) if (r.kind === 'tris') list(m.ground, r.first, r.count, false, false);
  list(m.solid, 0, m.solid.length / 7, true, false);
  list(m.shadows, 0, m.shadows.length / 7, true, true);
  list(m.clouds, 0, m.clouds.length / 7, true, true);
  return px;
}

const html = fs.readFileSync(path.join(__dirname, '../../build/trial/world.html'), 'utf8');
const from = html.indexOf('{', html.search(/const data = /));
const data = JSON.parse(html.slice(from, html.indexOf('\n', from)).replace(/;\s*$/, '').replace(/;?<\/script>.*$/, ''));
const shots = process.argv.slice(3).map((v) => draw(data, ...v.split(' ').map(Number)));
const across = Math.min(3, shots.length), rows = Math.ceil(shots.length / across);
const out = new Uint8Array(W * across * H * rows * 4);
shots.forEach((px, i) => { for (let y = 0; y < H; y++) out.set(px.subarray(y * W * 4, (y + 1) * W * 4), 4 * ((Math.floor(i / across) * H + y) * W * across + (i % across) * W)); });
fs.writeFileSync(process.argv[2], encodePng(W * across, H * rows, Buffer.from(out)));
