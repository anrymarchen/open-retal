'use strict';
// Reader for the original's X.EXE and RETAL.00/01. Read-only.
// Everything inside X.EXE is located by content, never by fixed address.
const fs = require('fs');
const path = require('path');

class FormatError extends Error {}
const fail = (msg) => { throw new FormatError(msg); };
const need = (buf, at, n, what) => {
  if (at < 0 || n < 0 || at + n > buf.length) fail(`${what}: ${n} bytes at ${at} is outside ${buf.length} bytes`);
};
const u24 = (b, at) => b[at] | (b[at + 1] << 8) | (b[at + 2] << 16);

function loadImage(exe) {
  if (exe.length < 32 || exe.toString('latin1', 0, 2) !== 'MZ') fail('X.EXE: not an MZ program');
  const header = exe.readUInt16LE(8) * 16;
  need(exe, header, 1, 'X.EXE header');
  return exe.subarray(header);
}

function find(img, pattern, what) {           // pattern: hex bytes, ?? = any
  const p = pattern.split(' ').map((h) => (h === '??' ? -1 : parseInt(h, 16)));
  for (let i = 0; i + p.length <= img.length; i++) {
    if (p.every((v, k) => v < 0 || img[i + k] === v)) return i;
  }
  return fail(`X.EXE: ${what} not found`);
}

// The directory is a run of 4-byte entries (24-bit offset, type) that starts
// at offset 0 and ends with a sentinel equal to the archive's size.
function findDirectory(img, fileSize) {
  for (let end = 4; end + 4 <= img.length; end++) {
    if (u24(img, end) !== fileSize) continue;
    let at = end;
    while (at >= 4 && u24(img, at - 4) < u24(img, at)) at -= 4;
    if (u24(img, at) !== 0 || end - at < 8) continue;
    const entries = [];
    for (let p = at; p < end; p += 4) {
      entries.push({ offset: u24(img, p), type: img[p + 3], packed: u24(img, p + 4) - u24(img, p) });
    }
    return entries;
  }
  return fail(`no directory in X.EXE ends at file size ${fileSize}`);
}

// RLE, escape 0x26: 26 00 = literal 26; 26 n v = (n&7F)+2 times v;
// 26 n with bit 7 set = that many copies of the last run value.
function decompress(src, limit = 1 << 20) {
  const out = [];
  let last = 0;
  for (let i = 0; i < src.length;) {
    let value = src[i++];
    let count = 1;
    if (value === 0x26) {
      if (i >= src.length) fail('RLE: data ends after escape byte');
      const n = src[i++];
      if (n !== 0) {
        count = (n & 0x7f) + 2;
        if (!(n & 0x80)) {
          if (i >= src.length) fail('RLE: data ends before run value');
          last = src[i++];
        }
        value = last;
      }
    }
    if (out.length + count > limit) fail(`RLE: output exceeds ${limit} bytes`);
    while (count--) out.push(value);
  }
  return Buffer.from(out);
}

// Four bytes hold the four bit planes of eight pixels, MSB first.
function decodePlanar(data, width, height, offset = 0) {
  if (width % 8 || width <= 0 || height <= 0) fail(`image: bad size ${width}x${height}`);
  need(data, offset, (width / 2) * height, 'image');
  const px = new Uint8Array(width * height);
  for (let i = 0; i < px.length; i++) {
    const group = offset + (i >> 3) * 4;
    const bit = 7 - (i & 7);
    for (let plane = 0; plane < 4; plane++) px[i] |= ((data[group + plane] >> bit) & 1) << plane;
  }
  return px;
}

// Palettes: 64 bytes each (16 x RGB, then 16 EGA numbers), numbered from 1.
function findPalettes(img) {
  const code = find(img, 'bf ?? ?? 8b f7 03 f0 b9 20 00', 'palette loader');
  const table = img.readUInt16LE(code + 1);
  const palette = (n) => {
    need(img, table + 64 * n, 64, `palette ${n}`);
    return Array.from({ length: 16 }, (_, i) => [...img.subarray(table + 64 * n + 3 * i, table + 64 * n + 3 * i + 3)]);
  };
  // The flight palette is a base palette plus 3 colours per theatre.
  const flight = (theatre = 0) => {
    const at = find(img, 'b0 14 f6 26 ?? ?? be ?? ?? 03 f0 bd ?? ?? b9 ?? 00 ba', 'flight palette code');
    const colours = img.readUInt16LE(at + 7) + 20 * theatre;
    const slots = img.readUInt16LE(at + 12);
    const count = img[at + 15];
    const base = (img.readUInt16LE(at + 18) - table) / 64;
    if (!Number.isInteger(base) || base < 1 || base > 16) fail('flight palette: bad base palette');
    const out = palette(base);
    for (let k = 0; k < count; k++) {
      need(img, colours + 4 * k, 4, 'theatre colour');
      need(img, slots + k, 1, 'theatre slot');
      if (img[slots + k] < 16) out[img[slots + k]] = [...img.subarray(colours + 4 * k, colours + 4 * k + 3)];
    }
    return out;
  };
  return { palette, flight };
}

// Face colour byte -> pair of palette indices (a two-colour dither).
function findFaceColours(img) {
  const code = find(img, '52 56 53 bf ?? ?? 8e 06', 'face colour code');
  const at = 0x10000 + img.readUInt16LE(code + 4);   // table is in the second 64 KiB
  need(img, at, 68, 'face colour table');
  if (img.toString('hex', at + 2, at + 12) !== '0d0d09090b0b08080303') fail('face colour table: unexpected contents');
  return Array.from({ length: 34 }, (_, i) => [img[at + 2 * i], img[at + 2 * i + 1]]);
}

// ---- 3D models -------------------------------------------------------------
// count-1, vertices (3 x int16), primitives ... 00. Vertex references are
// words holding vertex number * 6.
const FIXED = { // marker: [size, corners, first reference, colour offset]
  0x04: [8, 3, 2, 1], 0x24: [8, 3, 2, 1], 0x28: [10, 4, 2, 1], 0x1c: [6, 2, 2, 1], 0x20: [6, 1, 2, 1],
};

// A primitive list is a small program, drawn in order (painter's algorithm):
// 14 = branch on whether a triangle faces the viewer (offset relative to the
// offset word), 08 = jump, 00 = end. 0C (always followed by an 08) is not
// understood; the jump behind it is checked but not taken. parseModel checks every reachable path and keeps the program in
// `code` (keyed by position); `faces` is the union of all drawable primitives.
function parseModel(data, start, { allowEmpty = false } = {}) {
  need(data, start, 1, 'model');
  const nv = data[start] + 1;
  const entry = start + 1 + 6 * nv;
  need(data, start + 1, 6 * nv + 1, 'model vertices');
  const verts = Array.from({ length: nv }, (_, i) => [0, 2, 4].map((c) => data.readInt16LE(start + 1 + 6 * i + c)));
  const faces = [];
  const code = {};
  const todo = [entry];
  let end = entry;
  while (todo.length) {
    const q = todo.pop();
    if (code[q]) continue;
    need(data, q, 1, 'primitive');
    const marker = data[q];
    let size = 1;
    let op;
    const refs = (at, count) => Array.from({ length: count }, (_, i) => {
      const r = data.readUInt16LE(at + 2 * i);
      if (r % 6 || r / 6 >= nv) fail(`bad vertex reference ${r} at ${q}`);
      return r / 6;
    });
    if (marker === 0x00) {
      op = {};
    } else if (marker === 0x08) {      // jump, relative to its own position
      need(data, q, 3, 'jump');
      size = 3;
      const step = data.readUInt16LE(q + 1);
      if (!step) fail(`jump to itself at ${q}`);
      op = { next: q + step };
    } else if (marker === 0x0c) {      // purpose unknown
      need(data, q, 7, 'branch');
      if (data[q + 4] !== 0x08) fail(`unknown branch form at ${q}`);
      size = 7;
      op = { next: q + 7, also: q + 4 };
    } else if (marker === 0x14) {
      need(data, q, 9, 'facing test');
      size = 9;
      op = { test: refs(q + 1, 3), next: q + 9, branch: q + 7 + data.readUInt16LE(q + 7) };
    } else {
      let spec = FIXED[marker];
      if (marker === 0x2c) {
        need(data, q, 3, 'polygon');
        const n = data[q + 1];
        if (n < 3 || n > 16) fail(`polygon with ${n} corners at ${q}`);
        spec = [3 + 2 * n, n, 3, 2];
      }
      if (!spec) fail(`unknown primitive 0x${marker.toString(16)} at ${q}`);
      const [len, corners, ref, colour] = spec;
      need(data, q, len, 'primitive');
      size = len;
      const face = { c: data[q + colour], v: refs(q + ref, corners) };
      if (marker === 0x20) face.size = data.readUInt16LE(q + 4); // a ball around one point
      faces.push(face);
      op = { face, next: q + len };
    }
    code[q] = op;
    end = Math.max(end, q + size);
    if (op.next !== undefined) todo.push(op.next);
    for (const other of [op.also, op.branch]) if (other !== undefined) todo.push(other);
  }
  if (!faces.length && !allowEmpty) fail(`model at ${start} has no faces`);
  return { offset: start, end, entry, verts, faces, code };
}

// The library's object headers are not decoded, so scan for what parses.
function scanModels(data) {
  const models = [];
  for (let p = 0; p < data.length;) {
    let m = null;
    try {
      m = parseModel(data, p);
    } catch (e) {
      if (!(e instanceof FormatError)) throw e;
    }
    const sane = m && m.verts.length >= 4 && m.faces.length >= 3
      && m.verts.every((v) => v.every((c) => Math.abs(c) <= 20000))
      && m.faces.every((f) => f.c < 34);
    if (sane) { models.push(m); p = m.end; } else p++;
  }
  return models;
}

function openGame(dir, files = {}) { // files: name -> path, where the case differs
  const read = (name) => fs.readFileSync(files[name] || path.join(dir, name));
  const img = loadImage(read('X.EXE'));
  const archives = ['RETAL.00', 'RETAL.01'].map((name) => {
    const bytes = read(name);
    return { name, bytes, entries: findDirectory(img, bytes.length) };
  });
  const resource = (a, i) => {
    const e = archives[a] && archives[a].entries[i];
    if (!e) fail(`no resource (${a},${i})`);
    need(archives[a].bytes, e.offset, e.packed, `resource (${a},${i})`);
    return decompress(archives[a].bytes.subarray(e.offset, e.offset + e.packed));
  };
  return { dir, img, archives, resource, palettes: findPalettes(img), faceColours: findFaceColours(img) };
}

module.exports = {
  FormatError, loadImage, findDirectory, decompress, decodePlanar, findPalettes, findFaceColours,
  parseModel, scanModels, openGame,
};
