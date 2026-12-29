'use strict';
// Flights with random keys that find something to fight, for the comparisons of the C fight with
// the JavaScript's (combat.js, frames.js, looks.js). native/tools/replay.h flies them again in C.
const fs = require('fs'), path = require('path');
const root = path.join(__dirname, '..', '..');
const R = require(path.join(root, 'tools/trial/retal'));
const { locate } = require(path.join(root, 'tools/trial/files'));
const { loadClassicData } = require(path.join(root, 'src/classic/load'));
const { missionData } = require(path.join(root, 'src/classic/mission'));
const Flight = require(path.join(root, 'src/flight/core'));
const Combat = require(path.join(root, 'src/combat/core'));
const Threat = require(path.join(root, 'src/combat/threat'));

const found = locate(root);
const data = loadClassicData(R.openGame(found.dir, found.files));
const tables = Flight.loadTables(fs.readFileSync(found.files['X.EXE']));
const core = Flight.createCore(tables);

let seed = 0;
const dice = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) % n; };
const s16 = (v) => (v << 16) >> 16;

// As the trial page does to the flight (tools/trial/classic-page.html).
function hurt(flight, { damage, crashed }, ticks) {
  if (crashed) return { ...flight, ending: 1, reason: 'object' };
  const fire = Threat.DAMAGE.fuelLeak | Threat.DAMAGE.fatal;
  if (!(damage & (Threat.DAMAGE.engine | fire))) return flight;
  const n = { ...flight };
  if (damage & Threat.DAMAGE.engine) n.engine |= 8;
  if (damage & fire) n.fuel = Math.max(0, n.fuel - 8 * ticks);
  return n;
}

const KEYS = ['fire', 'next', 'chaff', 'flare', 'search', 'radar'];

// Flies the fight; after every step each({ i, world, combat, arms, flight, view }). Returns the
// script of the flight for the C program.
function fight(theatre, group, counted, from, steps, each) {
  seed = from;
  const world = missionData(data, theatre, group);
  const combat = Combat.createCombat(world, { counting: counted });
  const stores = counted ? Array.from({ length: 9 }, () => dice(5)) : null;
  let arms = combat.start(theatre);
  if (stores) arms = { ...arms, stores: stores.slice() };
  let flight = core.start('air', theatre), held = {}, input = `${theatre} ${group} ${counted ? 1 : 0} ${(stores || Array(9).fill(0)).join(' ')}\n`;
  for (let i = 0; i < steps; i++) {
    let warp = '-';
    // Now and then: straight to something to fight, a little short of it and facing north.
    if (i % 250 === 10) {
      const ground = world.unitsFrom === undefined ? [] : combat.placed[theatre].slice(world.unitsFrom);
      const flying = arms.aircraft.filter((a) => !a.gone);
      const air = flying.length && (!ground.length || dice(2));
      const list = air ? flying : ground.length && dice(4) ? ground : combat.placed[theatre];
      const o = list[dice(list.length)];
      const [ox, oz] = air ? [o.x >>> 16, o.z >>> 16] : [o.x, o.z];
      const x = s16(ox), z = s16(oz - (400 + dice(2500))), alt = air ? Math.max(100, -s16(o.y >>> 16)) : 60 + dice(600);
      flight = { ...core.start('air', theatre), x: x & 0xffff, xExt: x < 0 ? 0xff : 0, z: z & 0xffff, zExt: z < 0 ? 0xff : 0, alt, heading: 0 };
      warp = `${flight.x} ${flight.xExt} ${flight.z} ${flight.zExt} ${flight.alt} ${flight.heading}`;
    }
    if (dice(30) === 0) { const k = dice(32); held = { left: !!(k & 1), right: !!(k & 2), up: !!(k & 4) && !(k & 16), down: !!(k & 8) && !(k & 16) }; }
    if (dice(40) === 0) held = {};
    const ticks = 2 + dice(3);
    const controls = {};
    let bits = 0;
    KEYS.forEach((key, k) => { if (dice([4, 60, 40, 40, 25, 90][k]) === 0) { controls[key] = true; bits |= 1 << k; } });
    input += `${+!!held.left} ${+!!held.right} ${+!!held.up} ${+!!held.down} ${ticks} ${bits} ${warp}\n`;
    flight = core.advance(flight, { ...held, events: [] }, ticks);
    if (!flight.ending) {
      arms = combat.advance(arms, flight, controls, ticks);
      flight = hurt(flight, combat.view(arms), ticks);
    }
    each({ i, world, combat, arms, flight, view: combat.view(arms) });
    if (flight.ending) { // on again from the start, with the fight as it is
      flight = core.start('air', theatre);
      input += 'restart\n';
      arms = { ...arms, crashed: false };
    }
  }
  return input;
}

// Every area's quick mission and each of its missions, every other one with counted stores.
function fights() {
  const all = [];
  let from = 1;
  for (let theatre = 0; theatre < 4; theatre++) {
    const groups = [0].concat(data.theatres[theatre].missions.map((g, i) => (g.length ? i + 1 : 0)).filter(Boolean));
    for (const group of groups) all.push({ theatre, group, counted: from % 2 === 0, from: from++ * 7919 });
  }
  return all;
}

// What a picture of a fight can show: its explosions, missiles, decoys, aircraft, damaged objects
// and driving vehicles, where each is (x, altitude, z).
function things({ world, combat, arms, view }) {
  const out = [], theatre = arms.theatre;
  const air = (p) => [s16(p.x >>> 16), -s16(p.y >>> 16), s16(p.z >>> 16)];
  for (const [kind, list] of [['explosion', view.explosions], ['incoming', view.incoming], ['missile', view.missiles], ['decoy', view.decoys], ['aircraft', view.aircraft]]) {
    for (const p of list) out.push({ kind, at: air(p) });
  }
  for (const i of Object.keys(view.scenery)) { const o = combat.placed[theatre][i]; out.push({ kind: 'damaged', at: [s16(o.x), 0, s16(o.z)] }); }
  for (const i of Object.keys(view.moved)) out.push({ kind: 'vehicle', at: [s16(Math.round(view.moved[i].x) & 0xffff), 0, s16(Math.round(view.moved[i].z) & 0xffff)] });
  return out;
}

// Snapshots of fights with something to see: each from the cockpit, from low down near one of its
// things and from the ground. every: one fight in that many. take(snapshot) gets { theatre, script,
// group, step, world, view, eye: { kind, x, z, altitude, heading, pitch, bank } }; scripts are written to dir.
function snapshots(dir, every, steps, take) {
  fs.mkdirSync(dir, { recursive: true });
  let random = 1;
  const roll = () => { random = (Math.imul(random, 1103515245) + 12345) >>> 0; return (random >>> 8) / 16777216; };
  fights().forEach(({ theatre, group, counted, from }, n) => {
    if (n % every) return;
    const script = path.join(dir, `fight-${n}.txt`), kinds = {};
    let next = 0;
    const input = fight(theatre, group, counted, from, steps, (now) => {
      if (now.i < next) return;
      const list = things(now);
      if (!list.length) return;
      next = now.i + 40;
      const common = { theatre, group, script, step: now.i + 1, world: now.world, view: now.view };
      const own = Flight.pose(now.flight);
      take({ ...common, eye: { kind: 'cockpit', x: own.x, z: own.z, altitude: own.altitude, heading: own.heading, pitch: own.pitch, bank: own.bank } });
      // The kind seen least often, so that each gets its turn.
      const thing = list.sort((a, b) => (kinds[a.kind] || 0) - (kinds[b.kind] || 0))[0];
      kinds[thing.kind] = (kinds[thing.kind] || 0) + 1;
      for (const [where, altitude] of [['low', 5 + roll() * 200], ['ground', 0]]) {
        const away = 80 + roll() * 900, heading = roll() * 360, a = heading * Math.PI / 180;
        take({ ...common, eye: { kind: `${where} ${thing.kind}`, x: thing.at[0] - away * Math.sin(a), z: thing.at[2] - away * Math.cos(a), altitude, heading,
          pitch: Math.max(-60, Math.min(60, Math.atan2(thing.at[1] - altitude, away) * 180 / Math.PI)), bank: 0 } });
      }
    });
    fs.writeFileSync(script, input);
  });
}

module.exports = { fight, fights, snapshots, data, found, root };
