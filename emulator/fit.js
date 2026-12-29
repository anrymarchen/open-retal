'use strict';
// Tries renderer settings against the captured poses and reports the world match.
// node fit.js '{"seeParity":0}' '{"detail":2}' ...   (each on top of the defaults)
const path = require('path');
const R = require('../tools/trial/retal');
const { loadClassicData } = require('../src/classic/load');
const { compare } = require('./compare');
const data = loadClassicData(require('../tools/trial/files').openPlayerGame(path.join(__dirname, '..')).game);
for (const set of process.argv.slice(2)) {
  const camera = JSON.parse(set);
  console.log(set, ['pA', 'pB', 'pC', 'pD', 'pF'].map((n) => compare(data, n, { camera }).result.world).join(' '));
}
