'use strict';
// Where the player's own files are (game/, then game-data/) and what they have put in override/.
// Node only, read-only.
const fs = require('fs'), path = require('path'), crypto = require('crypto');
const R = require('./retal');
const { loadTables } = require('../../src/flight/core');

const NEEDED = ['X.EXE', 'RETAL.00', 'RETAL.01'];
const FOLDERS = ['game', 'game-data'];
const TESTED_EXE = '61d2105a408f21f7779b61977cb3ee5ec27ec1e8dbc254feff4030475503f951';

// Needed name -> the file's path in dir, whatever its case.
function present(dir) {
  let names = [];
  try { names = fs.readdirSync(dir); } catch { /* no folder */ }
  const found = {};
  for (const need of NEEDED) {
    const name = names.find((n) => n.toUpperCase() === need);
    if (name) found[need] = path.join(dir, name);
  }
  return found;
}

// The first folder holding all three: { dir, files, notes }; null if none does.
function locate(root) {
  const notes = [];
  for (const folder of FOLDERS) {
    const dir = path.join(root, folder), files = present(dir), have = Object.keys(files);
    if (have.length === NEEDED.length) return { dir, files, notes };
    if (have.length) notes.push(`${folder}/ has only ${have.join(', ')}: ${NEEDED.filter((n) => !files[n]).join(', ')} missing, so it is not used.`);
  }
  return null;
}

// The player's game, ready to read. Throws with a plain message when it is missing or another version.
function openPlayerGame(root) {
  const found = locate(root);
  if (!found) {
    const partly = FOLDERS.map((f) => Object.keys(present(path.join(root, f)))).some((have) => have.length);
    throw new Error(`Game files not found${partly ? ' (some are there, not all)' : ''}. Put ${NEEDED.join(', ')} from your own copy of the original game in the game/ folder.`);
  }
  const exe = fs.readFileSync(found.files['X.EXE']);
  const tested = crypto.createHash('sha256').update(exe).digest('hex') === TESTED_EXE;
  if (!tested) found.notes.push('X.EXE differs from the version this port was tested with; some things may be wrong.');
  try {
    const game = R.openGame(found.dir, found.files);
    loadTables(exe); // fails early on a version with other tables
    return { game, exe, dir: found.dir, notes: found.notes };
  } catch (error) {
    throw new Error(`The files in ${path.basename(found.dir)}/ are another version of the original game, or damaged; this port cannot read them. (${error.message})`);
  }
}

// ---- override/ --------------------------------------------------------------
const MAX_BYTES = 8 << 20, MAX_SCALE = 8;
// Picture resources that can be replaced: name -> the sizes of the original (a PNG may be any
// whole multiple of one, across and down separately).
const GFX = {
  'retal00-08': { what: 'cockpit', sizes: [[320, 276], [320, 88]] }, // the sheet, or the panel alone
  // The full screen pictures of the menu.
  ...Object.fromEntries(['00-01', '00-04', '00-05', '00-06', '00-07', '01-04', '01-05', '01-06', '01-07']
    .map((n) => [`retal${n}`, { what: `retal${n}`, sizes: [[320, 200]] }])),
};
const PNG_HEAD = Buffer.from('89504e470d0a1a0a0000000d49484452', 'hex');

// { width, height } from a PNG's first chunk, or null.
function pngSize(bytes) {
  if (bytes.length < 33 || !bytes.subarray(0, 16).equals(PNG_HEAD)) return null;
  return { width: bytes.readUInt32BE(16), height: bytes.readUInt32BE(20) };
}

// { gfx: { cockpit: { file, width, height, scale: [across, down], png (base64) } }, notes }.
// A file that cannot be used is left out, with a note saying why.
function loadOverrides(root) {
  const gfx = {}, notes = [];
  const list = (kind) => {
    try {
      return fs.readdirSync(path.join(root, 'override', kind), { withFileTypes: true })
        .filter((e) => !/^readme\.txt$/i.test(e.name) && !e.name.startsWith('.'));
    } catch { return []; }
  };
  for (const entry of list('gfx')) {
    const file = `override/gfx/${entry.name}`, skip = (why) => notes.push(`${file} not used, the original is shown: ${why}.`);
    const match = /^(retal0[01]-\d\d)\.png$/i.exec(entry.name), spec = match && GFX[match[1].toLowerCase()];
    if (!match || !entry.isFile()) { skip('the name is not retalAA-NN.png (see docs/override.md)'); continue; }
    if (!spec) { skip('replacing this picture is not supported yet'); continue; }
    let bytes;
    try {
      const full = path.join(root, 'override', 'gfx', entry.name);
      if (fs.statSync(full).size > MAX_BYTES) { skip('it is larger than 8 MB'); continue; }
      bytes = fs.readFileSync(full);
    } catch { skip('it cannot be read'); continue; }
    const size = pngSize(bytes);
    if (!size) { skip('it is not a PNG file'); continue; }
    const whole = (n) => Number.isInteger(n) && n >= 1 && n <= MAX_SCALE;
    const base = spec.sizes.find(([w, h]) => whole(size.width / w) && whole(size.height / h));
    if (!base) {
      skip(`it is ${size.width}x${size.height}; it must be ${spec.sizes.map((s) => s.join('x')).join(' or ')} times 1 to ${MAX_SCALE}`);
      continue;
    }
    gfx[spec.what] = { file, ...size, scale: [size.width / base[0], size.height / base[1]], png: bytes.toString('base64') };
  }
  for (const kind of ['sound', 'music', 'models', 'text']) {
    for (const entry of list(kind)) notes.push(`override/${kind}/${entry.name} not used: replacing ${kind} is not supported yet.`);
  }
  return { gfx, notes };
}

module.exports = { NEEDED, locate, openPlayerGame, pngSize, loadOverrides };
