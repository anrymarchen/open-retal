'use strict';
// Node only: turns the user's game files into the plain object the renderer
// takes. Nothing from the game is stored in this source; art is read here.
const R = require('../../tools/trial/retal');
const { loadWorld } = require('../../tools/trial/world');
const { solidModel } = require('../../tools/trial/view');
const { routesOf } = require('../combat/routes');
const { loadTables } = require('../combat/rules');
const { loadTexts } = require('./text');
const fs = require('fs'), path = require('path');

// The 3x5 font sits in the program, five bytes a glyph with the row twice in
// each byte. Found by the shapes of "01" (digits) and "AB" (letters).
function findFont(img) {
  const at = (bytes, what) => {
    const i = img.indexOf(Buffer.from(bytes));
    if (i < 0) throw new R.FormatError(`font ${what} not found`);
    return i;
  };
  const digits = at([0xee, 0xaa, 0xaa, 0xaa, 0xee, 0xcc, 0x44, 0x44, 0x44, 0xee], 'digits');
  const letters = at([0xee, 0xaa, 0xee, 0xaa, 0xaa, 0xcc, 0xaa, 0xcc, 0xaa, 0xcc], 'letters');
  const glyphs = {};
  const add = (ch, from) => { glyphs[ch] = Array.from(img.subarray(from, from + 5), (b) => b >> 5); };
  for (let c = 0x20; c < 0x3e; c++) add(String.fromCharCode(c), digits + 5 * (c - 0x30));
  for (let c = 0; c < 26; c++) add(String.fromCharCode(65 + c), letters + 5 * c);
  return glyphs;
}

// The weapon names as the HUD and the weapons page write them: two lists in the program, each
// name ending in its last letter plus 128. Found by the second name and the fifth.
function findNames(img) {
  const list = (fifth) => {
    for (let at = -1; (at = img.indexOf(Buffer.from('AMRAA\xcd', 'latin1'), at + 1)) >= 0;) {
      const names = [''];
      for (let p = at - 5; names.length <= 11; p++) {
        const c = img[p];
        if (c >= 32) names[names.length - 1] += String.fromCharCode(c & 127);
        if (c >= 128) names.push('');
      }
      if (names[4].startsWith(fifth)) return names.slice(0, 11);
    }
    throw new R.FormatError(`weapon names (${fifth}) not found`);
  };
  const hud = list('BACK'), panel = list('B-');
  return { hud: hud.slice(0, 10), panel: [...panel.slice(0, 9), panel[10]] }; // the panel list has FUEL before the cannon
}

// Explosion sprites: in the sheet, 4 bits a pixel as the other pictures, colour 3 clear.
function explosionSprites(sheet, sizes) {
  return sizes.map(({ offset, step, w, h }) => Array.from({ length: 6 }, (_, frame) => ({ w, h, px: R.decodePlanar(sheet, w, h, offset + step * frame) })));
}

// A rectangle of a sheet of pixels as { w, h, px }.
const cut = (sheet, stride, from, w, h) => {
  const px = new Uint8Array(w * h);
  for (let y = 0; y < h; y++) px.set(sheet.subarray(from + y * stride, from + y * stride + w), y * w);
  return { w, h, px };
};

function loadClassicData(game) {
  const world = loadWorld(game);
  const planar = (a, i) => { const d = game.resource(a, i); return R.decodePlanar(d, 8, d.length >> 2); };
  const exe = fs.readFileSync(path.join(game.dir, fs.readdirSync(game.dir).find((n) => n.toUpperCase() === 'X.EXE')));
  const combat = loadTables(exe);
  const slim = (m) => solidModel(m, game.faceColours);
  // Levels of detail: [distance, model number] or [distance, null, dot colour].
  const models = [];
  const object = (o) => ({
    code: o.code, points: o.points, strength: o.strength, wreck: o.wreck, size: o.size,
    levels: o.levels.map((l) => (l.model && l.model.faces.length ? [l.distance, models.push(slim(l.model)) - 1] : [l.distance, null, l.model ? 0 : l.dot])),
  });
  const scenery = world.scenery.map(object);
  const player = game.resource(1, 8);
  const lengthAt = (n) => { let p = 0; for (let i = 0; i < n; i++) p += 2 + player.readUInt16LE(p); return p; };
  const { parseObject } = require('../../tools/trial/world');
  const cloud = object(parseObject(player.subarray(lengthAt(4) + 2, lengthAt(5))));
  const { parseLibrary } = require('../../tools/trial/world');
  const library = (n) => parseLibrary(game.resource(1, n), `RETAL.01 #${n}`);
  // Object 8 + i of the player library is weapon i; 5 and 6 are the chaff and the flare.
  const ours = library(8);
  const wrecks = library(11).map(object), weapons = ours.slice(8, 18).map(object), decoys = ours.slice(5, 7).map(object);
  const explosions = explosionSprites(game.resource(0, 14), combat.explosions);
  const effects = planar(0, 14), hud = planar(0, 13);
  // Our own shadows. Each shape comes twice: upright in the air, only to throw a shadow where the
  // look has a sun low enough for that, and flat on the ground in the shadow shade where it has not.
  // They are drawn larger than life, to be seen. The plane's flat one is the original's.
  const planeShadow = object(ours[1]).levels.at(-1)[1];
  const shade = models[planeShadow].faces[0].c, body = models[object(ours[0]).levels.at(-1)[1]].faces[0].c;
  // shapes: outlines of [across, along], each a fan.
  const shapes = (outlines, at, c) => {
    const verts = [], faces = [];
    for (const outline of outlines) {
      const first = verts.length;
      outline.forEach(([a, b]) => verts.push(at(a, b)));
      for (let i = 1; i + 1 < outline.length; i++) faces.push({ v: [first, first + i, first + i + 1], c });
    }
    return models.push({ verts, faces }) - 1;
  };
  const canopy = [[0, 1, 2, 3, 4, 5, 6, 7, 8, 9].map((i) => [4.5 * Math.cos(i * Math.PI / 5), 4.5 * Math.sin(i * Math.PI / 5)])];
  // A hanging figure, down from the eye: arms up to the straps, head, body, legs apart.
  const limb = (x0, y0, x1, y1, w) => [[x0 - w, y0], [x0 + w, y0], [x1 + w, y1], [x1 - w, y1]];
  const figure = [
    [[0, -0.7], [0.4, -0.3], [0, 0.1], [-0.4, -0.3]],
    limb(-1.3, -1.2, -0.5, 0.3, 0.26), limb(1.3, -1.2, 0.5, 0.3, 0.26),
    [[-0.65, 0.1], [0.65, 0.1], [0.4, 1.3], [-0.4, 1.3]],
    limb(-0.3, 1.2, -0.6, 2.6, 0.3), limb(0.3, 1.2, 0.6, 2.6, 0.3),
  ];
  const ownShadows = {
    canopy: { air: shapes(canopy, (a, b) => [a, 0, b], body), ground: shapes(canopy, (a, b) => [a, 0, b], shade) },
    pilot: { air: shapes(figure, (a, b) => [a, b, 0], body), ground: shapes(figure, (a, b) => [a, 0, -b], shade) },
  };
  return {
    planeShadow, ownShadows,
    plane: object(ours[0]), // the player's own, seen falling after ejecting
    theatres: world.theatres.map(({ name, scenery: s, clouds, missions }) => ({ name, scenery: s, clouds, missions })),
    units: world.units.map(object),
    models, scenery, cloud, wrecks, weapons, decoys, explosions, combat,
    // The vehicles' routes, by theatre and by mission group. A theatre's first mission number is
    // the first of its war stages (docs/missions.md); its group 0 is that mission's.
    routes: world.theatres.map((t, k) => {
      const first = exe.subarray(512)[0x9501 + k + 1 + exe[512 + 0x9501 + k]];
      return t.missions.map((_, group) => routesOf(exe.subarray(512), first + group));
    }),
    // The quick mission's enemy: the aircraft of the unit library with type code 52h.
    aircraft: object(world.units.find((u) => u.code === 0x52)),
    names: findNames(game.img),
    text: loadTexts(game.img),
    faceColours: game.faceColours,
    palettes: world.theatres.map((_, t) => game.palettes.flight(t)),
    font: findFont(game.img),
    cockpit: cut(planar(0, 8), 320, 0, 320, 88),
    screens: cut(planar(0, 9), 64, 0, 64, 416),          // pages of the small screens
    eject: cut(planar(0, 8), 64, 1472 * 64, 64, 10),     // EJECT, shown on the screens when armed
    maps: world.theatres.map((_, t) => ({ w: 144, px: planar(1, t).subarray(0, 144 * 320) })),
    cornerLeft: cut(effects, 8, 696, 8, 9),              // HUD frame pieces
    cornerRight: cut(effects, 8, 768, 8, 9),
    hudBar: cut(hud, 144, 27488, 144, 8),
    canopy: cut(hud, 80, 358 * 80, 80, 43),               // the parachute
    // The pilot follows that sheet in memory, so starts the next one (the list at AA2C).
    pilot: cut(planar(0, 14), 24, 0, 24, 29),
  };
}

// For embedding in a page: pixel arrays become base64 strings.
const PIXELS = 'px';
const toJson = (data) => JSON.stringify(data, (k, v) => (k === PIXELS ? Buffer.from(v).toString('base64') : v));

module.exports = { loadClassicData, findFont, findNames, toJson };
