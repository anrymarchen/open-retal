#include "flight_advanced.h"

#include <math.h>
#include <stdlib.h>

// ---- What to tune --------------------------------------------------------------------------------
// Times are in seconds: how long a change takes to be about two thirds done.
static const double
  ROLL_BUILD = 0.20,  // an arrow is pressed: the roll starts
  ROLL_FADE = 0.15,   // it is let go: the roll dies away
  PULL_BUILD = 0.30,  // the same for a pull
  PULL_FADE = 0.20,
  // Lift, in weights of the plane. It pushes along the plane's own up, whatever the bank; the weight pulls down.
  PULLS = 3.2,        // what a full arrow adds (each plane's own share of it: PLANE below); Ctrl half as much again. (From the original's pull; at 400 kt also its turn.)
  WINGS = 165,        // knots, at sea level: the wings carry one weight from the stall speed on, more only from here on,
                      // and then by the square of the speed
  THIN_AIR = 7500,    // units of height over which the air thins to a third; so much faster it must be there (as real air)
  PUSHES = 0.6,       // upside down they are worth this much
  INERTIA = 0.6,      // the stick turns the nose; the plane goes on the way it went, and comes round to the nose in this time
  LIMIT_ANGLE = 24,   // degrees between nose and way: from here the tail pushes the nose back
  MUSH_ANGLE = 12,    // so much more with the stick all the way back
  ANGLE_BUILD = 0.12,
  // The tail works by the square of the speed too. Slow, the nose comes round late and slowly, and the way of the plane
  // parts from it: the plane goes on up, stops and falls with its nose still high, until the air from below turns it.
  TAIL = 280,         // knots, at sea level: from here on the nose goes with the way of the plane
  SWINGS = 110,       // degrees a second the tail can swing the nose at that speed
  SWINGS_LEAST = 7,   // and with no speed at all: the nose is heavy
  SWINGS_MOST = 55,   // and never faster than this: it has weight
  TUMBLES = 4,        // so many times more when the air comes from below or behind
  LETS_GO = 30, GONE = 50, // degrees between nose and way: from here the wings lose their lift, and have none there
  CHOKED = 0.3,       // the share of its thrust the engine loses there: the air comes in from below
  BELLY = 0.6,        // what the air from below pushes then, in weights, at WINGS knots
  HELD = 0.80,        // the share of the height a bank loses that the game holds by itself: 1 is all of it, 0 none
  HELD_TO = 55, GONE_BY = 85, // degrees of bank: all of that share up to here, none from there on
  // Steep flying: the way of the plane beyond 20 to 45 degrees up or down.
  HEAVIER = 1.35,     // the weight there along the way, against the original's: what speed it takes and gives
  WINGS_COST = 1.0,   // what wings at their limit take from the speed, in weights; by the square of the angle
  NEAR_TOP = 0.93,    // the share of the top speed from which the air holds the plane back more and more, until at the top speed
                      // it takes all that a full throttle gives: no wall there (owner, 2026-12-31)
  G_SHOWN = 9.5 / 4.8, // the g to read for each weight a pull adds: 6 to 7 g for an arrow, up to 9 for Ctrl
  LEVELLING = 2.0;    // how firmly the wings and the nose settle at level, for L and the autopilot; more is firmer

// What sets the planes apart: shares of the numbers above, of the roll and of the engine; and the original's own drag,
// brakes and how often its speed hold looks. The same laws move them all.
typedef struct { double pulls, wings, tail, roll, engine; int drag, brake, holds; } Plane_;
static const Plane_ PLANE[PLANES] = {
  [PLANE_F22] = { 1, 1, 1, 1, 1, 6, 153, 64 },
  [PLANE_F29] = { 1, 1, 1, 1, 1, 5, 159, 32 },
  // The enemy's fighter: strong engine, but it turns, rolls and holds on when slow a little less well than the player's (owner).
  [PLANE_MIG] = { 0.96, 1.045, 1.03, 0.93, 1, 6, 153, 64 },
  [PLANE_BOMBER] = { 0.80, 1.13, 1.07, 0.55, 0.9, 6, 153, 64 },
};

// A plane that flies on without half its tail, or all of it: how much of the nose's turning each half is, and the drag of the
// torn end, as the brakes' (153). A plane that is going down flies as if whole: see ai.c.
static const double HALF_TAIL = 0.45;
enum { TORN_DRAG = 22 };

// Rough air (flight_bumps): the most it shakes the plane, in degrees, slow rocking and quick jolts; how often a second.
static const struct Shake { double slow, slow_rate, quick, quick_rate; }
  SHAKE_BANK = { 1.2, 0.6, 0.5, 2.6 }, SHAKE_NOSE = { 0.20, 0.8, 0.14, 3.1 }, SHAKE_HEADING = { 0.12, 0.5, 0.05, 2.2 };
static const double
  ROUGHNESS = 1.0,                    // the strength of it all: 0 none, 2 twice as much
  ROUGH_LOW = 1.0, ROUGH_HIGH = 0.35, // all of it up to LOW_AIR units of height (4 feet each), so much from HIGH_AIR on
  LOW_AIR = 1000, HIGH_AIR = 6000,
  CALM = 0.25,                        // between the gusts, which come and go every so many seconds
  GUSTS = 7,
  IN_CLOUD = 0.5,                     // so much more in a cloud
  AUTOPILOT_CALMS = 0.7;              // seconds for it to fade while the autopilot flies

// ---- The original's numbers (flight.c) -------------------------------------------------------------
#define PI 3.14159265358979323846
enum { HALF = 32768 }; // 16-bit angles
enum { RAMP = 2, LEVEL = 0x20, STALL = 8, BRAKE = 2 };
enum { GROUND = 20, TOP = 0x4000 };
enum { SINK = 0x0c00 }; // what lift has to carry
static const double TICK = 0.01;
static const double FALL = 155;   // units a second a second: what WEIGHT comes to
static const double UNITS = 1.5625 / 8; // a second, for each unit of speed
static const double WEIGHT = 254; // of the plane, as a force along its way when it points straight up or down

static double sine(double a) { return sin(a * (PI / HALF)); }
static double cosine(double a) { return cos(a * (PI / HALF)); }
static double limit(double v, double most) { return v < -most ? -most : v > most ? most : v; }
static int32_t s16(int64_t v) { return (int16_t)(uint16_t)v; }
static int32_t s8(int64_t v) { return (int8_t)(uint8_t)v; }
// 0 below `from`, 1 above `to`, smoothly between.
static double ease(double from, double to, double v) {
  const double t = v <= from ? 0 : v >= to ? 1 : (v - from) / (to - from);
  return t * t * (3 - 2 * t);
}
static void follow(float *rate, double want, double build, double fade) {
  const bool more = fabs(want) >= fabs((double)*rate) && want * (double)*rate >= 0;
  *rate = (float)((double)*rate + (want - (double)*rate) * (1 - exp(-TICK / (more ? build : fade))));
}

// A 16-bit angle and its fraction.
static double angle_of(int32_t whole, float rest) { return s16(whole) + (double)rest; }
static double dot(const double a[3], const double b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void unit(double a[3]) {
  const double l = sqrt(dot(a, a));
  for (int i = 0; i < 3 && l > 0; i++) a[i] /= l;
}
// Where the nose and the top of the plane point: east, up, north. Bank is positive to the left here.
static void upright(double heading, double pitch, double up[3], double right[3]) {
  up[0] = sine(heading) * sine(pitch); up[1] = cosine(pitch); up[2] = -cosine(heading) * sine(pitch);
  right[0] = cosine(heading); right[1] = 0; right[2] = sine(heading);
}
static void axes_of(double heading, double pitch, double bank, double nose[3], double top[3]) {
  double up[3], right[3];
  upright(heading, pitch, up, right);
  nose[0] = -sine(heading) * cosine(pitch); nose[1] = sine(pitch); nose[2] = cosine(heading) * cosine(pitch);
  for (int i = 0; i < 3; i++) top[i] = up[i] * cosine(bank) - right[i] * sine(bank);
}
void flight_axes(const FlightState *s, double nose[3], double top[3]) {
  axes_of(angle_of(s->heading, s->air.heading_rest), angle_of(s->pitch, s->air.pitch_rest), angle_of(s->bank, s->air.bank_rest), nose, top);
}
FlightReach flight_reach(int plane) { return (FlightReach){ PULLS * PLANE[plane].pulls, 152 * PLANE[plane].roll * 180 / HALF / TICK }; }
static void angles_of(const double nose[3], const double top[3], double *heading, double *pitch, double *bank) {
  double up[3], right[3];
  *pitch = asin(limit(nose[1], 1)) * (HALF / PI);
  *heading = atan2(-nose[0], nose[2]) * (HALF / PI);
  upright(*heading, *pitch, up, right);
  *bank = atan2(-dot(top, right), dot(top, up)) * (HALF / PI);
}
// Turns a round axis (of length 1) by so much, in radians.
static void turn_round(double a[3], const double axis[3], double by) {
  const double c = cos(by), k = sin(by), on = dot(a, axis) * (1 - c);
  const double x = axis[1] * a[2] - axis[2] * a[1], y = axis[2] * a[0] - axis[0] * a[2], z = axis[0] * a[1] - axis[1] * a[0];
  a[0] = a[0] * c + x * k + axis[0] * on;
  a[1] = a[1] * c + y * k + axis[1] * on;
  a[2] = a[2] * c + z * k + axis[2] * on;
}
static void cross(const double a[3], const double b[3], double out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1]; out[1] = a[2] * b[0] - a[0] * b[2]; out[2] = a[0] * b[1] - a[1] * b[0];
}
// The nose goes up by so much, in radians, towards the top.
static void raise(double nose[3], double top[3], double by) {
  const double c = cos(by), k = sin(by);
  for (int i = 0; i < 3; i++) {
    const double n = nose[i], t = top[i];
    nose[i] = n * c + t * k;
    top[i] = t * c - n * k;
  }
}

static void keep_angle(double a, int32_t *whole, float *rest) {
  const double down = floor(a + 1e-6); // level stays level, whatever the last digits
  *whole = (int32_t)((int64_t)down & 0xffff);
  *rest = (float)fmax(0, a - down);
}

// The original's climb and sink at this speed with the nose level, in units a tick; a bank tilts the lift. ref: its
// stall reference at 1 g (it stalls a quarter below).
static double climbs(double speed, double ref, double upright_) {
  double lift = 0;
  if (speed >= ref) lift = ((speed - ref) / 64 - 0.5) * 126 * fmax(0, upright_);
  else if (speed >= ref - ref / 4) lift = (speed - ref + ref / 4) / ref * 0x3000;
  return (lift - SINK) / 4096;
}

// The original's tables hold one number for each 1024 units of height, and for each g: here it goes gradually from the
// middle of one to the middle of the next (owner, 2026-12-31: no steps in the advanced model). column: 0 is 1 g.
static double between(const uint8_t *table, double alt, double column) {
  const double r = fmax(0, fmin(8, alt / 1024 - 0.5)), k = fmax(0, fmin(7, column));
  const int row = (int)fmin(7, floor(r)), col = (int)fmin(6, floor(k));
  const double down = r - row, along = k - col;
  const uint8_t *a = table + row * 8 + col, *b = a + 8;
  return (a[0] * (1 - along) + a[1] * along) * (1 - down) + (b[0] * (1 - along) + b[1] * along) * down;
}

static void move(int32_t *ext, int32_t *whole, int32_t *low, double by) {
  const int64_t at = ((int64_t)s8(*ext) * 65536 + *whole) * 65536 + *low + llround(by * 65536);
  *ext = (int32_t)(at >> 32 & 0xff);
  *whole = (int32_t)(at >> 16 & 0xffff);
  *low = (int32_t)(at & 0xffff);
}

// What the original does with switches, damage, throttle and fuel, a tick at a time.
static void systems(FlightState *s) {
  int flaps = s->devices & 3, gear = s->devices >> 8 & 3;
  if (flaps & 2) { if (s->speed >= 0x820) flaps |= 4; if (s->speed >= 0xb68) flaps = 7; }
  if (gear & 2) { if (s->speed >= 0x790) gear |= 4; if (s->speed >= 0xa28) gear = 7; }
  s->devices = flaps | gear << 8;
  if (s->auto_ & RAMP) {
    s->throttle += 4;
    if (s->throttle >= 500) { s->throttle = 500; s->auto_ &= ~RAMP; }
  }
  if ((s->options & 0x40) && (s->pilot & 2)) s->modes = (s->modes & ~BRAKE) | (s->speed >= s->autoSpeed ? BRAKE : 0);
  bool empty = (s->engine & 8) != 0;
  if (!empty) {
    const int64_t left = (int64_t)s->fuel * 65536 + s->fuelLo - (int64_t)s->throttle * 16;
    empty = left < 65536;
    s->fuel = left < 0 ? 0 : (int32_t)(left >> 16);
    s->fuelLo = (int32_t)(left & 0xffff);
  }
  if (empty && s->throttle > 0 && (s->tick & 1)) s->throttle--;
}

// One tick in the air. right, back: the stick, -1 to 1.
// Three things carry the plane, as in life and in models such as JSBSim's: its momentum (way and speed), the engine along the
// nose, and the weight straight down. The stick only turns the nose. The angle between nose and way makes the wings lift, up
// to a limit that goes with the square of the speed, and that lift is what bends the way round after the nose.
static void fly(const FlightTables *tables, FlightState *s, int keys, bool more, double right, double back) {
  FlightAir *air = &s->air;
  const Plane_ *plane = &PLANE[s->plane];
  // The original's own commands go on beside ours: the wheels take them over on the ground.
  const FlightInput in = flight_input(s, 256, keys, more ? 4 : 0);
  const bool stalled = (s->flags & STALL) != 0, dead = s->state == 12 || stalled;
  s->rollTarget = in.roll_target; s->rollSlew = in.roll_slew; s->rollCmd = in.roll_cmd;
  s->pitchTarget = in.pitch_target; s->pitchSlew = in.pitch_slew; s->pitchCmd = in.pitch_cmd;
  systems(s);
  follow(&air->calm, s->pilot & 2 ? 1 : 0, AUTOPILOT_CALMS, AUTOPILOT_CALMS);

  double pitch = angle_of(s->pitch, air->pitch_rest), bank = angle_of(s->bank, air->bank_rest), heading = angle_of(s->heading, air->heading_rest);
  double roll = dead ? 0 : -right * (more ? 304 : 152) * plane->roll;
  bool levelling = (s->auto_ & LEVEL) != 0;
  if (levelling) {
    roll += limit(-bank * LEVELLING * TICK, 128);
    if (fabs(pitch) < 40 && fabs(bank) < 40 && fabs((double)air->roll) < 2 && fabs((double)air->lead) < 0.004) {
      s->auto_ &= ~LEVEL;
      levelling = false;
      pitch = bank = roll = 0;
      air->roll = air->lead = air->side = 0;
    }
  }
  const int torn = ((air->lost & LOST_TAIL_LEFT) != 0) + ((air->lost & LOST_TAIL_RIGHT) != 0);
  follow(&air->roll, roll, ROLL_BUILD, ROLL_FADE);
  follow(&air->pull, s->state == 12 || levelling ? 0 : back * (more ? 1.5 : 1), PULL_BUILD, PULL_FADE);

  // The original's tables: the stall speed and the top speed.
  const bool flaps = (s->devices & 3) == 2;
  const double height = s->alt + s->altFrac / 65536.0;
  const double ref = (between(tables->ref, height, 0) - (flaps ? 23 : 0)) * 32, stall = ref * 0.75;
  const double speed = s->speed + s->speedFrac / 65536.0, units = speed * UNITS, knots = speed / 8;
  const double thin = exp(-s->alt / THIN_AIR);

  // The nose, the top, and the way of the plane, which may be another: lead is how far the nose is above it, side how far left.
  double nose[3], top[3], right_[3], way[3], up[3];
  axes_of(heading, pitch, bank, nose, top);
  cross(top, nose, right_);
  const double lead = (double)air->lead, side = (double)air->side;
  for (int i = 0; i < 3; i++) {
    way[i] = cos(side) * (cos(lead) * nose[i] - sin(lead) * top[i]) + sin(side) * right_[i];
    up[i] = cos(lead) * top[i] + sin(lead) * nose[i]; // the way the wings lift
  }
  const double flat = hypot(way[0], way[2]), steep = ease(20, 45, atan2(fabs(way[1]), flat) * 180 / PI), weight = 1 + (HEAVIER - 1) * steep;
  const double apart = ease(LETS_GO, GONE, fabs(lead) * 180 / PI);

  // The lift: with the stick let go, the weight, and in a bank a share of what that is short of; a pull adds to it.
  // Level, the wings carry one weight down to the stall speed; steep, nothing helps them.
  const double carries = speed / fmax(stall, 1), gives = pow(knots / (WINGS * plane->wings), 2) * thin;
  const double most = fmax(gives, (carries < 1 ? carries * carries : 1) * (1 - steep));
  const double c = flat > 0.001 ? up[1] / flat : 1; // the bank's cosine
  const double help = HELD * (1 - ease(HELD_TO, GONE_BY, acos(limit(c, 1)) * 180 / PI));
  const double rest = fmin(most, flat * (c > 0 ? 1 + help * (1 / fmax(c, 0.17) - 1) : ease(-0.5, 0, c)));
  // The wings give what the angle between nose and way makes them; that is all that turns the momentum.
  const double asked = lead / INERTIA * units / FALL, wanted = fmax(-PUSHES * most, fmin(most, rest + asked));
  const double lift = wanted * (1 - apart), belly = BELLY * gives * sin(lead) * apart;
  const double load = 10 + 11 * fmax(0, fabs(lift) - 1) / PULLS;

  // What bends the way. By the first the nose goes along: weight, and the lift that holds the plane as it flies.
  // By the rest it does not: the lift of a pull, the engine along the nose, and the greater weight of steep flying.
  double by[3], with[3];
  const double elsewhere = ease(25, 40, fabs(lead) * 180 / PI);
  const double thrust = (s->throttle > 135 ? s->throttle - 135 : 0) * plane->engine * (1 - CHOKED * elsewhere), push = thrust * 8 / load / WEIGHT;
  const double holds = fmin(rest, most) * (1 - apart);
  for (int i = 0; i < 3; i++) {
    with[i] = (up[i] * holds + top[i] * belly - (i == 1)) * FALL * TICK;
    by[i] = with[i] + (up[i] * (lift - holds) + nose[i] * push - (i == 1) * (HEAVIER - 1) * steep) * FALL * TICK;
  }
  // L and the autopilot turn the nose to level whatever the bank, as the original's do.
  if (levelling && !stalled) {
    const double turn = limit(-pitch * LEVELLING * TICK, 32) * (PI / HALF);
    for (int i = 0; i < 3; i++) by[i] = with[i] = ((i == 1) - way[1] * way[i]) / fmax(flat, 0.01) * turn * units;
  }
  const double along = dot(by, way);
  double went_[3], along_[3], axis[3];
  for (int i = 0; i < 3; i++) went_[i] = way[i] * fmax(units, 0.001) + by[i] - along * way[i];
  const double along_with = dot(with, way);
  for (int i = 0; i < 3; i++) along_[i] = way[i] * fmax(units, 0.001) + with[i] - along_with * way[i];
  unit(along_);
  const double gained = sqrt(dot(went_, went_)) - units; // only when nearly standing still is this more than nothing
  unit(went_);

  // The nose goes with the way of the plane as far as the tail can hold it there.
  const double tail = levelling && !stalled ? 1 : fmin(1, pow(knots / (TAIL * plane->tail), 2) * thin) * (1 - HALF_TAIL * torn);
  cross(way, along_, axis);
  double by_way = asin(limit(sqrt(dot(axis, axis)), 1));
  if (dot(way, along_) < 0) by_way = PI - by_way;
  unit(axis);
  if (by_way > 1e-12) { turn_round(nose, axis, by_way * tail); turn_round(top, axis, by_way * tail); }
  cross(top, nose, right_);
  for (int i = 0; i < 3; i++) way[i] = went_[i];

  // The stick turns the nose, as fast as the original's, and slow only as the tail can. Far from the way it is pushed back.
  const double part = wanted / fmax(most, 0.01), usual = fmin(1, 1 / fmax(most, 0.01));
  const double is = atan2(-dot(way, top), dot(way, nose)), aside = asin(limit(dot(way, right_), 1));
  const double pull = (double)air->pull, furthest = (LIMIT_ANGLE + MUSH_ANGLE * fmin(1, fabs(pull))) * (PI / 180);
  const double much = 1 - exp(-TICK * fmax(tail, 0.02) / ANGLE_BUILD);
  const double room = pull * is > 0 ? 1 - ease(furthest * 0.75, furthest, fabs(is)) : 1, mush = pull * (1 - room);
  double lift_nose = PULLS * plane->pulls * pull * FALL / fmax(units, 100) * TICK * tail * room, turn_nose = aside * much;
  if (levelling && !stalled) lift_nose = -is * much;
  else if (fabs(is) > furthest) lift_nose += ((is > 0 ? furthest : -furthest) - is) * much;
  if (!levelling || stalled) { // no faster than the tail can
    const double swings = SWINGS_LEAST + SWINGS * pow(knots / (TAIL * plane->tail), 2) * thin * (1 + TUMBLES * ease(50, 110, fabs(is) * 180 / PI));
    const double most_turn = fmin(SWINGS_MOST, swings) * (PI / 180) * TICK;
    const double done = -by_way * tail * dot(axis, right_); // by the way, just now
    lift_nose = limit(done + lift_nose, most_turn) - done;
    turn_nose = limit(turn_nose, most_turn);
  }
  raise(nose, top, lift_nose);
  turn_round(nose, top, turn_nose);
  cross(top, nose, right_);
  air->lead = (float)atan2(-dot(way, top), dot(way, nose));
  air->side = (float)asin(limit(dot(way, right_), 1));
  double turned;
  const double before = bank;
  angles_of(nose, top, &heading, &pitch, &turned);
  // Near level a bank stays as it is flown, as in the original; steep, over the vertical, it is what comes of the way there.
  double drift = fmod(turned - before + 3 * HALF, 2 * HALF);
  drift = (drift < 0 ? drift + 2 * HALF : drift) - HALF;
  bank = before + drift * ease(45, 70, fabs(pitch) * 180 / HALF) + (double)air->roll;
  keep_angle(pitch, &s->pitch, &air->pitch_rest);
  keep_angle(bank, &s->bank, &air->bank_rest);
  keep_angle(heading, &s->heading, &air->heading_rest);

  // The g to read is that of the lift; what a load costs of the thrust and the top speed is as in the original.
  const double shown = levelling ? 1 : lift > 1 ? 1 + (lift - 1) * G_SHOWN : lift;
  s->g = (int)lround(10 * fmax(-3, fmin(9, shown))) & 0xff;
  const double top_speed = between(tables->ceil, height, (load - 10) / 10) * 32;
  s->ceiling = (int)lround(top_speed);
  s->flags = speed < stall ? s->flags | STALL : s->flags & ~STALL; // too slow to fly, and nothing else

  const double far = speed / 512;
  for (int i = 0; i < 3; i++) air->path[i] = (float)(way[i] * far);
  // The original's climb with speed; not while the wings are busy turning a plane that sinks.
  const double busy = ease(0, 0.2, -way[1]) * ease(3, 12, lead * 180 / PI);
  air->path[1] += (float)(climbs(speed, ref, flat * c) * fmin(1, carries * carries) * (1 - apart) * (1 - busy));
  move(&s->xExt, &s->x, &s->xLo, (double)air->path[0]);
  move(&s->zExt, &s->z, &s->zLo, (double)air->path[2]);
  int64_t alt = (int64_t)s->alt * 65536 + s->altFrac + llround((double)air->path[1] * 65536);
  if (alt >= (int64_t)TOP * 65536) { alt = (int64_t)TOP * 65536 - 1; air->path[1] = 0; }
  if (alt >> 16 <= GROUND) { alt = (int64_t)GROUND * 65536; s->flags &= ~STALL; }
  s->alt = (int32_t)(alt >> 16);
  s->altFrac = (int32_t)(alt & 0xffff);

  // Thrust against drag, by the original's numbers but without their steps.
  const double drag = 1.25 * (63 - height / 256 + (speed + 0x50 * ease(570, 590, knots)) / 2 * plane->drag / 256);
  double force = thrust * 8 / load * cos(lead) * cos(side) - 2 * way[1] * 127.99 - drag;
  if (s->modes & BRAKE) force -= plane->brake;
  if (flaps) force -= 15;
  force -= TORN_DRAG * torn;
  force -= WEIGHT * ((weight - 1) * way[1] + WINGS_COST * fmax(0, part * part - usual * usual + mush * fabs(mush)) * (1 - apart) + belly * sin(lead));
  force += gained * (1 - ease(40, 90, knots)) / UNITS * 32;
  // Near the top speed the air takes more and more, but never more than the original above it (6 a tick).
  const double past = fmax(0, speed - NEAR_TOP * top_speed) / fmax((1 - NEAR_TOP) * top_speed, 1);
  force -= fmin(6 * 32, fmax(20, (500 - 135) * plane->engine * 8 / load - drag) * past * past);
  int64_t went = (int64_t)s->speed * 65536 + s->speedFrac + llround(force * 2048);
  if (went < 0) went = 0;
  if (went > 0x1fffffff) went = 0x1fffffff;
  s->speedFrac = (int32_t)(went & 0xffff);
  s->speed = (int32_t)(went >> 16);

  s->tick++;
  s->options = s->tick % plane->holds ? 0 : 0x40;
  if (s->alt <= GROUND) { s->groundBank = s->bank; s->bank = 0; }
  flight_touch(tables, s);
}

FlightState flight_advance_advanced(const FlightTables *tables, const FlightState *state, const FlightControls *controls, int ticks, int turn_rate) {
  if (state->ending) return *state;
  FlightState s = *state;
  FlightControls c = *controls;
  c.joystick = false; // it comes as the stick
  int left = ticks < 1 ? 1 : ticks > 25 ? 25 : ticks;
  const double right = c.stick ? limit(c.roll, 1) : c.right - c.left, back = c.stick ? limit(c.pitch, 1) : c.down - c.up;
  if (c.stick) { // the wheels know only arrows: from half way on one is held
    c.right = right >= 0.5; c.left = right <= -0.5;
    c.down = back >= 0.5; c.up = back <= -0.5;
  }
  const int keys = (c.left ? KEY_LEFT : 0) | (c.right ? KEY_RIGHT : 0) | (c.up ? KEY_UP : 0) | (c.down ? KEY_DOWN : 0);
  while (left > 0 && !s.ending) {
    if (s.alt <= GROUND) { // the original's wheels, for what is left of the frame
      s.air = (FlightAir){ 0 };
      return flight_advance(tables, &s, &c, left, turn_rate);
    }
    for (int i = 0; i < c.event_count; i++) flight_apply(&s, c.events[i]);
    c.event_count = 0;
    fly(tables, &s, keys, c.shift, right, back);
    left--;
  }
  return s;
}

// ---- High g ----
static const double RED_FASTER = 1.5; // the red of negative g comes on so many times as fast as the original's; it starts at the same g

void flight_strain(Blackout *b, int g, int counts) {
  static const double HALF_DARK = 2, TO_BLACK = 8; // seconds at 9 g, one after the other; at 6.5 g twice as long and more
  if (g < 50 && g > -24) { b->part = 0; flight_blackout(b, g, counts); return; } // clears as the original's
  const double hard = (g - 45) / 45.0;
  for (; counts > 0; counts--) {
    b->part += g < 0 ? RED_FASTER : hard / (b->depth < 50 ? HALF_DARK : TO_BLACK); // 50 counts a second, 50 steps to each half
    for (; b->part >= 1; b->part -= 1) flight_blackout(b, g, 1);
  }
}

// ---- Rough air -------------------------------------------------------------------------------------
// A smooth curve through random points from -1 to 1, one a unit of t; which: another curve.
static double point(int64_t i, uint32_t which) {
  uint32_t h = (uint32_t)i * 0x9e3779b1u ^ which * 0x85ebca6bu;
  h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
  return h / 2147483647.5 - 1;
}
static double wander(double t, uint32_t which) {
  const double from = floor(t), a = point((int64_t)from, which), b = point((int64_t)from + 1, which);
  return a + (b - a) * ease(0, 1, t - from);
}
static double shake(const struct Shake *k, double t, uint32_t which) {
  return k->slow * wander(t * 2 * k->slow_rate, which) + k->quick * wander(t * 2 * k->quick_rate, which + 1); // two points a swing
}

Bumps flight_bumps(const FlightState *s, double cloud) {
  const double t = s->tick * TICK, height = s->alt;
  const double rough = ROUGHNESS * (1 - (double)s->air.calm) * (ROUGH_LOW + (ROUGH_HIGH - ROUGH_LOW) * ease(LOW_AIR, HIGH_AIR, height) + IN_CLOUD * cloud)
    * ease(GROUND, 120, height) * ease(80 * 8, 300 * 8, s->speed)  // none on the wheels, little when slow
    * (CALM + (1 - CALM) * ease(-0.5, 0.8, wander(t / GUSTS, 7)));
  // Through the vertical up and heading change over: no shaking of them there, or it would jump.
  const double nose = rough * (1 - ease(65, 85, fabs(s16(s->pitch) * 180.0 / HALF)));
  return (Bumps){ rough * shake(&SHAKE_BANK, t, 1), nose * shake(&SHAKE_NOSE, t, 3), nose * shake(&SHAKE_HEADING, t, 5) };
}
