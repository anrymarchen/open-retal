'use strict';
// Compares the C menu's screens with the JavaScript's, pixel for pixel and by colour. Run
// native\build.cmd first, then:   node native/tools/menus.js
// The JavaScript's "O: OPTIONS" line is taken out: in C our settings belong to the launcher.
const fs = require('fs'), path = require('path');
const { execFileSync } = require('child_process');
const root = path.join(__dirname, '..', '..');
const R = require(path.join(root, 'tools/trial/retal'));
const { locate } = require(path.join(root, 'tools/trial/files'));
const { loadMenu } = require(path.join(root, 'src/menu/load'));
const Menu = require(path.join(root, 'src/menu/menu'));
const THEATRE_NAMES = ['Arizona', 'Pacific', 'Middle East', 'Europe']; // tools/trial/world.js

const found = locate(root);
const game = R.openGame(found.dir, found.files);
const menu = loadMenu(game);
menu.words.main.splice(7, 1); // two players is left out in C; the last line moves up
const context = {
  arming: menu.arming, campaign: menu.campaign, defaultPilot: menu.defaultPilot, theatreNames: THEATRE_NAMES,
  pictures: [{ id: 'original', name: 'Original' }],
};
const log = fs.readdirSync(found.dir).find((n) => n.toUpperCase() === 'RETAL.LOG');

const keys = [];
const say = (...list) => keys.push(...list);
const typed = (text) => say(...[...text].map((c) => `c ${c}`));
const digits = (...list) => say(...list.map((n) => `d ${n}`));
// Title to the main menu, with a name of our own.
say('other', 'other', 'other', 'back', 'back', 'back', 'back', 'back', 'back', 'back');
typed("Maria o'Neil 2.");
say('f 5', 'f 2', 'enter', 'n');
typed('ACE');
say('enter', 'y');
digits(5); say('other');
digits(2); digits(4); digits(3); digits(2);
digits(4); digits(1, 1, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 0); say('remove d 1', 'remove d 0', 'enter'); digits(3, 1, 4, 6, 7); say('esc');
// Mission control, the lists of all four areas, and flights with every outcome.
for (const theatre of [1, 2, 3, 4]) {
  digits(2, theatre, 7, 1);
  digits(1); say('other', 'other');
  digits(6); say('esc'); digits(6); say('enter');
  say(`flown 1 ${theatre % 3} ${100 * theatre} ${theatre}`, 'other');
  digits(1, 2, 6); say('enter', 'flown 0 2 50 0', 'other');
  digits(4); say('other'); digits(2, 5, 5);
}
// Enough missions flown to move a war on, and the log with its medals.
digits(2, 2, 7);
for (let i = 0; i < 24; i++) { digits(1, (i % 6) + 1, 6); say('enter', `flown 1 0 ${1000 + i} 1`, 'other'); }
digits(4); say('other'); digits(1); say('esc', 'esc'); digits(5); say('other'); say('esc');

const exe = path.join(root, 'build', process.env.ORT_BUILD || 'native', 'openretal_menus');
const args = [root, ...(log ? [path.join(found.dir, log)] : [])];
const out = execFileSync(exe, args, { input: keys.join('\n') + '\n', maxBuffer: 1 << 28 });

const state = Menu.restore(null, { ...context, firstStations: menu.firstStations });
let s = state, differing = 0, at = 0;
const SIZE = 64000 + 48;
function compare(step) {
  const shot = Menu.draw(s, menu, context), px = Uint8Array.from(shot.pixels);
  if (s.screen === 'main') for (let i = 182 * 320; i < 193 * 320; i++) px[i] = shot.back[i];
  const c = out.subarray(at, at + SIZE);
  at += SIZE;
  let n = 0, colours = 0;
  for (let i = 0; i < 64000; i++) if (c[i] !== px[i]) n++;
  for (let i = 0; i < 48; i++) if (c[64000 + i] !== shot.palette[i / 3 | 0][i % 3]) colours++;
  if ((n || colours) && differing++ < 10) console.log(`step ${step} (${keys[step - 1] || 'start'}), ${s.screen}: ${n} pixels, ${colours} colour values differ`);
}
compare(0);
const seen = new Set([s.screen]);
keys.forEach((line, i) => {
  const remove = line.startsWith('remove '), [kind, ...rest] = line.replace('remove ', '').split(' '), arg = rest.join(' ');
  if (kind === 'flown') {
    const [success, ending, score, kills] = rest.map(Number);
    s = Menu.debrief(s, { success: !!success, ending: ['landed', 'crashed', 'ejected'][ending], score, kills }, context);
  } else {
    const c = kind === 'c' ? line.slice(2) : null;
    const code = { d: `Digit${arg}`, f: `F${arg}`, esc: 'Escape', enter: 'Enter', back: 'Backspace', y: 'KeyY', n: 'KeyN' }[kind] || 'Space';
    s = Menu.press(s, { code: c ? 'KeyQ' : code, char: c, ctrl: remove }, context).state;
  }
  seen.add(s.screen);
  compare(i + 1);
});
console.log(`${keys.length + 1} screens of ${seen.size} kinds, ${differing} differ${at === out.length ? '' : `; the C tool wrote ${out.length / SIZE} screens`}`);
process.exitCode = differing || at !== out.length ? 1 : 0;
