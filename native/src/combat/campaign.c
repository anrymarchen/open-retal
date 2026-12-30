// The missions' outcomes and the pilot's progress (port of src/menu/campaign.js, and tally() of
// src/classic/mission.js).
#include <string.h>

#include "combat.h"

int combat_tally(const Combat *c, const CombatState *s, Tally *out, int room) {
  int n = 0;
  for (int i = 0; i < c->object_count && n < room; i++) {
    const Placed *r = &c->m->data.world.theatres[c->m->theatre].scenery.records[i];
    const Changed *o = &s->scenery[i];
    out[n++] = (Tally){ c->shapes[r->type]->code, (r->pos[0] + 32768) & 0xffff, (r->pos[2] + 32768) & 0xffff,
      o->set && (o->removed || o->hp <= 0 || o->shape != r->type) };
  }
  for (int j = 0; j < s->aircraft_count && n < room; j++) {
    out[n++] = (Tally){ c->shapes[s->aircraft[j].bomber ? c->bomber_shape : c->air_shape]->code, -1, -1, s->aircraft[j].gone || s->aircraft[j].falling };
  }
  return n;
}

bool campaign_goals_met(const Goal *goals, int goal_count, const Tally *objects, int object_count) {
  for (int k = 0; k < goal_count; k++) {
    const Goal *g = &goals[k];
    int destroyed = 0;
    bool left = false, there = false;
    for (int i = 0; i < object_count; i++) {
      const Tally *o = &objects[i];
      if (o->code != g->code) continue;
      if (!o->destroyed) left = true;
      else {
        destroyed++;
        if (o->x == g->x && o->z == g->z) there = true;
      }
    }
    if (g->kind == GOAL_ALL ? left : g->kind == GOAL_COUNT ? destroyed < g->count : !there) return false;
  }
  return true;
}

int campaign_offered(const Campaign *c, int theatre, const Progress *p, int rank, int out[OFFERED_MAX]) {
  const Theatre_ *t = &c->theatres[theatre];
  if (!t->stage_count) return 0;
  const Stage *at = &t->stages[p->stage[theatre] < t->stage_count ? p->stage[theatre] : t->stage_count - 1];
  int n = 0;
  for (int id = at->from; id < at->to && id < MISSIONS && n < OFFERED_MAX; id++) {
    if (c->missions[id].exists && c->missions[id].level <= rank) out[n++] = id;
  }
  return n;
}

static void award(Progress *p, int medal) {
  for (int i = 0; i < p->award_count; i++) if (p->awards[i] == medal) return;
  if (p->award_count < AWARDS) p->awards[p->award_count++] = medal;
}

// F735-F7BE.
int campaign_outcome_line(const FlightResult *r) {
  const int done = r->success ? 1 : 0;
  switch (r->ending) {
    case ENDING_EJECTED: return done;
    case ENDING_FORCED_OUT: return 2 + done;
    case ENDING_LANDED: return 4 + done;
    case ENDING_CRASHED: return 6 + done;
    case ENDING_COLLIDED: return 8 + done;
    case ENDING_NUKED: return 11;
    case ENDING_DEFECTED: return 12 + done;
    case ENDING_DAMAGED: return 14;
    case ENDING_NOT_FLOWN: return done ? 7 : 15;
    case ENDING_NO_LANDING: return 16;
  }
  return 4;
}

int campaign_flight_points(int score) { return score <= 0 ? 0 : (score < 50000 ? score : 50000) / 20; } // F6FC-F711

// What the flight does to the pilot (F4D8-F67B). Not here: capture on the enemy's ground, whose rule is not
// read yet.
static Verdict judge(Progress *p, const FlightResult *r, int rank) {
  Verdict v = { .line = campaign_outcome_line(r) };
  const bool home = r->ending == ENDING_LANDED, air = r->ending == ENDING_NO_LANDING && r->chance >= 0x20;
  if (r->success && (home || air)) {
    if ((home || r->chance < 0x80) && p->service < 15) p->service++;
    if (p->luck < 21) p->luck++;
  }
  int cost = v.line == 0 ? 5 : v.line == 1 ? 7 : v.line == 14 || v.line == 15 ? 4 : 0;
  if (v.line >= 6 && v.line <= 9) {
    if (p->luck < 7) v.killed = v.closed = true;
    else p->luck -= 7, v.spared = true;
  }
  if (r->ending == ENDING_NUKED) { // F5AA: costs 100 of a luck of at most 21
    v.killed = true;
    if (r->god) return v; // the file stays as it was
    v.closed = true;
  }
  if (r->ending == ENDING_DEFECTED) v.closed = true;
  if (!v.closed) {
    if (r->score < 0) cost += 5 + rank / 2, v.warned = true;
    if (p->service < cost) v.court = v.closed = true;
    else p->service -= cost;
  }
  if (v.killed) award(p, 0);
  return v;
}

Verdict campaign_record(const Campaign *c, Progress *p, const FlightResult *r, int rank) {
  const Verdict v = judge(p, r, rank);
  // A closed file is deleted once its outcome has been shown (menu.c).
  if (v.closed) p->service = SERVICE_START, p->luck = LUCK_START;
  if (r->extras) p->barred = true;
  else p->score += campaign_flight_points(r->score);
  if (r->success && !r->extras) p->score += 2 * c->missions[r->id].value * c->rank_factor[rank];
  if (p->score > 999999) p->score = 999999;
  p->kills += r->kills;
  // As the original (F4D8), however the flight ended.
  if (!r->success || v.closed || v.killed || !r->id) return v;
  p->completed++;
  bool known = false;
  for (int i = 0; i < p->done_count; i++) known = known || p->done[i] == r->id;
  if (!known && p->done_count < MISSIONS) p->done[p->done_count++] = r->id;
  const Theatre_ *t = &c->theatres[r->theatre];
  if (p->stage[r->theatre] >= t->stage_count) return v;
  const Stage *at = &t->stages[p->stage[r->theatre]];
  int done = 0;
  for (int i = 0; i < p->done_count; i++) done += p->done[i] >= at->from && p->done[i] < at->to;
  if (p->stage[r->theatre] + 1 < t->stage_count && done >= at->need) {
    p->stage[r->theatre]++;
    if (p->stage[r->theatre] <= 5) award(p, p->stage[r->theatre]);
  }
  return v;
}

// Keeps the values in range, each once.
static int unique(int *list, int count, int room, int max) {
  int n = 0;
  for (int i = 0; i < count && i < room; i++) {
    bool seen = list[i] < 0 || list[i] > max;
    for (int k = 0; k < n && !seen; k++) seen = list[k] == list[i];
    if (!seen) list[n++] = list[i];
  }
  return n;
}

void campaign_check(Progress *p) {
  for (int i = 0; i < THEATRE_COUNT; i++) if (p->stage[i] < 0 || p->stage[i] > STAGES) p->stage[i] = 0;
  p->done_count = unique(p->done, p->done_count, MISSIONS, MISSIONS - 1);
  p->award_count = unique(p->awards, p->award_count, AWARDS, AWARDS - 1);
  if (p->service < 0 || p->service > 15) p->service = SERVICE_START;
  if (p->luck < 0 || p->luck > 21) p->luck = LUCK_START;
  int *const counts[3] = { &p->completed, &p->kills, &p->score };
  for (int i = 0; i < 3; i++) if (*counts[i] < 0 || *counts[i] > 1000000000) *counts[i] = 0;
}
