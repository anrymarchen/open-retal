'use strict';
// The game world: object libraries (RETAL.01 #8-#10) and theatre placement
// (#12-#15). Layouts found in the data; the game files are only read.
const { FormatError, parseModel } = require('./retal');

const fail = (msg) => { throw new FormatError(msg); };
const need = (buf, at, n, what) => {
  if (at < 0 || at + n > buf.length) fail(`${what}: ${n} bytes at ${at} is outside ${buf.length} bytes`);
};
const HEADER = 36;
const THEATRES = ['Arizona', 'Pacific', 'Middle East', 'Europe'];

// Object header: 2 levels of (distance word, dot colour byte), 4 levels of
// (distance word, offset word counted from that distance word) leading to a
// model or to FF + dot colour; 3 size words; code, points, strength, wreck.
// Distances fall from level to level, so the last level is the nearest one.
function parseObject(data, what = 'object') {
  need(data, 0, HEADER, what);
  const levels = [];
  for (let p = 0; p < 6; p += 3) levels.push({ distance: data.readUInt16LE(p), dot: data[p + 2] });
  for (let p = 6; p < 22; p += 4) {
    const at = p + data.readUInt16LE(p + 2);
    if (at < HEADER) fail(`${what}: level of detail points into the header`);
    need(data, at, 2, `${what} level of detail`);
    const distance = data.readUInt16LE(p);
    levels.push(data[at] === 0xff ? { distance, dot: data[at + 1] } : { distance, model: parseModel(data, at, { allowEmpty: true }) });
  }
  const models = levels.filter((l) => l.model);
  return {
    levels,
    model: models.length ? models[models.length - 1].model : null, // highest detail
    size: [22, 24, 26].map((at) => data.readUInt16LE(at)), // half sizes of its box
    code: data.readUInt16LE(28),
    points: data.readInt16LE(30),
    strength: data.readInt16LE(32),
    wreck: data.readUInt16LE(34), // bit 15: replaced by the object with this code when destroyed
  };
}

// A library: (length word, object) ... zero word.
function parseLibrary(data, name = 'library') {
  const objects = [];
  for (let p = 0; ;) {
    need(data, p, 2, `${name} chain`);
    const length = data.readUInt16LE(p);
    if (!length) return objects;
    need(data, p + 2, length, `${name} object ${objects.length}`);
    objects.push(parseObject(data.subarray(p + 2, p + 2 + length), `${name} object ${objects.length}`));
    p += 2 + length;
  }
}

// Scenery records up to FF; count byte and cloud points; mission groups up to
// the end. A single byte may be left over.
function parsePlacement(data) {
  let p = 0;
  const xyz = (at) => [0, 2, 4].map((k) => data.readInt16LE(at + k));
  const group = () => {
    const records = [];
    for (;;) {
      need(data, p, 1, 'placement group');
      if (data[p] === 0xff) { p++; return records; }
      need(data, p, 7, 'placement record');
      records.push({ type: data[p], pos: xyz(p + 1) });
      p += 7;
    }
  };
  const scenery = group();
  need(data, p, 1, 'cloud count');
  const count = data[p++];
  need(data, p, 6 * count, 'cloud points');
  // The game moves scenery and mission objects half a map when it loads them, but
  // not clouds. Take that half map off here, so that all positions share one frame.
  const halfMap = (v) => (v < 0 ? v + 32768 : v - 32768);
  const clouds = Array.from({ length: count }, (_, i) => xyz(p + 6 * i)).map(([x, y, z]) => [halfMap(x), y, halfMap(z)]);
  p += 6 * count;
  const missions = [];
  while (data.length - p > 1) missions.push(group());
  return { scenery, clouds, missions, end: p };
}

function checkTypes(records, library, what) {
  for (const r of records) {
    if (!library[r.type]) fail(`${what}: type ${r.type} is not in a library of ${library.length} objects`);
  }
}

function loadWorld(game) {
  const [player, scenery, units] = [8, 9, 10].map((i) => parseLibrary(game.resource(1, i), `RETAL.01 #${i}`));
  const cloud = player[4];
  if (!cloud || !cloud.model) fail('no cloud model (object 4 of #8)');
  const theatres = THEATRES.map((name, t) => {
    const place = parsePlacement(game.resource(1, 12 + t));
    checkTypes(place.scenery, scenery, `${name} scenery`);
    place.missions.forEach((m, i) => checkTypes(m, units, `${name} mission group ${i + 1}`));
    return { name, ...place };
  });
  return { scenery, units, cloud: cloud.model, theatres };
}

module.exports = { THEATRES, parseObject, parseLibrary, parsePlacement, checkTypes, loadWorld };
