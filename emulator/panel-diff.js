// Where the panel of a screenshot differs from the cockpit art alone.
const fs = require('fs');
const R = require('../tools/trial/retal');
const { grab, flightPalette } = require('./grab');
const { indexedPng } = require('../src/classic/indexed-png');
const g = require('../tools/trial/files').openPlayerGame(__dirname + '/..').game, art = R.decodePlanar(g.resource(0, 8), 320, 88);
const pal = flightPalette(2), [a, b, out] = process.argv.slice(2);
const p = grab(a, pal).pixels.subarray(112 * 320), q = grab(b, pal).pixels.subarray(112 * 320);
const img = new Uint8Array(320 * 88 * 3);
for (let i = 0; i < 320 * 88; i++) { img[i] = art[i]; img[320 * 88 + i] = p[i]; img[640 * 88 + i] = p[i] !== art[i] ? p[i] === 0 ? 13 : p[i] : q[i] !== p[i] ? 14 : 0; }
fs.writeFileSync(out, indexedPng(img, pal, 4, 4, 320, 264));
