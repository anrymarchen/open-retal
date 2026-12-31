// The enemy's aircraft flown by the laws of the player's advanced model (docs/combat.md, "Flown by the advanced model").
// Ours, optional. Where they want to go and when they shoot is still the original's (threat.c, core.c): a pilot here moves
// stick and throttle to get there, keeps off the ground and away from other planes, and flight_advanced.c does the rest.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../flight_advanced.h"
#include "combat.h"

// ---- What to tune ---------------------------------------------------------------------------------
static const double
  LOWEST = 200,        // units of height (4 feet each) the pilot goes down to
  LOOK_DOWN = 1.3,     // seconds of its dive kept in hand above that, and what rolling upright takes, besides the pull-out
  STEEPEST = 0.5,      // the steepest it dives, as the sine: 30 degrees
  APART = 450,         // units: planes that would pass nearer than this turn away from each other
  STEP = 100,          // units of height between one plane's way and the next one's, and so on for STEPS of them
  LOOK_AHEAD = 3.0,    // seconds before they would
  EAGER = 2.0,         // how fast the nose is brought round: so many times the angle that is left, a second
  ROLLS = 3.0,         // the same for the bank
  WEAKEST = 0.4;       // of a full pull, for the least of the original's bank limits; the greatest gives all of it
static const double FALL = 155;           // units a second a second (flight_advanced.c)
static const double UNITS = 1.5625 / 8;   // units a second, for each unit of speed
static const double DEGREE = 3.14159265358979323846 / 180;
enum { BESIDE = 250, STEPS = 6, IDLE = 135, FULL = 500, SLEW = 6 };

static double dot(const double a[3], const double b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static double unit(double a[3]) {
  const double l = sqrt(dot(a, a));
  for (int i = 0; i < 3 && l > 0; i++) a[i] /= l;
  return l;
}
static double limit(double v, double low, double high) { return v < low ? low : v > high ? high : v; }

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

void pilot_takes(const CombatTables *t, CombatState *s, int j) {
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
  a->wish = a->m.speed;
  a->flight = f;
  a->flown = true;
  show(t, a);
}

// What keeps it away from the others: a push on the way it wants to go. Those it would pass closely turn the other way.
static void keep_apart(const CombatState *s, int self, const Plane3 *player, const double at[3], const double going[3], double want[3]) {
  for (int j = -1; j < s->aircraft_count; j++) {
    const Aircraft *o = j < 0 ? NULL : &s->aircraft[j];
    if (j == self || (o && (o->gone || o->falling))) continue;
    const int32_t x = o ? o->m.x : player->x, y = o ? o->m.y : player->y, z = o ? o->m.z : player->z;
    const int *v = o ? o->m.v : player->v;
    const double speed = (o ? o->m.speed : player->speed) * UNITS / 32768;
    double off[3] = { s16((x >> 16) - (int)at[0]), -y / 65536.0 - at[1], s16((z >> 16) - (int)at[2]) };
    const double drifts[3] = { v[0] * speed - going[0], -v[1] * speed - going[1], v[2] * speed - going[2] };
    double now[3] = { off[0], off[1], off[2] };
    const bool beside = unit(now) < 1.5 * APART;
    const double towards = dot(want, now);
    if (beside && towards > 0) for (int i = 0; i < 3; i++) want[i] -= now[i] * towards; // no turning into one flying beside it
    const double closing = dot(drifts, drifts), when = closing > 1 ? limit(-dot(off, drifts) / closing, 0, LOOK_AHEAD) : 0;
    for (int i = 0; i < 3; i++) off[i] += drifts[i] * when;
    double passes = unit(off);
    if (passes >= APART) continue;
    if (passes < 1) { off[0] = j < self ? -0.8 : 0.8; off[1] = j < self ? -0.6 : 0.6; off[2] = 0; } // on the same spot: one goes up, one down
    const double push = 3 * (1 - passes / APART) * (1 - when / (LOOK_AHEAD + 1));
    for (int i = 0; i < 3; i++) want[i] -= off[i] * push;
  }
}

void pilot_flies(const Combat *c, CombatState *s, int j, const Plane3 *player, int dt) {
  Aircraft *a = &s->aircraft[j];
  FlightState *f = &a->flight;
  const FlightReach reach = flight_reach(f->plane);
  double nose[3], top[3], right[3];
  flight_axes(f, nose, top);
  for (int i = 0; i < 3; i++) right[i] = top[(i + 1) % 3] * nose[(i + 2) % 3] - top[(i + 2) % 3] * nose[(i + 1) % 3];
  const double units = f->speed * UNITS, knots = f->speed / 8.0;
  FlightControls stick = { .stick = true };
  f->fuel = FUEL_FULL;

  if (a->falling) { // nobody flies it: the engine is dead, it rolls over and goes down
    f->throttle = 0;
    stick.roll = j & 1 ? 0.7 : -0.7;
    stick.pitch = -0.4 * top[1];
  } else {
    const double at[3] = { word16(a->m.x), f->alt + f->altFrac / 65536.0, word16(a->m.z) };
    double going[3], want[3] = { s16(a->goal[0] - (int)at[0]), fmax(-s16(a->goal[1]), LOWEST) + (a->attacking ? 0 : j % STEPS * STEP) - at[1], s16(a->goal[2] - (int)at[2]) };
    const double moved = f->air.path[0] * f->air.path[0] + f->air.path[1] * f->air.path[1] + f->air.path[2] * f->air.path[2];
    for (int i = 0; i < 3; i++) going[i] = moved > 0 ? (double)f->air.path[i] * 100 : nose[i] * units;
    if (unit(want) < 1) memcpy(want, nose, sizeof want);
    if (knots < 260) want[1] = fmin(want[1], 0.05); // no climbing without the speed for it
    keep_apart(s, j, player, at, going, want);
    unit(want);
    want[1] = fmax(want[1], -STEEPEST);

    // What the wings can turn it with now; slow, it saves its speed.
    const double thin = exp(-at[1] / 7500), able = reach.pull * limit((knots - 160) / 140, 0.25, 1) * thin;
    // The height a pull-out takes from here. Without it, up is the only way.
    const double down = limit(-fmin(going[1] / fmax(units, 1), nose[1]), 0, 1), round = units * units / (fmax(able, 0.5) * FALL);
    const double spare = at[1] - LOWEST - round * (1 - sqrt(1 - down * down)) * 1.3 - down * units * (LOOK_DOWN + acos(limit(top[1], -1, 1)) / DEGREE / reach.roll);
    const bool low = spare < 0;
    if (low) { // straight on and up
      const double flat = fmax(hypot(nose[0], nose[2]), 0.01);
      want[0] = nose[0] / flat; want[1] = limit(-spare / 200, 0, 0.5); want[2] = nose[2] / flat;
      keep_apart(s, j, player, at, going, want);
      want[1] = fmax(want[1], 0);
    }
    unit(want);

    // Towards it, across the nose.
    const double on = limit(dot(want, nose), -1, 1);
    double across[3];
    for (int i = 0; i < 3; i++) across[i] = want[i] - on * nose[i];
    if (unit(across) < 0.02 && on < 0) { across[0] = nose[2]; across[1] = 0; across[2] = -nose[0]; unit(across); } // right behind: level round
    const double strength = low ? 1 : WEAKEST + (1 - WEAKEST) * a->m.limit / 255.0;
    const double turn = fmin(acos(on) * EAGER * units / FALL, able * strength);
    // The lift that does it, and carries the weight. It never rolls over to pull downwards: these fights are low.
    double lift[3];
    for (int i = 0; i < 3; i++) lift[i] = across[i] * turn + (i == 1) - nose[1] * nose[i];
    lift[1] = fmax(lift[1], low ? 1 : 0.3 * (1 - nose[1] * nose[1]));
    const double over = atan2(dot(lift, right), dot(lift, top));
    stick.roll = limit(over / DEGREE * ROLLS / reach.roll, -1, 1);
    stick.pitch = limit(dot(across, top) * turn / reach.pull, fabs(over) > 60 * DEGREE ? 0 : -0.5, 1);

    const double power = low && down > 0.3 ? IDLE : f->speed < a->wish ? 380 + (a->wish - f->speed) * 0.6 : 380 - (f->speed - a->wish) * 0.6;
    const int throttle = (int)limit(power, IDLE, FULL), slew = SLEW * dt;
    f->throttle += throttle - f->throttle > slew ? slew : f->throttle - throttle > slew ? -slew : throttle - f->throttle;
    f->modes = f->speed > a->wish + 400 || (low && down > 0.3 && knots > 350) ? 2 : 0; // the brakes
  }
  *f = flight_advance_advanced(c->flight, f, &stick, dt, 0);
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
