'use strict';
// The missions, headless: which a pilot is offered, whether the goals are met, and what is kept.
(function () {
  const empty = () => ({ stage: [0, 0, 0, 0], done: [], completed: 0, kills: 0, score: 0, awards: [] });
  // Medals by number: 0 the Purple Heart, 1-5 one for each war update a pilot gets through.

  // Mission numbers of a theatre's war stage that a pilot of this rank is offered.
  function offered(campaign, theatre, progress, rank) {
    const stages = campaign.theatres[theatre].stages, at = stages[Math.min(progress.stage[theatre], stages.length - 1)];
    return Array.from({ length: at.to - at.from }, (_, i) => at.from + i)
      .filter((id) => campaign.missions[id] && campaign.missions[id].level <= rank).slice(0, 10);
  }

  // objects: [{ code, x, z, destroyed }] of the theatre with its mission's units, after the flight.
  function goalsMet(goals, objects) {
    return goals.every((g) => {
      if (g.all !== undefined) return objects.every((o) => o.code !== g.all || o.destroyed);
      if (g.count !== undefined) return objects.filter((o) => o.code === g.code && o.destroyed).length >= g.count;
      return objects.some((o) => o.code === g.code && o.x === g.x && o.z === g.z && o.destroyed);
    });
  }

  // Whether a mission counts: its goals met and the plane brought down to a stop.
  const counted = (result) => result.success && result.ending === 'landed';

  // The progress after a flight of mission `id`.
  function record(campaign, progress, result) {
    const { theatre, id, score, kills, ending } = result;
    const next = { ...progress, stage: [...progress.stage], done: [...progress.done], awards: [...progress.awards] };
    const award = (medal) => { if (!next.awards.includes(medal)) next.awards.push(medal); };
    // Nothing happens to a pilot on the Arizona test range.
    if (ending === 'crashed' && theatre !== 0) award(0);
    next.score += score;
    next.kills += kills;
    if (!counted(result) || !id) return next;
    next.completed += 1;
    if (!next.done.includes(id)) next.done.push(id);
    const stages = campaign.theatres[theatre].stages, at = stages[next.stage[theatre]];
    if (at && next.stage[theatre] + 1 < stages.length && next.done.filter((n) => n >= at.from && n < at.to).length >= at.need) { next.stage[theatre] += 1; if (next.stage[theatre] <= 5) award(next.stage[theatre]); }
    return next;
  }

  // Stored progress may be old or damaged.
  function check(saved) {
    const out = empty(), whole = (v, max) => Number.isInteger(v) && v >= 0 && v <= max;
    if (!saved || typeof saved !== 'object') return out;
    if (Array.isArray(saved.stage)) out.stage = out.stage.map((_, i) => (whole(saved.stage[i], 20) ? saved.stage[i] : 0));
    if (Array.isArray(saved.done)) out.done = [...new Set(saved.done.filter((n) => whole(n, 97)))];
    if (Array.isArray(saved.awards)) out.awards = [...new Set(saved.awards.filter((n) => whole(n, 5)))];
    for (const key of ['completed', 'kills', 'score']) if (whole(saved[key], 1e9)) out[key] = saved[key];
    return out;
  }

  const Campaign = { empty, offered, goalsMet, counted, record, check };
  if (typeof module !== 'undefined') module.exports = Campaign;
  else globalThis.Campaign = Campaign;
})();
