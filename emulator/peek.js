// node peek.js shot.png x y w h : prints palette indexes of a part of a grabbed screenshot
const { grab, flightPalette } = require('./grab');
const [f, x, y, w, h] = process.argv.slice(2);
const p = grab(f, flightPalette(2)).pixels;
for (let r = +y; r < +y + +h; r++) console.log(String(r).padStart(3), [...p.subarray(r * 320 + +x, r * 320 + +x + +w)].map((v) => v.toString(16)).join(''));
