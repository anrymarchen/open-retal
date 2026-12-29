'use strict';
// No sentence of the original may be kept in the repository. With the player's game at hand,
// the words read from it (classic/text.js) are looked for in every tracked file.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs'), path = require('path');
const { execFileSync } = require('child_process');
const R = require('./retal');
const { loadTexts } = require('../../src/classic/text');
const { words, topGuns } = require('../../src/menu/load');

const root = path.join(__dirname, '../..');
const player = require('./files').locate(root);

test('no file holds a sentence of the game', { skip: !player && 'no game files' }, () => {
  // Three words or more: shorter ones are ordinary words any game might use.
  const img = R.openGame(player.dir, player.files).img;
  const all = [...Object.values(loadTexts(img)), ...Object.values(words(img)).flat(), ...topGuns(img).map((p) => p.name)];
  const sentences = all.filter((s) => s.split(/[ =]+/).filter(Boolean).length >= 3);
  assert.ok(sentences.length > 5);
  const files = execFileSync('git', ['ls-files', '--cached', '--others', '--exclude-standard'], { cwd: root, encoding: 'utf8' }).split('\n').filter(Boolean);
  const found = [];
  for (const file of files) {
    const text = fs.readFileSync(path.join(root, file), 'utf8').toUpperCase();
    for (const s of sentences) if (text.includes(s.toUpperCase())) found.push(`${file} holds line ${sentences.indexOf(s)}`);
  }
  assert.deepStrictEqual(found, []);
});
