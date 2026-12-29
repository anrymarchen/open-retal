'use strict';
// Node only: the start menu's pictures, fonts, words and arming rules, all read from the
// player's files. Offsets are into this version of X.EXE (the program image).
const fs = require('fs'), path = require('path');
const R = require('../../tools/trial/retal');
const { readText } = require('../classic/text');

// name -> [archive, resource, palette]; the last four are the theatres' base pictures.
const PICTURES = {
  title: [0, 1, 3], mountain: [0, 4, 4], command: [0, 5, 7], enrol: [0, 6, 5], sky: [0, 7, 6],
  base0: [1, 4, 9], base1: [1, 5, 10], base2: [1, 6, 11], base3: [1, 7, 12],
};

const STRINGS = {
  title: 0xd7c6,
  main: [0xd7d3, 0xd7ed, 0xd7fd, 0xd805, 0xd810, 0xd827, 0xd835, 0xd842, 0xd852],
  theatreTitle: 0xdd2c, theatres: [0xdd45, 0xdd5a, 0xdd66, 0xdd7e],
  planeTitle: 0xe236, planes: [0xe24c, 0xe253],
  weapons: [0xe0ce, 0xe0d4, 0xe0da, 0xe0e0, 0xe0e6, 0xe0ec, 0xe0f2, 0xe0f5, 0xe0fa, 0xe0ff],
  armHelp: [0xe096, 0xe0a1, 0xe0b4],
  topTitle: 0xd892, ranks: [0xd8f0, 0xd8f6, 0xd8fb, 0xd900, 0xd906], fates: [0xd90b, 0xd911, 0xd914, 0xd91a, 0xd921],
  control: 0xe709, controlItems: [0xe71f, 0xe72b, 0xe741, 0xe750, 0xe764], accept: 0xe783,
  chooseMission: 0x8881, mission: 0x8957, testRange: 0x8961,
  enrolAsk: 0xe3ef, yesNo: 0xe3fd, group: 0xe5fe, fileOk: [0xe46e, 0xe480],
  log: [0x6fe0, 0x6fef, 0x6ffb, 0x700b, 0x701b, 0x7027, 0x7034],
  outcomeTitle: 0xf7c5, notDone: 0xf838, done: 0xf847, doneCrash: 0xf875, crashed: 0xf85c, ejected: 0xf804, score: 0xf900, awards: 0x6fef,
  doneEject: [0xf823, 0xf827], medals: [0x70c0, 0x70cc, 0x70d9, 0x70f3, 0x70fe, 0x710c],
};
// Position bytes that happen to be printable lead some strings.
const LEAD = { main: /(\d: |ESC: ).*/, theatres: /\d: .*/, planeTitle: /[A-Z].*/, weapons: /[A-Z].*/, enrolAsk: /(?<=.).*/, yesNo: /\(.*/, log: /(PILOT|AWARDS|MISSIONS|MIGS|SCORE).*/, awards: /AWARDS/ };

function words(img) {
  const read = (name, at) => {
    const text = readText(img, at), match = LEAD[name] && LEAD[name].exec(text);
    return (match ? match[0] : text).trim();
  };
  return Object.fromEntries(Object.entries(STRINGS).map(([name, at]) => [name, Array.isArray(at) ? at.map((a) => read(name, a)) : read(name, at)]));
}

// The table of best pilots: each a name ending in its last letter plus 128, a 24 bit score, fate, rank.
function topGuns(img, count = 9) {
  const pilots = [];
  for (let p = 0xec18; pilots.length < count;) {
    let name = '';
    while (p < img.length && name.length < 32) { name += String.fromCharCode(img[p] & 127); if (img[p++] & 128) break; }
    pilots.push({ name: name.trim(), score: img.readUIntLE(p, 3), fate: img[p + 3], rank: img[p + 4] });
    p += 5;
  }
  return pilots;
}

// Which store station takes which weapon: the most of each (10 rows of 7), the stations in the
// order they are filled (one list a weapon, its end marked by bit 7), and the weights in pounds.
function arming(img) {
  const max = Array.from({ length: 10 }, (_, w) => [...img.subarray(0xe10b + 7 * w, 0xe10b + 7 * w + 7)]);
  const order = [];
  for (let p = 0xe1ac; order.length < 10 && p < 0xe1ac + 80;) {
    const list = [];
    while (p < 0xe1ac + 80) { list.push(img[p] & 127); if (img[p++] & 128) break; }
    order.push(list);
  }
  const weights = Array.from({ length: 10 }, (_, w) => img.readUInt16LE(0xdf50 + 2 * w));
  if (order.length !== 10 || order.some((l) => l.some((s) => s > 6)) || max.some((row) => row.some((n) => n > 3))) throw new R.FormatError('arming tables not as expected');
  return { max, order, weights };
}

// The bar under the weight is kept like the fonts, a pair of bits a pixel: the first alone is
// the black edge, the second is grey, lighter with both. 3 stands for clear.
function twoPlane(data, at, cells, rows) {
  const px = Uint8Array.from({ length: cells * 8 * rows }, (_, i) => {
    const x = i % (cells * 8), from = at + ((i - x) / (cells * 8)) * cells * 2 + (x >> 3) * 2, bit = 128 >> (x & 7);
    return data[from + 1] & bit ? (data[from] & bit ? 8 : 4) : data[from] & bit ? 0 : 3;
  });
  return { w: cells * 8, h: rows, px };
}

// Pixel rows of both fonts, a pair of bytes a row: thin 5 rows from '!', bold 10 rows from ' '.
function fonts(resource) {
  const glyphs = (from, rows, first, last, offset) => Object.fromEntries(Array.from({ length: last - first + 1 }, (_, i) => {
    const code = first + i, at = from + (code - offset) * rows * 2;
    return [String.fromCharCode(code), Array.from(resource.subarray(at, at + rows * 2))];
  }));
  return { thin: glyphs(0, 5, 0x21, 0x5f, -91), bold: glyphs(1910, 10, 0x20, 0x5f, 35) };
}

// The missions of each theatre: the war stages' ranges of numbers, and each mission's name, level
// and goals (docs/missions.md). Theatres in the order Arizona, Pacific, Middle East, Europe.
function campaign(img) {
  const theatres = Array.from({ length: 4 }, (_, t) => {
    const stages = [];
    for (let at = 0x9501 + t + 1 + img[0x9501 + t]; stages.length < 20; at += 2) {
      const from = img[at], need = img[at + 1], to = img[at + 2];
      if (to <= from || to > 98) throw new R.FormatError('mission stages not as expected');
      stages.push({ from, to, need });
      if (need === 128) break;
    }
    return { first: stages[0].from, stages };
  });
  const goals = (p) => {
    const list = [], word = (at) => img.readUInt16LE(at);
    while (list.length < 20 && img[p] !== 0xff) {
      const op = img[p];
      if (op === 0xfe) { list.push({ all: word(p + 1) }); p += 3; }
      else if (op >= 0x80) { list.push({ code: word(p + 1), x: word(p + 3), z: word(p + 5) }); p += 7; }
      else { list.push({ count: op, code: word(p + 1) }); p += 3; }
    }
    return list;
  };
  const last = Math.max(...theatres.map((t) => t.stages.at(-1).to)), missions = {};
  for (let id = 1, p = 0x8cde; id < last; id++) {
    missions[id] = { name: readText(img, p).trim(), level: img[0x8f6d + id] & 127, goals: goals(img.readUInt16LE(0x9d97 + 2 * id)) };
    while (p < 0x8f6d && !(img[p++] & 128));
  }
  return { theatres, missions };
}

// The weapons the original's arming screen opens with: its RETAL.LOG starts with a copy of the
// arming block as last accepted there (E151: nine counts; +0Ah: per weapon, how many at each of
// the seven stations; +50h: the weight in pounds). Returns [weapon, count] per station; null
// without a log, or when these do not agree.
function firstStations(log, weights) {
  if (!log || log.length < 0x59) return null;
  const counts = [...log.subarray(0, 9)];
  const pounds = counts.reduce((sum, n, w) => sum + n * weights[w], 0);
  if (pounds !== log.readUInt16LE(0x50)) return null;
  const at = (w, s) => log[0x0a + 7 * w + s];
  if (counts.some((n, w) => n !== [0, 1, 2, 3, 4, 5, 6].reduce((sum, s) => sum + at(w, s), 0))) return null;
  return [0, 1, 2, 3, 4, 5, 6].map((s) => {
    const w = counts.findIndex((_, i) => at(i, s) > 0);
    return w < 0 ? [-1, 0] : [w, at(w, s)];
  });
}
function readLog(dir) {
  try {
    const name = fs.readdirSync(dir).find((n) => n.toUpperCase() === 'RETAL.LOG');
    return name ? fs.readFileSync(path.join(dir, name)) : null;
  } catch { return null; } // the log is optional
}

function loadMenu(game) {
  const tables = arming(game.img);
  const b64 = (px) => Buffer.from(px).toString('base64');
  const sprite = (data, at, w, h) => ({ w, h, px: R.decodePlanar(data, w, h, at) });
  const res = (a, i) => game.resource(a, i);
  const pictures = {};
  for (const [name, [a, i, palette]] of Object.entries(PICTURES)) {
    pictures[name] = { w: 320, h: 200, px: R.decodePlanar(res(a, i), 320, 200), palette: game.palettes.palette(palette), file: `retal0${a}-${String(i).padStart(2, '0')}` };
  }
  const sheet = res(0, 8), f22 = res(0, 10), extra = res(0, 11), icons = res(0, 13), font = res(0, 12);
  // Resources lie one behind the other in memory, and the load bar runs on into the next.
  const after = Buffer.concat([extra, font]);
  return {
    pictures,
    control: game.palettes.palette(8), // mission control's screen
    // [x, y, sprite]
    planes: [
      [[8, 2, sprite(f22, 0, 80, 193)], [88, 38, sprite(f22, 7720, 64, 95)]],
      [[192, 45, sprite(extra, 1472, 104, 100)], [256, 145, sprite(extra, 6672, 56, 50)]],
    ],
    icons: Array.from({ length: 10 }, (_, w) => sprite(icons, 11424 + 232 * w, 16, 29)),
    loadBar: twoPlane(after, 9876, 7, 11),
    // The screen of mission control: the four sides of its frame.
    frame: [[0, 0, sprite(sheet, 44160, 320, 8)], [0, 192, sprite(sheet, 45440, 320, 8)], [0, 8, sprite(extra, 0, 8, 184)], [312, 8, sprite(extra, 736, 8, 184)]],
    fonts: fonts(font),
    words: words(game.img),
    pilots: topGuns(game.img),
    campaign: campaign(game.img),
    defaultPilot: readText(game.img, 0xeaac).trim().slice(0, 16),
    arming: tables,
    firstStations: firstStations(readLog(game.dir), tables.weights),
    encode: b64,
  };
}

module.exports = { loadMenu, firstStations, campaign, words, arming, topGuns, fonts, PICTURES };
