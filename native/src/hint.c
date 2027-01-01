// The mission hint: ours, a choice in the launcher. What is left to destroy and where, in one line.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hint.h"

// Our names for the type codes the missions' goals use, each looked at in the game (2026-12-30).
static const struct { int code; const char *one, *many; } NAMES[] = {
  { 0x08, "BRIDGE", "BRIDGES" }, { 0x0d, "COOLING TOWER", "COOLING TOWERS" }, { 0x17, "POWER PLANT", "POWER PLANTS" },
  { 0x18, "FACTORY", "FACTORIES" }, { 0x23, "BRIDGE", "BRIDGES" }, { 0x28, "LANDING SHIP", "LANDING SHIPS" },
  { 0x29, "AIRCRAFT CARRIER", "AIRCRAFT CARRIERS" }, { 0x2a, "RUNWAY", "RUNWAYS" }, { 0x2e, "STORAGE TANK", "STORAGE TANKS" },
  { 0x30, "RADAR", "RADARS" }, { 0x3f, "MISSILE SITE", "MISSILE SITES" }, { 0x45, "WARSHIP", "WARSHIPS" },
  { 0x52, "FIGHTER", "FIGHTERS" }, { 0x53, "BOMBER", "BOMBERS" }, { 0x54, "TANK", "TANKS" }, { 0x56, "CARGO SHIP", "CARGO SHIPS" },
  { 0x5f, "TRAIN", "TRAINS" }, { 0x60, "TRUCK", "TRUCKS" }, { 0x61, "TARGET BOARD", "TARGET BOARDS" }, { 0x62, "BUNKER", "BUNKERS" },
  { 0x68, "BRIDGE", "BRIDGES" }, { 0x96, "CRUISE MISSILE", "CRUISE MISSILES" },
};

const char *hint_name(int code, bool many) {
  for (size_t i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) if (NAMES[i].code == code) return many ? NAMES[i].many : NAMES[i].one;
  return NULL;
}

typedef struct { int code, left; char sector[3]; bool nearest; } Part;

// Where object i of the tally is now, in flight positions, as the plane's.
static void place_of(const Combat *c, const CombatState *s, int i, double *x, double *z) {
  if (i < c->object_count) {
    const Thing o = combat_object(c, s, i);
    *x = (int16_t)(uint16_t)o.x;
    *z = (int16_t)(uint16_t)o.z;
  } else {
    *x = s->aircraft[i - c->object_count].m.x / 65536.0;
    *z = s->aircraft[i - c->object_count].m.z / 65536.0;
  }
}

// Object i is scenery on the player's own side: nearer to a base of his than to any of the enemy's.
// The game marks no sides; what a mission brings along itself is always the enemy's.
static bool is_ours(const Combat *c, const CombatState *s, const Bases *bases, int i) {
  const int scenery = c->m->units_from >= 0 ? c->m->units_from : c->object_count;
  if (i >= scenery) return false;
  double x, z, best = INFINITY;
  bool ours = false;
  place_of(c, s, i, &x, &z);
  for (int b = 0; b < bases->count; b++) {
    const double d = hypot(x - bases->at[b].x, z - bases->at[b].z);
    if (d < best) best = d, ours = !bases->at[b].enemy;
  }
  return ours;
}

bool mission_hint(const Combat *c, const CombatState *s, const Goal *goals, int goal_count, const Bases *bases, double x, double z, char *out, size_t room) {
  static Tally tally[MAX_OBJECTS + MAX_AIRCRAFT];
  const int count = combat_tally(c, s, tally, MAX_OBJECTS + MAX_AIRCRAFT);
  Part parts[8];
  int n = 0;
  for (int k = 0; k < goal_count; k++) {
    const Goal *g = &goals[k];
    int left = 0, destroyed = 0, near = -1, theirs = 0;
    double best = 0;
    // "Any two storage tanks" counts the player's own as well: they are named only when there are not enough others.
    for (int i = 0; i < count && g->kind == GOAL_COUNT; i++) theirs += tally[i].code == g->code && (tally[i].destroyed || !is_ours(c, s, bases, i));
    const bool enough = g->kind == GOAL_COUNT && theirs >= g->count;
    for (int i = 0; i < count; i++) {
      const Tally *o = &tally[i];
      if (o->code != g->code || (g->kind == GOAL_AT && (o->x != g->x || o->z != g->z))) continue;
      if (o->destroyed) { destroyed++; continue; }
      if (enough && is_ours(c, s, bases, i)) continue;
      double ox, oz;
      place_of(c, s, i, &ox, &oz);
      const double d = (ox - x) * (ox - x) + (oz - z) * (oz - z);
      if (near < 0 || d < best) near = i, best = d;
      left++;
    }
    if (g->kind == GOAL_COUNT && g->count - destroyed < left) left = g->count - destroyed;
    if (g->kind == GOAL_AT && destroyed) left = 0;
    if (left <= 0) continue;
    Part p = { g->code, left, "", g->kind != GOAL_AT && left > 1 };
    double nx, nz;
    place_of(c, s, near, &nx, &nz);
    picture_sector_name(nx, nz, p.sector);
    int at = 0;
    while (at < n && (parts[at].code != p.code || strcmp(parts[at].sector, p.sector))) at++;
    if (at < n) parts[at].left += p.left;
    else if (n < (int)(sizeof parts / sizeof parts[0])) parts[n++] = p;
  }
  if (!n) return false;
  size_t used = (size_t)snprintf(out, room, "TARGET:");
  for (int i = 0; i < n && used < room; i++) {
    const Part *p = &parts[i];
    const char *name = hint_name(p->code, p->left > 1);
    char number[16] = "";
    if (p->left > 1) snprintf(number, sizeof number, " %d", p->left);
    used += (size_t)snprintf(out + used, room - used, "%s%s %s", i ? " -" : "", number, name ? name : "OBJECT");
    // Things in the same sector share its name.
    if (i + 1 == n || strcmp(p->sector, parts[i + 1].sector)) {
      if (used < room) used += (size_t)snprintf(out + used, room - used, " - %sSECTOR %s", p->nearest ? "NEAREST IN " : "", p->sector);
    }
  }
  return true;
}
