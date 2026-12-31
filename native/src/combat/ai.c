// The enemy's pilots for the advanced flight model (docs/combat.md, "Flown by the advanced model"). Ours, optional: the
// original's rules (threat.c) know nothing of weight, so nothing here goes by them. A pilot decides what to do (patrol, chase,
// evade), keeps off the ground and away from the others, and moves stick and throttle; flight_advanced.c does the rest.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../flight_advanced.h"
#include "combat.h"

// ---- What to tune ---------------------------------------------------------------------------------
// By the enemy's level (the pilot's rank; 1 in the quick mission). Nobody cheats: all of it is within what the plane can do.
static const struct Skill {
  double hard;   // how much of Ctrl's harder pull and roll he uses
  int reacts;    // ticks until he notices that somebody is behind him
  int reload;    // ticks between two of his missiles
  int most;      // missiles in the air at the player at once, by all of them
} SKILLS[5] = { { 0.5, 110, 1400, 1 }, { 0.65, 90, 1500, 1 }, { 0.8, 52, 850, 2 }, { 0.9, 40, 700, 3 }, { 1.0, 28, 550, 3 } };
static const double
  LOWEST = 200,        // units of height (4 feet each) a pilot goes down to
  OVER_FROM = 1500,    // units: lower than this he does not stay on his back
  LOOK_DOWN = 1.3,     // seconds of his dive kept in hand above that, and what rolling upright takes, besides the pull-out
  STEEPEST = 0.5,      // the steepest he dives, as the sine: 30 degrees
  APART = 450,         // units: planes that would pass nearer than this turn away from each other
  STEP = 100,          // units of height between one patrol's way and the next one's, and so on for STEPS of them
  LOOK_AHEAD = 3.0,    // seconds before they would
  EAGER = 3.0,         // how fast the nose is brought round: so many times the angle that is left, a second
  ROLLS = 3.5,         // the same for the bank
  TAILED = 2600,       // units: a plane this near behind him, nose on him, is a danger
  TOO_CLOSE = 900,     // units: nearer than this he drops back rather than shoot past
  NOSE_ON = 0.974;     // cosine of the angle between his nose and the target for a shot: 13 degrees
enum { CRUISE = 4000, CORNER = 3300, FASTEST = 6000, SLOWEST = 2400 }; // speeds, eighths of a knot: 500, 412, 750 and 300 kt
enum { NOT_BEFORE = 200, LOOKS = 64, NEXT_POINT = 128, IR_NEAR = 0x62, BREAKS = 170, LOCKED = 0x32 };

static const double FALL = 155;           // units a second a second (flight_advanced.c)
static const double UNITS = 1.5625 / 8;   // units a second, for each unit of speed
static const double DEGREE = 3.14159265358979323846 / 180;
enum { PRESSED = 200, BESIDE = 250, STEPS = 6, IDLE = 135, FULL = 500, SLEW = 6 };

static double dot(const double a[3], const double b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static double unit(double a[3]) {
  const double l = sqrt(dot(a, a));
  for (int i = 0; i < 3 && l > 0; i++) a[i] /= l;
  return l;
}
static double limit(double v, double low, double high) { return v < low ? low : v > high ? high : v; }
static bool beat(const CombatState *s, int dt, int every) { return s->clock / every != (s->clock - dt) / every; }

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

void ai_takes(const CombatTables *t, CombatState *s, int j) {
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
  a->evading = a->attacking = a->firing = false;
  a->side = j & 1 ? 1 : -1;
  a->alert = 0;
  a->ready = s->clock;
  show(t, a);
}

// ---- keeping apart, and off the ground --------------------------------------------------------------
// A push on the way he wants to go. Those he would pass closely turn the other way.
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
    if (o && beside && towards > 0) for (int i = 0; i < 3; i++) want[i] -= now[i] * towards; // no turning into one flying beside him
    const double closing = dot(drifts, drifts), when = closing > 1 ? limit(-dot(off, drifts) / closing, 0, LOOK_AHEAD) : 0;
    for (int i = 0; i < 3; i++) off[i] += drifts[i] * when;
    const double passes = unit(off), room = o ? APART : APART / 2; // he dares go nearer to his target
    if (passes >= room || (!o && when > 1.2)) continue;
    if (passes < 1) { off[0] = j < self ? -0.8 : 0.8; off[1] = j < self ? -0.6 : 0.6; off[2] = 0; } // on the same spot: one goes up, one down
    const double push = 4 * (1 - passes / room) * (1 - when / (LOOK_AHEAD + 1));
    for (int i = 0; i < 3; i++) want[i] -= off[i] * push;
  }
}

// ---- what to do ---------------------------------------------------------------------------------------
typedef struct {
  double nose[3], top[3], right[3], at[3], going[3], units; // of his own plane
  double off[3], to[3], far, on;   // to the player: the way there, the same with length 1, how far, and the cosine to his nose
  double his[3], hers;             // the player's nose, and the cosine between it and the way to this plane
} Sight;

static Sight look(const Aircraft *a, const Plane3 *player) {
  const FlightState *f = &a->flight;
  Sight w;
  flight_axes(f, w.nose, w.top);
  w.units = f->speed * UNITS;
  w.at[0] = word16(a->m.x); w.at[1] = f->alt + f->altFrac / 65536.0; w.at[2] = word16(a->m.z);
  const double moved = f->air.path[0] * f->air.path[0] + f->air.path[1] * f->air.path[1] + f->air.path[2] * f->air.path[2];
  for (int i = 0; i < 3; i++) {
    w.right[i] = w.top[(i + 1) % 3] * w.nose[(i + 2) % 3] - w.top[(i + 2) % 3] * w.nose[(i + 1) % 3];
    w.going[i] = moved > 0 ? (double)f->air.path[i] * 100 : w.nose[i] * w.units;
    w.his[i] = (i == 1 ? -1 : 1) * player->v[i] / 32768.0;
  }
  w.off[0] = s16(word16(player->x) - (int)w.at[0]);
  w.off[1] = -player->y / 65536.0 - w.at[1];
  w.off[2] = s16(word16(player->z) - (int)w.at[2]);
  memcpy(w.to, w.off, sizeof w.to);
  w.far = unit(w.to);
  w.on = dot(w.to, w.nose);
  w.hers = -dot(w.to, w.his);
  return w;
}

static bool missile_after(const Combat *c, const CombatState *s, int j) {
  for (int i = 0; i < s->missile_count; i++) if (s->missiles[i].target == c->object_count + j && !s->missiles[i].lure) return true;
  return false;
}

// Round the four points of the original's patrol, each at a height of his own.
static int patrol(CombatState *s, Aircraft *a, int j, const Sight *w, int dt, double want[3]) {
  if (beat(s, dt, NEXT_POINT) && combat_reached(&a->m, a->route[a->leg])) a->leg = (a->leg + 1) % 4;
  const int *p = a->route[a->leg];
  want[0] = s16(p[0] - (int)w->at[0]);
  want[1] = fmax(-s16(p[1]), LOWEST) + j % STEPS * STEP - w->at[1];
  want[2] = s16(p[2] - (int)w->at[2]);
  return CRUISE;
}

// A hard turn across the line to the danger and a little towards it, up or down with it; still there after a while, the
// other way round.
static int evade(CombatState *s, Aircraft *a, const Sight *w, double want[3]) {
  if (s->clock >= a->until) {
    a->side = -a->side;
    a->until = s->clock + BREAKS + combat_random(s) / 2;
  }
  want[0] = w->to[2] * a->side + 0.3 * w->to[0];
  want[1] = w->at[1] < 900 || (a->until & 4) ? 0.35 : -0.3;
  want[2] = -w->to[0] * a->side + 0.3 * w->to[2];
  return w->units < CORNER * UNITS ? FASTEST : CORNER;
}

// After the player: ahead of him to cut the corner, straight at him for a shot, behind him when too close; in front of him with no
// shot, round to his back. The second to come goes round wider to his back while the first keeps him busy.
static int chase(const CombatState *s, const Aircraft *a, int j, const Plane3 *player, const Sight *w, double want[3]) {
  int before = 0;
  for (int k = 0; k < s->aircraft_count; k++) {
    const Aircraft *o = &s->aircraft[k];
    if (k == j || o->gone || o->falling || !o->attacking) continue;
    before += hypot(s16(word16(player->x) - word16(o->m.x)), s16(word16(player->z) - word16(o->m.z))) < w->far;
  }
  const double his = player->speed * UNITS;
  double ahead = limit(w->far / fmax(w->units, 200), 0, 1.5) * 0.5 * his, aside = 0, over = 0;
  if (w->on > 0.8 && w->far > TOO_CLOSE) ahead *= 0.25;             // nearly on him: the nose goes on the target
  if (w->far < TOO_CLOSE) { ahead = -0.5 * his; over = 150; }       // about to shoot past: high and behind
  if (before && w->far > 2200) { ahead = -1200; aside = 900 * a->side; }
  else if (w->hers > 0 && w->on < 0.8 && w->far > TOO_CLOSE) ahead = -600, aside = 500 * a->side; // in front of him and the shot gone: round to his back, from his own side
  want[0] = w->off[0] + w->his[0] * ahead + w->his[2] * aside;
  want[1] = w->off[1] + w->his[1] * ahead + over;
  want[2] = w->off[2] + w->his[2] * ahead - w->his[0] * aside;
  if (w->at[1] + want[1] < LOWEST) want[1] = LOWEST - w->at[1];
  if (w->on < 0.5) return w->far > 3000 ? CRUISE : CORNER;          // the wings turn best at this speed
  if (w->far > 2500) return FASTEST;
  return (int)limit(player->speed + (w->far - TOO_CLOSE) * 0.8, SLOWEST, FASTEST);
}

static void shoot(const Combat *c, CombatState *s, Aircraft *a, const Sight *w, const struct Skill *skill, int near) {
  const int d = (int)(w->far * w->far / 65536);
  if (d >= near || w->on < NOSE_ON) return;
  s->lock_until = s->clock + LOCKED;
  if (a->left <= 0 || w->far < 500 || s->clock < a->ready || s->incoming_count >= skill->most || fabs((double)a->flight.air.lead) > 0.3) return;
  threat_shoot(c->t, s, a, d < IR_NEAR);
  a->left--;
  a->ready = s->clock + skill->reload;
}

// ---- the plane --------------------------------------------------------------------------------------
// Stick and throttle to go that way at that speed. hard: how much of the harder pull he uses, 0 to 1.
// apart: the push away from others, which counts near the ground too.
static FlightControls steer(FlightState *f, const Sight *w, double want[3], const double apart[3], int speed, double hard, int dt) {
  const FlightReach reach = flight_reach(f->plane);
  const double knots = f->speed / 8.0, thin = exp(-w->at[1] / 7500);
  // What the wings can turn it with now; slow, he saves its speed.
  const double pulls = reach.pull * (1 + 0.5 * hard), able = pulls * limit((knots - 150) / 130, 0.25, 1) * thin;
  // The height a pull-out takes from here. Without it, up is the only way.
  const double down = limit(-fmin(w->going[1] / fmax(w->units, 1), w->nose[1]), 0, 1), round = w->units * w->units / (fmax(fmin(able, reach.pull), 0.5) * FALL);
  const double spare = w->at[1] - LOWEST - round * (1 - sqrt(1 - down * down)) * 1.7
    - down * w->units * (LOOK_DOWN + acos(limit(w->top[1], -1, 1)) / DEGREE / reach.roll)
    - fmax(0, 280 - knots); // slow, the wings have less to pull out with
  const bool low = spare < 0 || (w->top[1] < -0.2 && w->at[1] < OVER_FROM); // on his back low down the nose would drop before he is upright
  if (low) { // straight on and up
    const double flat = fmax(hypot(w->nose[0], w->nose[2]), 0.01);
    want[0] = w->nose[0] / flat + apart[0]; want[1] = limit(-spare / 200, 0, 0.5) + fmax(apart[1], 0); want[2] = w->nose[2] / flat + apart[2];
  }
  unit(want);

  // Towards it, across the nose.
  const double on = limit(dot(want, w->nose), -1, 1);
  double across[3], lift[3];
  for (int i = 0; i < 3; i++) across[i] = want[i] - on * w->nose[i];
  if (unit(across) < 0.02 && on < 0) { across[0] = w->nose[2]; across[1] = 0; across[2] = -w->nose[0]; unit(across); } // right behind: level round
  const double turn = fmin(acos(on) * EAGER * w->units / FALL, able);
  // The lift that does it, and carries the weight. He never rolls over to pull downwards: these fights are low.
  for (int i = 0; i < 3; i++) lift[i] = across[i] * turn + (i == 1) - w->nose[1] * w->nose[i];
  lift[1] = fmax(lift[1], low ? 1 : 0.3 * (1 - w->nose[1] * w->nose[1]));
  const double over = atan2(dot(lift, w->right), dot(lift, w->top));
  // The stick is Ctrl's: all of it is half as much pull again, and twice the roll.
  FlightControls stick = { .stick = true, .shift = true };
  const double rolls = (1 + hard) / 2;
  stick.roll = limit(over / DEGREE * ROLLS / (2 * reach.roll), -rolls, rolls);
  stick.pitch = limit(dot(across, w->top) * turn / (1.5 * reach.pull), fabs(over) > 60 * DEGREE ? 0 : -0.35, 1);

  const bool dives = low && down > 0.3 && knots > 350;
  const double power = dives ? IDLE : f->speed < speed ? 400 + (speed - f->speed) * 0.6 : 400 - (f->speed - speed) * 0.6;
  const int throttle = (int)limit(power, IDLE, FULL), slew = SLEW * dt;
  f->throttle += throttle - f->throttle > slew ? slew : f->throttle - throttle > slew ? -slew : throttle - f->throttle;
  f->modes = f->speed > speed + 400 || dives ? 2 : 0; // the brakes
  return stick;
}

void ai_flies(const Combat *c, CombatState *s, int j, const Plane3 *player, int dt) {
  Aircraft *a = &s->aircraft[j];
  FlightState *f = &a->flight;
  const struct Skill *skill = &SKILLS[s->level];
  const Sight w = look(a, player);
  FlightControls stick = { .stick = true };
  f->fuel = FUEL_FULL;
  f->air.lost = a->falling ? 0 : a->lost;

  if (a->falling) { // nobody flies it: the engine is dead, it goes down rolling to the side of the wing that is gone
    const int left = a->lost & LOST_LEFT, right = a->lost & LOST_RIGHT;
    f->throttle = 0;
    stick.roll = !left == !right ? (j & 1 ? 0.7 : -0.7) : left ? -0.7 : 0.7;
    stick.pitch = -0.4 * w.top[1];
  } else {
    // In a fight, or out of it.
    const int near = threat_reach(s), d = (int)fmin(w.far * w.far / 65536, 1e6);
    if (!a->attacking && beat(s, dt, LOOKS) && s->clock >= NOT_BEFORE && a->left > 0 && d < near && !player->outside) {
      a->attacking = true;
      threat_closing(s);
    }
    // Out of missiles he stays in it all the same: he covers the others, and is no easy prey.
    if (a->attacking && (d > near * 3 || player->outside)) a->attacking = false;
    // Somebody behind him, or a missile: he takes a moment to see it.
    const bool chased = missile_after(c, s, j), danger = chased || (!player->outside && w.far < TAILED && w.hers > 0.9 && w.on < 0.5);
    a->alert = danger ? a->alert + dt : 0;
    if (!a->evading && a->alert > skill->reacts) {
      a->evading = true;
      a->side = w.to[2] * w.nose[0] - w.to[0] * w.nose[2] >= 0 ? 1 : -1; // the side his nose is on
      a->until = s->clock + BREAKS + combat_random(s) / 2;
    } else if (a->evading && !danger && s->clock >= a->until - BREAKS / 2) a->evading = false;

    double want[3];
    int speed;
    if (a->evading) speed = evade(s, a, &w, want);
    else if (a->attacking) speed = chase(s, a, j, player, &w, want);
    else speed = patrol(s, a, j, &w, dt, want);
    if (unit(want) < 0.001) memcpy(want, w.nose, sizeof want);
    want[1] = fmin(want[1], limit((f->speed / 8.0 - 240) / 160, -0.25, 1)); // no climbing without the speed for it
    double apart[3];
    memcpy(apart, want, sizeof apart);
    keep_apart(s, j, player, w.at, w.going, want);
    for (int i = 0; i < 3; i++) apart[i] = want[i] - apart[i];
    unit(want);
    want[1] = fmax(want[1], -STEEPEST);
    if (a->attacking) shoot(c, s, a, &w, skill, near);
    stick = steer(f, &w, want, apart, speed, a->evading || a->attacking ? (a->bomber ? 0 : skill->hard) : 0, dt);
  }
  *f = flight_advance_advanced(c->flight, f, &stick, dt, 0);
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
