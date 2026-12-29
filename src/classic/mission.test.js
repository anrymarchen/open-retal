'use strict';
const test = require('node:test');
const assert = require('node:assert');
const { missionData } = require('./mission');

const data = {
  aircraft: {}, scenery: ['a', 'b'], units: ['tank', 'sam'],
  theatres: [{ scenery: [{ type: 0, pos: [1, 2, 3] }], missions: [[{ type: 1, pos: [4, 5, 6] }]] }],
};

test('a mission group\'s aircraft fly instead of joining the ground units', () => {
  const data = { aircraft: {}, scenery: ['a'], units: [{ code: 1 }, { code: 0x52 }], theatres: [{ scenery: [{}], missions: [[{ type: 0, pos: [1, 0, 2] }, { type: 1, pos: [3, -400, 4] }]] }] };
  const m = missionData(data, 0, 1);
  assert.strictEqual(m.aircraft, data.aircraft);
  assert.deepStrictEqual(m.aircraftAt, [[3, -400, 4]]);
  assert.strictEqual(m.theatres[0].scenery.length, 2);
});

test('a mission group adds its units after the scenery and takes the aircraft away', () => {
  const m = missionData(data, 0, 1);
  assert.strictEqual(m.aircraft, null);
  assert.strictEqual(m.scenery[m.theatres[0].scenery[1].type], 'sam');
  assert.deepStrictEqual(m.theatres[0].scenery[1].pos, [4, 5, 6]);
  assert.strictEqual(data.theatres[0].scenery.length, 1);
});

test('the quick mission is the data as it is', () => assert.strictEqual(missionData(data, 0, 0), data));
