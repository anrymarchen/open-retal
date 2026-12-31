// The enemy's planes when the advanced flight model moves them, and what goes together (docs/combat.md, "Three parts").
// Who flies them is in ai.c, how a plane flies in ../flight_advanced.c, what breaks in breakup.c. The original's planes are
// moved by the original's own rules (rules.c, threat.c), pilot and motion in one.
#include <math.h>
#include <stdlib.h>

#include "../flight_advanced.h"
#include "combat.h"

enum { PRESSED = 200, BESIDE = 250 }; // units: planes nearer than this are pressed apart; those on one spot start so far apart

bool combat_fits(bool advanced, int pilots) { return pilots == (advanced ? PILOTS_OURS : PILOTS_ORIGINAL); }

bool combat_crew(Combat *c, const FlightTables *flight, int pilots) {
  const bool fits = pilots == PILOTS_FITTING || combat_fits(flight, pilots);
  c->flight = flight;
  c->pilots = fits && pilots != PILOTS_FITTING ? pilots : flight ? PILOTS_OURS : PILOTS_ORIGINAL;
  return fits;
}

// The aircraft's record, as the rest of the fight reads it, from its flight.
static void show(const CombatTables *t, Aircraft *a) {
  const FlightState *f = &a->flight;
  Mover *m = &a->m;
  m->x = (int32_t)((uint32_t)f->x << 16 | (uint32_t)f->xLo);
  m->y = (int32_t)(0u - (uint32_t)(f->alt * 65536 + f->altFrac));
  m->z = (int32_t)((uint32_t)f->z << 16 | (uint32_t)f->zLo);
  m->pitch = ~((f->pitch >> 5) & 0x7fe) & 0x7fe;
  m->heading = ~((f->heading >> 5) & 0x7fe) & 0x7fe;
  m->bank = (f->bank >> 5) & 0x7fe;
  m->ha = m->heading << 5;
  m->pa = m->ra = 0;
  m->speed = f->speed;
  combat_forward(t, m->pitch, m->heading, m->v);
}

static void takes(const CombatTables *t, CombatState *s, int j) {
  Aircraft *a = &s->aircraft[j];
  FlightState f = { 0 };
  f.plane = a->bomber ? PLANE_BOMBER : PLANE_MIG;
  f.x = word16(a->m.x) & 0xffff; f.xLo = a->m.x & 0xffff;
  f.z = word16(a->m.z) & 0xffff; f.zLo = a->m.z & 0xffff;
  // Many a mission has them begin on the ground: there the wheels would have them.
  const int32_t height = -a->m.y;
  f.alt = height >> 16; f.altFrac = height & 0xffff;
  if (!a->falling && f.alt < LOWEST) { f.alt = (int)LOWEST; f.altFrac = 0; }
  // Some missions put several on one spot: they line up beside each other instead.
  for (int k = 0; k < j; k++) {
    const Mover *o = &s->aircraft[k].m;
    if (s->aircraft[k].gone || a->falling) continue;
    if (abs(s16(f.x - word16(o->x))) < BESIDE && abs(s16(f.z - word16(o->z))) < BESIDE && abs(f.alt + s16(word16(o->y))) < BESIDE) { f.x = (f.x + BESIDE) & 0xffff; k = -1; }
  }
  f.pitch = (0x7fe - a->m.pitch) << 5 & 0xffff;
  f.heading = (0x7fe - a->m.heading) << 5 & 0xffff;
  f.bank = a->m.bank << 5 & 0xffff;
  f.speed = a->m.speed;
  f.throttle = 400;
  a->flight = f;
  a->flown = true;
  ai_begins(s, j);
  show(t, a);
}

static void moves(const Combat *c, CombatState *s, int j, const FlightControls *stick, int dt) {
  Aircraft *a = &s->aircraft[j];
  FlightState *f = &a->flight;
  *f = flight_advance_advanced(c->flight, f, stick, dt, 0);
  // The last resort against flying through another: air pressed between them, up and down.
  for (int k = 0; !a->falling && k < s->aircraft_count; k++) {
    const Aircraft *o = &s->aircraft[k];
    const int east = s16(f->x - word16(o->m.x)), up = f->alt + s16(word16(o->m.y)), north = s16(f->z - word16(o->m.z));
    if (k == j || o->gone || o->falling || abs(east) > PRESSED || abs(north) > PRESSED || abs(up) > PRESSED / 2) continue;
    f->alt += (up > 0 || (!up && k < j) || f->alt < LOWEST ? 2 : -2) * dt;
  }
  if (!a->falling && (f->ending || f->alt < 40)) { // cannot happen by the rules above; and if, it is no crash
    f->ending = f->reason = 0;
    f->alt = 40;
    f->pitch = 1024;
    f->bank = 0;
    f->air = (FlightAir){ 0 };
  }
  show(c->t, a);
  if (a->falling && (f->ending || f->alt <= 20)) a->m.y = 0;
}

void planes_fly(const Combat *c, CombatState *s, int j, const Plane3 *player, int dt) {
  if (!s->aircraft[j].flown) takes(c->t, s, j);
  const FlightControls stick = ai_decides(c, s, j, player, dt);
  moves(c, s, j, &stick, dt);
}
