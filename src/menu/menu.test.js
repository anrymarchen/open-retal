'use strict';
const test = require('node:test');
const assert = require('node:assert');
const Menu = require('./menu');
const { firstStations } = require('./load');

// Made-up rules: weapon 0 goes to stations 2 then 0, one each; weapon 1 to station 2, three of it.
const arming = {
  max: [[1, 0, 1, 0, 0, 0, 0], [0, 0, 3, 0, 0, 0, 0], ...Array.from({ length: 8 }, () => Array(7).fill(0))],
  order: [[2, 0], [2], ...Array.from({ length: 8 }, () => [0])],
  weights: [100, 7, 0, 0, 0, 0, 0, 0, 0, 0],
};
const campaign = { theatres: [{ first: 5, stages: [{ from: 5, to: 7, need: 128 }] }], missions: { 5: { level: 0 }, 6: { level: 0 } } };
const context = { arming, campaign, pictures: [{ id: 'original' }, { id: 'high' }] };
const run = (state, ...codes) => codes.reduce((s, code) => Menu.press(s, { code, char: code.startsWith('Key') ? code[3] : null }, context).state, state);

test('a station holds one kind of weapon, filled in the weapon\'s order and emptied backwards', () => {
  let load = Menu.addStore(arming, Menu.emptyLoad(), 0);
  assert.strictEqual(load.stations[2].weapon, 0);
  assert.strictEqual(Menu.addStore(arming, load, 1), load, 'station 2 is taken');
  load = Menu.addStore(arming, load, 0);
  assert.strictEqual(load.stations[0].count, 1);
  assert.strictEqual(Menu.addStore(arming, load, 0), load, 'full');
  assert.strictEqual(Menu.weight(arming, load), 200);
  load = Menu.removeStore(arming, load, 0);
  assert.deepStrictEqual([load.counts[0], load.stations[0].count, load.stations[2].count], [1, 0, 1]);
});

test('from the title through enrolment to a mission', () => {
  let state = run(Menu.initial(), 'Space', 'Space', 'Space');
  assert.strictEqual(state.screen, 'enrol');
  state = run(state, 'KeyA', 'KeyB', 'F3', 'Enter', 'KeyY');
  assert.deepStrictEqual([state.screen, state.name, state.rank], ['main', 'AB', 2]);
  state = run(state, 'Digit7', 'Digit1', 'Digit2', 'Digit6');
  assert.deepStrictEqual([state.screen, state.mission], ['briefing', 6]);
  const { fly } = Menu.press(state, { code: 'Space' }, context);
  assert.deepStrictEqual([fly.group, fly.mission, fly.start, fly.stores.length], [1, 6, 'runway', 9]);
  const after = Menu.debrief(state, { success: true, ending: 'landed', score: 40, kills: 2 }, context);
  assert.deepStrictEqual([after.screen, after.progress.completed, after.progress.score, after.mission], ['debrief', 1, 40, 0]);
});

test('zulu alert flies at once with full stores', () => {
  const { fly } = Menu.press({ ...Menu.initial(), screen: 'main' }, { code: 'Digit6' }, context);
  assert.deepStrictEqual(fly, { theatre: 0, group: 0, start: 'air', stores: null });
});

test('what is stored is checked before it is used', () => {
  const state = { ...Menu.initial(), name: 'AB', theatre: 3, load: Menu.addStore(arming, Menu.emptyLoad(), 1), options: { flight: 'original', picture: 'high', sound: 'off', advanced: { high: { resolution: 'original', clouds: false } } } };
  assert.deepStrictEqual(Menu.restore(Menu.save(state), context), { ...state, screen: 'title', note: '' });
  for (const bad of [null, '', '{', '[1]', '{"version":2,"name":"AB"}']) assert.deepStrictEqual(Menu.restore(bad, context), Menu.initial());
  const odd = Menu.restore(JSON.stringify({ version: 1, name: '<img>', rank: 9, theatre: -1, counts: ['x', 1e9], options: { flight: 'fast', picture: 'gone' } }), context);
  assert.deepStrictEqual(odd, { ...Menu.initial(), name: '' });
});

test('the first arming screen shows the load of the original\'s log; a saved game goes before it', () => {
  const none = [-1, 0], first = { ...context, firstStations: [[0, 1], none, [0, 1], none, none, none, none] };
  assert.deepStrictEqual(Menu.restore(null, first).load.counts.slice(0, 2), [2, 0]);
  const saved = { ...Menu.initial(), load: Menu.addStore(arming, Menu.emptyLoad(), 1) };
  assert.deepStrictEqual(Menu.restore(Menu.save(saved), first).load.counts.slice(0, 2), [0, 1]);
});

test('a mixed load comes back station by station, whatever order it was armed in', () => {
  let load = Menu.addStore(arming, Menu.emptyLoad(), 1); // takes station 2 before weapon 0 can
  load = { ...load, counts: load.counts.map((n, w) => (w === 0 ? 1 : n)), stations: load.stations.map((s, i) => (i === 0 ? { weapon: 0, count: 1 } : s)) };
  assert.deepStrictEqual(Menu.restore(Menu.save({ ...Menu.initial(), load }), context).load, load);
});

test('a log is only believed when its weight and stations fit its weapons', () => {
  const weights = [100, 7, 0, 0, 0, 0, 0, 0, 0, 0], log = Buffer.alloc(0x59);
  log[0] = 2;
  log[0x0a + 3] = 2;
  assert.strictEqual(firstStations(log, weights), null);
  log.writeUInt16LE(200, 0x50);
  const none = [-1, 0];
  assert.deepStrictEqual(firstStations(log, weights), [none, none, none, [0, 2], none, none, none]);
  log[0x0a + 3] = 1;
  assert.strictEqual(firstStations(log, weights), null);
  assert.strictEqual(firstStations(null, weights), null);
});

test('each picture has its own advanced settings, and the original picture no soft ones', () => {
  const at = (picture) => ({ ...Menu.initial(), screen: 'advanced', options: { ...Menu.initial().options, picture } });
  assert.deepStrictEqual([Menu.settings(at('original').options).resolution, Menu.settings(at('clear').options).shadows, Menu.settings(at('rich').options).shadows], ['original', false, true]);
  const press = (state, code) => Menu.press(state, { code }, context).state;
  assert.strictEqual(Menu.settings(press(at('original'), 'Digit3').options).shadows, false, 'greyed out');
  const changed = press(at('clear'), 'Digit3');
  assert.strictEqual(Menu.settings(changed.options).shadows, true);
  assert.strictEqual(Menu.settings(changed.options, 'rich').resolution, 'full');
  assert.deepStrictEqual(press(changed, 'Digit8').options.advanced, {});
  assert.strictEqual(press(changed, 'Escape').screen, 'options');
});
