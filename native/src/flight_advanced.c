#include "flight_advanced.h"

#include <math.h>
#include <stdlib.h>

// ---- What to tune --------------------------------------------------------------------------------
// Times are in seconds: how long a change takes to be about two thirds done.
static const double
  ROLL_BUILD = 0.20,  // an arrow is pressed: the roll starts
  ROLL_FADE = 0.15,   // it is let go: the roll dies away
  PULL_BUILD = 0.20,  // the same for the nose, up and down
  PULL_FADE = 0.15,
  PATH_FOLLOWS = 0.25, // the way the plane moves turns after its nose
  HEIGHT_HELD = 0.55, // the share of the lift lost by a bank that the game gives back: 1 is all of it, 0 none
  HELD_TO = 60,       // degrees of bank up to which it gives that much; from there to 90 ever less
  NOSE_SINKS = 1.5,   // degrees the nose drops by itself on the way to a bank of 90; half of it by 60
  LOOP_SPEED = 300,   // knots: on the way over and down in a loop a pull turns the nose as if the plane were no faster,
                      // or full throttle makes the lower half far wider than the upper one and it ends in the ground
  LEVELLING = 2.0;    // how firmly the wings and the nose settle at level, for L and the autopilot; more is firmer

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
enum { HALF = 32768, QUARTER = 16384 }; // 16-bit angles
enum { RAMP = 2, LEVEL = 0x20, STALL = 8, BRAKE = 2 };
enum { GROUND = 20, TOP = 0x4000 };
enum { SINK = 0x0c00 }; // what lift has to carry
static const double TICK = 0.01;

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
static void keep_angle(double a, int32_t *whole, float *rest) {
  const double down = floor(a);
  *whole = (int32_t)((int64_t)down & 0xffff);
  *rest = (float)(a - down);
}

// Lift of which part carries the plane, at this speed over the stall reference, with the wings as they are.
static double lift_at(double speed, int ref, double upright) { return ((speed - ref) / 64 - 0.5) * 126 * upright; }
static double sunk_nose(double bank) { return NOSE_SINKS * (HALF / 180.0) * (1 - fabs(cosine(bank))); }

// The way the plane wants to move, in map units a tick: along its nose, and up or down as the lift has it.
// ref: the stall reference now; easy: at 1 g.
static void path_wanted(const FlightState *s, int ref, int easy, double pitch, double bank, double out[3]) {
  const double speed = s->speed + s->speedFrac / 65536.0, along = speed / 512, heading = angle_of(s->heading, s->air.heading_rest);
  double lift = 0;
  if (speed >= ref) {
    // A bank tilts the lift, and its load raises the stall speed: the game gives a share of both back.
    const double c = cosine(bank), level = cosine(pitch);
    lift = lift_at(speed, ref, level * c);
    const double given = c <= 0 ? 0 : HEIGHT_HELD * fmin(1, c / cos(HELD_TO * PI / 180)) * ease(0, 20, acos(fmin(1, c)) * 180 / PI);
    lift += given * fmax(0, lift_at(speed, easy, level) - lift);
  }
  else if (speed >= ref - ref / 4) lift = (speed - ref + ref / 4) / ref * 0x3000;
  out[0] = -sine(heading) * cosine(pitch) * along;
  out[1] = sine(pitch) * along + (lift - SINK) / 4096;
  out[2] = cosine(heading) * cosine(pitch) * along;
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

// One tick in the air. right, back: the stick, -1 to 1. turns: the original's frames in a tick, for the turn that a bank makes.
static void fly(const FlightTables *tables, FlightState *s, int keys, bool more, double right, double back, double turns) {
  FlightAir *air = &s->air;
  // The original's own commands go on beside ours: the wheels take them over on the ground.
  const FlightInput in = flight_input(s, 256, keys, more ? 4 : 0);
  const bool stalled = (s->flags & STALL) != 0, dead = s->state == 12 || stalled;
  s->rollTarget = in.roll_target; s->rollSlew = in.roll_slew; s->rollCmd = in.roll_cmd;
  s->pitchTarget = in.pitch_target; s->pitchSlew = in.pitch_slew; s->pitchCmd = in.pitch_cmd;
  systems(s);
  follow(&air->calm, s->pilot & 2 ? 1 : 0, AUTOPILOT_CALMS, AUTOPILOT_CALMS);

  double pitch = angle_of(s->pitch, air->pitch_rest), bank = angle_of(s->bank, air->bank_rest);
  // The rates the original would have, and ours on their way to them.
  double roll = dead ? 0 : -right * (more ? 304 : 152), nod = stalled ? -64 : 0;
  const double pull = dead ? 0 : back * (more ? 0xc00 : 0x800);
  if (s->auto_ & LEVEL) {
    nod += limit(-pitch * LEVELLING * TICK, 32);
    // Wings and nose together. The original does the nose first, and stalls in a steep bank while it waits.
    roll += limit(-bank * LEVELLING * TICK, 128);
    if (fabs(pitch) < 16 && fabs(bank) < 16 && fabs((double)air->roll) < 2 && fabs((double)air->nod) < 2) {
      s->auto_ &= ~LEVEL;
      pitch = bank = nod = roll = 0;
      air->roll = air->nod = 0;
    }
  }
  follow(&air->roll, roll, ROLL_BUILD, ROLL_FADE);
  follow(&air->pull, pull, PULL_BUILD, PULL_FADE);
  follow(&air->nod, nod, PULL_BUILD, PULL_FADE);

  // The nose. In a steep bank near level a pull moves it a quarter as much, as in the original, which has that begin
  // at 45 degrees sharp.
  const double c = cosine(bank), level = 1 - ease(40, 50, fabs(pitch) * 180 / HALF);
  const double steep = ease(40, 50, acos(fmin(1, fabs(c))) * 180 / PI);
  double heading = angle_of(s->heading, air->heading_rest);
  // In a loop: on the back, or the nose well below the horizon, and pulling. Level flight and turns keep the original's rate.
  const double loop = air->pull > 0 ? fmax(ease(0, 0.5, -c), ease(10, 25, -pitch * 180 / HALF) * ease(0.5, 0.8, fabs(c))) : 0;
  const double slowed = s->speed + (fmin(s->speed, LOOP_SPEED * 8) - s->speed) * loop;
  pitch += (double)air->pull * (1 - 0.75 * steep * level) * c * 128 / fmax(slowed, 2000) + (double)air->nod;
  if (stalled && pitch <= -QUARTER + 1) { heading += bank; bank = 0; pitch = -QUARTER + 1; }
  if (fabs(pitch) > QUARTER) { // over the vertical
    pitch = (pitch > 0 ? HALF : -HALF) - pitch;
    heading += HALF;
    bank += bank > 0 ? -HALF : HALF;
    air->nod = -air->nod;
  }
  // The turn: by the bank, and by the pull in it.
  const double lean = fabs(bank) > QUARTER ? (bank > 0 ? HALF : -HALF) - bank : bank;
  heading += lean * cosine(pitch) / 64 * turns + (double)air->pull * sine(bank) / 64 * level;
  const double rolled = bank + (double)air->roll;
  pitch = limit(pitch - (sunk_nose(rolled) - sunk_nose(bank)), QUARTER);
  bank = rolled;
  keep_angle(pitch, &s->pitch, &air->pitch_rest);
  keep_angle(bank, &s->bank, &air->bank_rest);
  keep_angle(heading, &s->heading, &air->heading_rest);

  // Load factor, stall speed and top speed: the original's rules and tables.
  const int high = s->alt >> 8, fast = s->speed >> 9;
  const int most = fast >= 10 ? 15 : tables->limit[(high >> 3 & 7) * 10 + fast];
  const int want = flight_g_target((int)lround(c * 32767), (int)lround((double)air->pull), most), g = s8(s->g);
  s->g = (g + (want > g) - (want < g)) & 0xff;
  const int load = abs(s8(s->g)), over = load > 5 ? (load - 5) / 10 : 0;
  const int row = high >> 2; // 1024 units a row
  const int index = (row < 8 ? row : 8) * 8 + (over < 7 ? over : 7);
  const bool flaps = (s->devices & 3) == 2;
  const int ref = (tables->ref[index] - (flaps ? 23 : 0)) * 32, easy = (tables->ref[index & ~7] - (flaps ? 23 : 0)) * 32;
  s->ceiling = tables->ceil[index] * 32;
  s->flags = s->speed < ref - ref / 4 ? s->flags | STALL : s->flags & ~STALL;

  // The path follows.
  double way[3];
  path_wanted(s, ref, easy, pitch, bank, way);
  const double part = air->moving ? 1 - exp(-TICK / PATH_FOLLOWS) : 1;
  for (int i = 0; i < 3; i++) air->path[i] = (float)((double)air->path[i] + (way[i] - (double)air->path[i]) * part);
  air->moving = 1;
  move(&s->xExt, &s->x, &s->xLo, (double)air->path[0]);
  move(&s->zExt, &s->z, &s->zLo, (double)air->path[2]);
  int64_t alt = (int64_t)s->alt * 65536 + s->altFrac + llround((double)air->path[1] * 65536);
  if (alt >= (int64_t)TOP * 65536) { alt = (int64_t)TOP * 65536 - 1; air->path[1] = 0; }
  if (alt >> 16 <= GROUND) { alt = (int64_t)GROUND * 65536; s->flags &= ~STALL; }
  s->alt = (int32_t)(alt >> 16);
  s->altFrac = (int32_t)(alt & 0xffff);

  // Thrust against drag, in the original's whole numbers: the same speeds to the knot.
  const bool f29 = s->plane == PLANE_F29;
  const int drag = 63 - (s->alt >> 8) + ((((s->speed >= 0x1220 ? s->speed + 0x50 : s->speed) >> 1) * (f29 ? 5 : 6)) >> 8);
  const int thrust = s->throttle > 135 ? s->throttle - 135 : 0;
  int force = thrust * 8 / (load > 10 ? load : 10) - 2 * (int)floor(sine(pitch) * 127.99) - drag - drag / 4;
  if (s->modes & BRAKE) force -= f29 ? 159 : 153;
  if (flaps) force -= 15;
  int64_t speed = (int64_t)s->speed * 65536 + s->speedFrac + (int64_t)force * 2048;
  if (speed < 0) speed = 0;
  if (speed > 0x1fffffff) speed = 0x1fffffff;
  s->speedFrac = (int32_t)(speed & 0xffff);
  s->speed = (int32_t)(speed >> 16);
  if (s->speed > s->ceiling) s->speed = s->speed - 6 > s->ceiling ? s->speed - 6 : s->ceiling;

  const int often = f29 ? 32 : 64; // the speed hold decides
  s->tick++;
  s->options = s->tick % often ? 0 : 0x40;
  if (s->alt <= GROUND) { s->groundBank = s->bank; s->bank = 0; }
  flight_touch(tables, s);
}

FlightState flight_advance_advanced(const FlightTables *tables, const FlightState *state, const FlightControls *controls, int ticks, int turn_rate) {
  if (state->ending) return *state;
  FlightState s = *state;
  FlightControls c = *controls;
  int left = ticks < 1 ? 1 : ticks > 25 ? 25 : ticks;
  const double turns = turn_rate ? turn_rate * TICK : 1.0 / left;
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
    fly(tables, &s, keys, c.shift, right, back, turns);
    left--;
  }
  return s;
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
