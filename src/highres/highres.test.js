'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { buildScene, createStream, colourTable, toPixels, viewOf, toView, STRIDE } = require('./scene');
const { drawOverlay, overlayRgba, CLEAR } = require('./overlay');
const { renderFrame } = require('../classic/frame');

const sprite = (w, h, v = 0) => ({ w, h, px: new Uint8Array(w * h).fill(v) });
function synthetic(scenery = []) {
  const faceColours = Array.from({ length: 34 }, (_, i) => [i & 15, i & 15]);
  faceColours[1] = [1, 2];
  const models = [
    { verts: [[0, -100, 0]], faces: [{ v: [0], c: 5 }] },                        // 0: a point
    { verts: [[-200, -100, 0], [200, -100, 0]], faces: [{ v: [0, 1], c: 5 }] },  // 1: a level line
    { verts: [[0, 0, 0], [0, -300, 0]], faces: [{ v: [0, 1], c: 5 }] },          // 2: an upright line
  ];
  return {
    theatres: [{ name: 't', scenery, clouds: [] }],
    models, scenery: [...models.map((_, i) => ({ levels: [[9000, i]] })), { levels: [[0, null, 7]] }, { levels: [] }],
    cloud: { levels: [] }, faceColours,
    palettes: [Array.from({ length: 16 }, (_, i) => [i * 10, i * 10 + 1, i * 10 + 2])],
    font: {}, cockpit: sprite(320, 88, 7), screens: sprite(64, 416), maps: [{ w: 144, px: new Uint8Array(144 * 320).fill(9) }],
    cornerLeft: sprite(8, 9, 3), cornerRight: sprite(8, 9, 3), hudBar: sprite(144, 8, 3),
  };
}
const state = { theatre: 0, x: 0, z: 0, altitude: 500, heading: 0, pitch: 0, bank: 0, speed: 400 };
const at = (x, z) => [x - 32768, 0, z - 32768]; // a game position as the files store it
const close = (a, b, slack = 0.01) => assert.ok(Math.abs(a - b) < slack, `${a} != ${b}`);

test('a known point lands where the 320x200 projection puts it, scaled', () => {
  const view = viewOf({ ...state, heading: 30, pitch: -5, bank: 20 });
  const p = toView(view, 900, 0, -2500);
  const u = 160 + 256 * p[0] / p[2], v = 56 - 256 * p[1] / p[2];
  for (const [w, h] of [[320, 112], [1280, 560], [1920, 672]]) {
    const [x, y] = toPixels(p, w, h);
    close(x, u * w / 320); close(y, v * h / 112);
  }
});

test('a surface colour is the average of its two dither colours', () => {
  const data = synthetic(), table = colourTable(data, 0);
  close(table[1][0] * 255, 15); close(table[1][1] * 255, 16);
  assert.deepStrictEqual(table[33], data.palettes[0][15].map((v) => v / 255));
  assert.deepStrictEqual(table[34 + 2], data.palettes[0][2].map((v) => v / 255));
});

// The size in original pixels of the marks of one object, taken from the shifts.
function marks(type) {
  const stream = createStream(16); // small, so growing is exercised
  const scene = buildScene(synthetic([{ type, pos: at(0, 2000) }]), state, {}, stream);
  const size = (k) => {
    const values = [];
    for (let v = scene.solid[0]; v < scene.solid[0] + scene.solid[1]; v++) values.push(stream.data[v * STRIDE + k]);
    return Math.max(...values) - Math.min(...values);
  };
  return { vertices: scene.solid[1], right: size(7), down: size(8) };
}

test('dots and lines are one or two original pixels, not one device pixel', () => {
  assert.deepStrictEqual(marks(0), { vertices: 6, right: 1, down: 1 });
  assert.deepStrictEqual(marks(3), { vertices: 6, right: 1, down: 1 }); // nearer than its first distance: small dot
  const level = marks(1), upright = marks(2);
  assert.strictEqual(level.down, 1);
  assert.strictEqual(upright.right, 1);
});

test('the overlay is clear exactly where neither HUD nor panel draws', () => {
  const data = synthetic();
  const pixels = drawOverlay(data, state, new Uint8Array(64000));
  assert.strictEqual(pixels[30 * 320 + 10], CLEAR);
  assert.strictEqual(pixels[48 * 320 + 160], CLEAR); // inside the sight circle
  assert.strictEqual(pixels[52 * 320 + 168], 15);    // the circle itself
  assert.ok(pixels.subarray(112 * 320).every((v) => v !== CLEAR));
  // Everything drawn is what the 320x200 picture shows there.
  const classic = renderFrame(data, state).pixels;
  assert.ok(pixels.every((v, i) => v === CLEAR || v === classic[i]));
  const rgba = overlayRgba(pixels, data.palettes[0], new Uint8ClampedArray(256000));
  assert.strictEqual(rgba[4 * (30 * 320 + 10) + 3], 0);
  assert.strictEqual(rgba[4 * (52 * 320 + 168) + 3], 255);
});

test('enhanced looks: sun direction, and sky colours from the game unless a look has its own', () => {
  const { LOOKS, sunDirection, skyColours } = require('./looks');
  const near = (a, b) => a.forEach((v, i) => assert.ok(Math.abs(v - b[i]) < 1e-9, `${a} ${b}`));
  near(sunDirection([90, 0]), [1, 0, 0]);
  near(sunDirection([0, 0]), [0, 0, 1]);
  near(sunDirection([200, 90]), [0, 1, 0]);
  const own = { horizon: [1, 0, 0], zenith: [0, 0, 1] };
  assert.deepStrictEqual(skyColours(own, [0.5, 0.5, 0.5]), own);
  near(skyColours({ horizon: null, zenith: null }, [0.5, 0.5, 0.5]).horizon, [0.7, 0.7, 0.7]);
  for (const look of Object.values(LOOKS)) assert.ok(look.sun[1] > 5, 'a lower sun throws endless shadows');
});

test('version 2 looks: haze only far away; the first looks keep their parameters and haze', () => {
  const { LOOKS, hazeAt } = require('./looks');
  assert.deepStrictEqual(Object.keys(LOOKS), ['clear', 'evening', 'rich', 'rich2']);
  for (const id of ['clear', 'rich2']) {
    for (const far of [0, 5000, 12000, 16000]) assert.ok(hazeAt(LOOKS[id], far) <= 0.02);
    assert.ok(hazeAt(LOOKS[id], 25000) < 0.2);
    assert.ok(hazeAt(LOOKS[id], 200000) > 0.95 * LOOKS[id].hazeLimit);
  }
  const first = (id) => { const { name, sun, sunColour, horizon, zenith, ...numbers } = LOOKS[id]; return numbers; };
  assert.deepStrictEqual(first('evening'), { glow: 0.5, disc: 1, haze: 23000, hazeLimit: 0.74, light: 0.85, tint: [1.0, 0.89, 0.78], texture: 0.09, wreck: 0.3, water: 0.9, shadow: 0.4 });
  assert.deepStrictEqual(first('rich'), { glow: 0.5, disc: 1, haze: 24000, hazeLimit: 0.8, light: 0.75, tint: [1, 1, 0.97], texture: 0.12, wreck: 0.45, water: 1, shadow: 0.45 });
  close(hazeAt(LOOKS.rich, 12000), 0.238, 0.001);
});

test('looks fade objects and ground dots with distance; the plain picture keeps its dots', () => {
  const { fades, CLUTTER_REACH } = require('./looks');
  assert.deepStrictEqual(fades(10000).objects, [7500, 10000, 1]);
  assert.deepStrictEqual(fades(0).flat, [0, 0, 0]); // unlimited: the land stays
  assert.ok(fades(0).objects[1] < 65536);
  const dots = (options) => buildScene(synthetic(), state, options, createStream()).clutter[1];
  assert.ok(dots({ clutterReach: CLUTTER_REACH }) > 2 * dots({}));
});

test('raised lines thin with distance in the looks, and keep their width without', () => {
  const widths = (z, options) => { const stream = createStream(); const s = buildScene(synthetic([{ type: 2, pos: at(0, z) }]), state, options, stream);
    const right = []; for (let v = s.solid[0]; v < s.solid[0] + s.solid[1]; v++) right.push(stream.data[v * STRIDE + 7]); return Math.max(...right) - Math.min(...right); };
  close(widths(4000, {}), 1);
  close(widths(500, { linePixel: 0.25 }), 1);
  assert.ok(widths(4000, { linePixel: 0.05 }) < 0.3);
});
