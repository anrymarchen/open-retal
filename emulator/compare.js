'use strict';
// Compares the original with our picture of the same state.
// node compare.js name [fit]   reads capture/name.png and capture/name.json
// (from freeze.js), writes capture/name-cmp.png: original | ours | differences.
const fs = require('fs'), path = require('path');
const R = require('../tools/trial/retal');
const { grab } = require('./grab');
const { loadClassicData } = require('../src/classic/load');
const { renderFrame } = require('../src/classic/frame');
const { indexedPng } = require('../src/classic/indexed-png');

// Raw values of the running game to the renderer's state.
function stateFrom(raw, extra = {}) {
  const deg = (v) => v * 360 / 65536;
  return { theatre: 2, x: raw.x, z: raw.z, altitude: -raw.down, heading: (360 - deg(raw.heading)) % 360, pitch: deg(raw.pitch),
    bank: -deg(raw.bank), speed: raw.speed >> 3, wind: { west: raw.west || 0, south: raw.south || 0 }, ...extra };
}

function match(original, ours, hudMask) {
  const total = { world: [0, 0], hud: [0, 0], panel: [0, 0] };
  for (let i = 0; i < 64000; i++) {
    const region = i >= 112 * 320 ? 'panel' : hudMask[i] ? 'hud' : 'world';
    total[region][0] += original[i] === ours[i];
    total[region][1]++;
  }
  return Object.fromEntries(Object.entries(total).map(([k, [same, all]]) => [k, +(100 * same / all).toFixed(2)]));
}

function compare(data, name, options) {
  const file = (ext) => path.join(__dirname, 'capture', name + ext);
  const raw = JSON.parse(fs.readFileSync(file('.json'), 'utf8').split('\n')[0].replace(/}.*$/, '}'));
  const state = stateFrom(raw, fs.existsSync(file('.extra.json')) ? JSON.parse(fs.readFileSync(file('.extra.json'), 'utf8')) : {});
  const ours = renderFrame(data, state, options);
  const original = grab(file('.png'), ours.palette).pixels;
  return { state, ours, original, result: match(original, ours.pixels, ours.hudMask) };
}

module.exports = { stateFrom, match, compare };

if (require.main === module) {
  const data = loadClassicData(require('../tools/trial/files').openPlayerGame(path.join(__dirname, '..')).game);
  for (const name of process.argv.slice(2)) {
    const { ours, original, result } = compare(data, name);
    const sheet = new Uint8Array(968 * 200).fill(10);
    for (let y = 0; y < 200; y++) {
      for (let x = 0; x < 320; x++) {
        const a = original[y * 320 + x], b = ours.pixels[y * 320 + x];
        sheet[y * 968 + x] = a; sheet[y * 968 + 324 + x] = b; sheet[y * 968 + 648 + x] = a === b ? 0 : 10;
      }
    }
    fs.writeFileSync(path.join(__dirname, 'capture', name + '-cmp.png'), indexedPng(sheet, ours.palette, 2, 2, 968, 200));
    console.log(name, JSON.stringify(result));
  }
}
