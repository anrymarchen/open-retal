'use strict';
const test = require('node:test');
const assert = require('node:assert');
const Campaign = require('./campaign');

// Made-up missions.
const campaign = {
  theatres: [{ stages: [{ from: 1, to: 4, need: 2 }, { from: 4, to: 5, need: 128 }] }],
  missions: { 1: { level: 0 }, 2: { level: 0 }, 3: { level: 2 }, 4: { level: 0 } },
};

test('a pilot is offered the stage\'s missions up to their rank, and two completed open the next', () => {
  let p = Campaign.empty();
  assert.deepStrictEqual(Campaign.offered(campaign, 0, p, 0), [1, 2]);
  assert.deepStrictEqual(Campaign.offered(campaign, 0, p, 2), [1, 2, 3]);
  p = Campaign.record(campaign, p, { theatre: 0, id: 1, success: true, ending: 'landed', score: 10, kills: 1 });
  p = Campaign.record(campaign, p, { theatre: 0, id: 1, success: true, ending: 'landed', score: 5, kills: 0 });
  assert.strictEqual(p.stage[0], 0, 'the same mission twice is one');
  p = Campaign.record(campaign, p, { theatre: 0, id: 2, success: true, ending: 'landed', score: 0, kills: 0 });
  assert.deepStrictEqual([p.stage[0], p.completed, p.score], [1, 3, 15]);
  assert.deepStrictEqual(Campaign.offered(campaign, 0, p, 0), [4]);
});

test('every goal must hold', () => {
  const objects = [{ code: 7, x: 1, z: 2, destroyed: true }, { code: 7, x: 3, z: 4, destroyed: false }];
  assert.ok(Campaign.goalsMet([{ count: 1, code: 7 }, { code: 7, x: 1, z: 2 }], objects));
  assert.ok(!Campaign.goalsMet([{ count: 2, code: 7 }], objects));
  assert.ok(!Campaign.goalsMet([{ all: 7 }], objects));
  assert.ok(!Campaign.goalsMet([{ code: 7, x: 3, z: 4 }], objects));
});

test('damaged progress is not taken', () => {
  assert.deepStrictEqual(Campaign.check('x'), Campaign.empty());
  const p = Campaign.check({ stage: [1, -1, 'a'], done: [3, 3, 'x'], score: -5, kills: 2 });
  assert.deepStrictEqual(p, { stage: [1, 0, 0, 0], done: [3], completed: 0, kills: 2, score: 0, awards: [] });
});

test('a mission counts only when landed, and medals come with war updates and crashes', () => {
  const two = { theatres: [campaign.theatres[0], campaign.theatres[0]], missions: campaign.missions };
  const flight = (p, id, ending, theatre = 1) => Campaign.record(two, p, { theatre, id, success: true, ending, score: 0, kills: 0 });
  let p = flight(Campaign.empty(), 1, 'ejected');
  assert.deepStrictEqual([p.completed, p.awards], [0, []]);
  p = flight(p, 1, 'crashed');
  assert.deepStrictEqual([p.completed, p.awards], [0, [0]]);
  p = flight(flight(p, 1, 'landed'), 2, 'landed');
  assert.deepStrictEqual(p.awards, [0, 1]);
  assert.deepStrictEqual(flight(Campaign.empty(), 1, 'crashed', 0).awards, [], 'the test range');
});
