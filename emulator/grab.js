'use strict';
// Turns a screenshot of the original (the 320x200 picture stretched to 960x720)
// into exact palette indexes.  node grab.js shot.png [theatre 0-3] [out.png]
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const R = require('../tools/trial/retal');
const { indexedPng } = require('../src/classic/indexed-png');

// 8-bit RGB or RGBA PNG without interlacing, which is what emu.ps1 writes.
function readPng(file) {
  const b = fs.readFileSync(file);
  let w, h, n, data = [];
  for (let p = 8; p < b.length;) {
    const len = b.readUInt32BE(p), type = b.toString('latin1', p + 4, p + 8), d = b.subarray(p + 8, p + 8 + len);
    if (type === 'IHDR') { w = d.readUInt32BE(0); h = d.readUInt32BE(4); n = { 2: 3, 6: 4 }[d[9]]; if (d[8] !== 8 || !n || d[12]) throw new Error('unsupported PNG'); }
    if (type === 'IDAT') data.push(d);
    p += 12 + len;
  }
  const raw = zlib.inflateSync(Buffer.concat(data)), line = w * n, px = Buffer.alloc(line * h);
  for (let y = 0; y < h; y++) {
    const filter = raw[y * (line + 1)];
    for (let x = 0; x < line; x++) {
      const at = y * line + x;
      const a = x >= n ? px[at - n] : 0, up = y ? px[at - line] : 0, c = y && x >= n ? px[at - line - n] : 0;
      const pa = Math.abs(up - c), pb = Math.abs(a - c), pc = Math.abs(a + up - 2 * c);
      const add = [0, a, up, (a + up) >> 1, pa <= pb && pa <= pc ? a : pb <= pc ? up : c][filter];
      px[at] = raw[y * (line + 1) + 1 + x] + add;
    }
  }
  return { w, h, n, px };
}

// Sample the middle of every original pixel and take the nearest palette entry.
// DOSBox adjusts the picture a little; these are (palette level, shown level) pairs seen in screenshots.
const SHOWN = [[0, 0], [53, 44], [79, 71], [96, 93], [128, 130], [165, 171], [180, 190], [213, 230], [250, 255], [255, 255]];
const shown = (v) => { const i = SHOWN.findIndex((p) => p[0] >= v); if (i <= 0) return v; const [a, b] = [SHOWN[i - 1], SHOWN[i]]; return a[1] + (v - a[0]) * (b[1] - a[1]) / (b[0] - a[0]); };
function grab(file, palette) {
  const seenAs = palette.map((c) => c.map(shown));
  const img = readPng(file), out = new Uint8Array(64000);
  let worst = 0;
  for (let y = 0; y < 200; y++) for (let x = 0; x < 320; x++) {
    const o = (Math.floor((y + 0.5) * img.h / 200) * img.w + Math.floor((x + 0.5) * img.w / 320)) * img.n;
    let best = 1e9;
    seenAs.forEach((c, i) => { const d = (c[0] - img.px[o]) ** 2 + (c[1] - img.px[o + 1]) ** 2 + (c[2] - img.px[o + 2]) ** 2; if (d < best) { best = d; out[y * 320 + x] = i; } });
    worst = Math.max(worst, best);
  }
  return { pixels: out, worst: Math.sqrt(worst), img };
}

const flightPalette = (theatre) => require('../tools/trial/files').openPlayerGame(path.join(__dirname, '..')).game.palettes.flight(theatre);
module.exports = { readPng, grab, flightPalette };

if (require.main === module) {
  const [file, theatre = 2, out] = process.argv.slice(2);
  const palette = flightPalette(+theatre), g = grab(file, palette);
  if (out) fs.writeFileSync(out, indexedPng(g.pixels, palette, 3, 3));
  const seen = {};
  for (let i = 0; i < 64000; i++) {
    const x = i % 320, y = Math.floor(i / 320);
    const o = (Math.floor((y + 0.5) * 3.6) * g.img.w + 3 * x + 1) * g.img.n;
    const k = `${g.pixels[i]}:${g.img.px[o]},${g.img.px[o + 1]},${g.img.px[o + 2]}`;
    seen[k] = (seen[k] || 0) + 1;
  }
  console.log('worst distance', g.worst.toFixed(1), 'palette', palette.map((c, i) => `${i}=${c}`).join(' '));
  console.log(Object.entries(seen).sort((a, b) => b[1] - a[1]).slice(0, 24).join(' | '));
}
