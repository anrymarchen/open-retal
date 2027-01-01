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

static bool is_done(const Progress *p, int id) {
  for (int i = 0; i < p->done_count; i++) if (p->done[i] == id) return true;
  return false;
}

int campaign_offered(const Campaign *c, int theatre, const Progress *p, int rank, int out[OFFERED_MAX]) {
  const Theatre_ *t = &c->theatres[theatre];
  if (!t->stage_count) return 0;
  const Stage *at = &t->stages[p->stage[theatre] < t->stage_count ? p->stage[theatre] : t->stage_count - 1];
  int n = 0;
  for (int id = at->from; id < at->to && id < MISSIONS && n < OFFERED_MAX; id++) {
    if (c->missions[id].exists && (c->missions[id].level <= rank || is_done(p, id))) out[n++] = id;
  }
  return n;
}

// 94BE: how many of the stage's missions the rank allows or are done already, and how many of them are done.
static bool counted(const Campaign *c, int theatre, const Progress *p, int rank, int *listed, int *done) {
  const Theatre_ *t = &c->theatres[theatre];
  *listed = *done = 0;
  if (p->stage[theatre] + 1 >= t->stage_count) return false;
  const Stage *at = &t->stages[p->stage[theatre]];
  for (int id = at->from; id < at->to && id < MISSIONS; id++) {
    const bool known = is_done(p, id);
    *done += known;
    *listed += known || (c->missions[id].exists && c->missions[id].level <= rank);
  }
  return *listed && *done >= at->need;
}

bool campaign_done(const Progress *p, int id) { return is_done(p, id); }

// 8841: the rank shows too few missions for the day, or all it shows are done and there are more.
bool campaign_promotes(const Campaign *c, int theatre, const Progress *p, int rank) {
  const Theatre_ *t = &c->theatres[theatre];
  if (rank >= RANKS - 1 || p->stage[theatre] >= t->stage_count) return false;
  const Stage *at = &t->stages[p->stage[theatre]];
  int all = 0, listed = 0, done = 0;
  for (int id = at->from; id < at->to && id < MISSIONS; id++) {
    const bool known = is_done(p, id);
    all += c->missions[id].exists;
    done += known;
    listed += known || (c->missions[id].exists && c->missions[id].level <= rank);
  }
  return (done == listed && listed < all) || (at->need < 128 && at->need > listed); // 128: no day after this one
}

bool campaign_may_go_on(const Campaign *c, int theatre, const Progress *p, int rank) {
  int listed, done;
  return counted(c, theatre, p, rank, &listed, &done);
}

int campaign_front(const Progress *p, int theatre) { return FRONT_START + p->gain[theatre]; }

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
  if (!is_done(p, r->id) && p->done_count < MISSIONS) p->done[p->done_count++] = r->id;
  return v;
}

// 7545 and 75FF. The original draws lots; here the pilot's own record does, so that a saved game goes on the same way.
void campaign_go_on(const Campaign *c, int theatre, Progress *p, int rank) {
  int listed, done;
  if (!counted(c, theatre, p, rank, &listed, &done)) return;
  if (++p->stage[theatre] <= 5) award(p, p->stage[theatre]);
  const unsigned lot = ((unsigned)p->score * 31u + (unsigned)p->kills * 7u + (unsigned)p->completed * 17u + (unsigned)p->stage[theatre]) * 2654435761u >> 16;
  const int well = (done == listed ? 240 : done * 256 / listed) + (int)(lot % 64) - 32 - 159;
  const int before = campaign_front(p, theatre), front = before + (well < 0 ? -1 : well >= 32);
  if (front >= 0 && front < FRONTS) p->gain[theatre] = front - FRONT_START;
  const int now = campaign_front(p, theatre);
  p->news[theatre] = (now == before ? 9 : now > before ? 17 : 1) + (int)(lot >> 6) % 8;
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
  for (int i = 0; i < THEATRE_COUNT; i++) {
    if (p->gain[i] < -FRONT_START || p->gain[i] >= FRONTS - FRONT_START) p->gain[i] = 0;
    if (p->news[i] < 0 || p->news[i] >= 25) p->news[i] = 0;
  }
  p->done_count = unique(p->done, p->done_count, MISSIONS, MISSIONS - 1);
  p->award_count = unique(p->awards, p->award_count, AWARDS, AWARDS - 1);
  if (p->service < 0 || p->service > 15) p->service = SERVICE_START;
  if (p->luck < 0 || p->luck > 21) p->luck = LUCK_START;
  int *const counts[3] = { &p->completed, &p->kills, &p->score };
  for (int i = 0; i < 3; i++) if (*counts[i] < 0 || *counts[i] > 1000000000) *counts[i] = 0;
}
