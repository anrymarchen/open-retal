'use strict';
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs'), os = require('os'), path = require('path');
const { locate, openPlayerGame, loadOverrides } = require('./files');
const { encodePng } = require('./png');

// A made-up project folder, removed afterwards.
function project(t, files) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'openretal-files-'));
  t.after(() => fs.rmSync(root, { recursive: true, force: true }));
  for (const [name, data] of Object.entries(files)) {
    fs.mkdirSync(path.dirname(path.join(root, name)), { recursive: true });
    fs.writeFileSync(path.join(root, name), data);
  }
  return root;
}
const set = (folder) => ({ [`${folder}/X.EXE`]: 'no', [`${folder}/retal.00`]: 'no', [`${folder}/RETAL.01`]: 'no' });
const png = (w, h) => encodePng(w, h, new Uint8Array(w * h * 4));

test('game/ is read before game-data/, and only when it is complete', (t) => {
  assert.strictEqual(path.basename(locate(project(t, { ...set('game'), ...set('game-data') })).dir), 'game');
  const part = locate(project(t, { 'game/X.EXE': 'no', ...set('game-data') }));
  assert.strictEqual(path.basename(part.dir), 'game-data');
  assert.match(part.notes[0], /RETAL\.00, RETAL\.01 missing/);
});

test('missing and unreadable files are reported plainly', (t) => {
  assert.throws(() => openPlayerGame(project(t, {})), /not found.*game\/ folder/);
  assert.throws(() => openPlayerGame(project(t, set('game'))), /another version/);
});

test('a cockpit replacement of a whole multiple is taken, anything else is refused with a reason', (t) => {
  const good = loadOverrides(project(t, { 'override/gfx/retal00-08.png': png(1280, 352), 'override/gfx/README.txt': 'x' }));
  assert.deepStrictEqual(good.gfx.cockpit.scale, [4, 4]);
  assert.deepStrictEqual(good.notes, []);
  const bad = loadOverrides(project(t, { 'override/gfx/retal00-08.png': png(321, 88), 'override/gfx/retal00-02.png': png(320, 200), 'override/gfx/a.png': 'x', 'override/music/retal00-00.ogg': 'x' }));
  assert.deepStrictEqual(bad.gfx, {});
  assert.strictEqual(bad.notes.length, 4);
  assert.match(bad.notes.join(' '), /321x88/);
  assert.match(loadOverrides(project(t, { 'override/gfx/retal00-08.png': 'not a picture' })).notes[0], /not a PNG/);
});
