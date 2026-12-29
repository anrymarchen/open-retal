'use strict';
// A theatre with one of its mission groups in it: the group's ground units join the scenery,
// so that they are drawn, locked, hit and scored like it. Only the units: their routes,
// firing and the mission's goals are not ported. The group 0 is the quick mission, which has
// none and keeps its aircraft. A group's aircraft (type code 52h) are not ground units: they
// fly, from where the group places them, and its other aircraft are taken away.
function missionData(data, theatre, group) {
  const s16 = (v) => (v << 16) >> 16;
  const units = group && data.theatres[theatre].missions[group - 1];
  if (!units) return data;
  const first = data.scenery.length;
  const flies = (u) => !!data.units[u.type] && data.units[u.type].code === 0x52;
  const planes = units.filter(flies);
  const ground = units.filter((u) => !flies(u)), fixed = data.theatres[theatre].scenery.length;
  // Vehicles with a route drive it, each with a copy of its shape for every way it can face
  // (the program turns them): north as the game has it, east, south, west.
  const routes = (data.routes && data.routes[theatre] && data.routes[theatre][group - 1]) || {};
  const models = data.models ? [...data.models] : [], turned = [], moving = [], known = new Map();
  const TURNS = [(x, y, z) => [x, y, z], (x, y, z) => [z, y, -x], (x, y, z) => [-x, y, -z], (x, y, z) => [-z, y, x]];
  const facesOf = (type) => {
    if (!known.has(type)) {
      const unit = data.units[type];
      known.set(type, TURNS.map((turn, face) => {
        if (!face || !data.models) return first + type;
        turned.push({ ...unit, size: unit.size && (face % 2 ? [unit.size[2], unit.size[1], unit.size[0]] : unit.size),
          levels: unit.levels.map((l) => (l[1] == null ? l : [l[0], models.push({ ...data.models[l[1]], verts: data.models[l[1]].verts.map((v) => turn(...v)) }) - 1])) });
        return first + data.units.length + turned.length - 1;
      }));
    }
    return known.get(type);
  };
  const placedUnits = ground.map((u, k) => {
    const unit = data.units[u.type], route = unit && routes[unit.code];
    if (!route) return { type: first + u.type, pos: u.pos };
    const lead = route.find((op) => op.to || op.at), faces = facesOf(u.type);
    const to = lead.to || [s16(lead.at[0] - u.pos[0] - 32768), s16(lead.at[1] - u.pos[2] - 32768)];
    const face = Math.abs(to[0]) > Math.abs(to[1]) ? (to[0] > 0 ? 1 : 3) : (to[1] < 0 ? 2 : 0);
    moving.push({ i: fixed + k, route, faces });
    return { type: faces[face], pos: u.pos };
  });
  return {
    ...data,
    aircraft: planes.length ? data.aircraft : null,
    aircraftAt: planes.map((u) => u.pos),
    unitsFrom: data.theatres[theatre].scenery.length, // where the units start in the theatre
    scenery: [...data.scenery, ...data.units, ...turned],
    models: data.models && models,
    moving,
    theatres: data.theatres.map((t, i) => (i !== theatre ? t : { ...t, scenery: [...t.scenery, ...placedUnits] })),
  };
}
// Every object of the theatre with whether the flight destroyed it, for the mission's goals.
function tally(world, theatre, arms) {
  const changed = arms.scenery[theatre];
  const fixed = world.theatres[theatre].scenery.map((r, i) => ({
    code: world.scenery[r.type].code, x: (r.pos[0] + 32768) & 0xffff, z: (r.pos[2] + 32768) & 0xffff,
    destroyed: !!changed[i] && (changed[i].removed || changed[i].hp <= 0 || changed[i].shape !== r.type),
  }));
  return fixed.concat(arms.aircraft.map((a) => ({ code: world.aircraft.code, x: -1, z: -1, destroyed: !!(a.gone || a.falling) })));
}
if (typeof module !== 'undefined') module.exports = { missionData, tally };
