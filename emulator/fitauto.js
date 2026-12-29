'use strict';
// Coordinate search of the projection constants against the captured poses.
const path = require('path');
const R = require('../tools/trial/retal');
const { loadClassicData } = require('../src/classic/load');
const { compare } = require('./compare');
const { CAMERA } = require('../src/classic/world');
const data = loadClassicData(require('../tools/trial/files').openPlayerGame(path.join(__dirname, '..')).game);
const score = (camera) => ['pB', 'pC', 'pD', 'pF', 'pA'].reduce((s, n) => s + compare(data, n, { camera }).result.world, 0) / 5;
let cam = { ...CAMERA, parity: 0 }, best = score(cam);
const steps = { fx: [8, 2], fy: [8, 2], cx: [0.5], cy: [0.5], eye: [8, 2], detail: [2, 1, 0.5], seeParity: [1] };
const start = Date.now();
for (let round = 0; round < 4 && Date.now() - start < 250000; round++) {
  for (const [k, list] of Object.entries(steps)) {
    for (const st of list) for (const d of [st, -st]) {
      if (Date.now() - start > 500000) break;
      const v = k === 'seeParity' ? 1 - cam[k] : cam[k] + d;
      const s = score({ ...cam, [k]: v });
      if (s > best + 0.005) { best = s; cam = { ...cam, [k]: v }; }
    }
  }
  console.log(round, best.toFixed(2), JSON.stringify(cam));
}
