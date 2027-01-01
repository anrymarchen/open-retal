#include "flight.h"

#include <math.h>
#include <string.h>

// JavaScript's integer operators.
static int32_t s16(int64_t v) { return (int16_t)(uint16_t)v; }
static int32_t s8(int64_t v) { return (int8_t)(uint8_t)v; }
static int32_t u16(int64_t v) { return (uint16_t)v; }
static int32_t div_(int64_t a, int64_t b) { return (int32_t)(a / b); }       // towards zero
static int64_t floor_shift(int64_t v, int n) { return v >> n; }              // Math.floor(v / 2^n)
static int32_t sar(int64_t v, int n) { return (int32_t)(uint32_t)v >> n; }   // v >> n
static int64_t floor_div(int64_t a, int64_t b) { return a / b - (a % b != 0 && (a < 0) != (b < 0)); }
static int32_t angle(int32_t a) { return ((a >> 6) & 0x3ff) * 2; }           // 16-bit angle -> byte offset in the sine table
static int32_t odd_(int32_t v) { return ((v >> 7) ^ (v >> 6)) & 1; }         // bits 6 and 7 of a high byte differ
static int32_t max_(int32_t a, int32_t b) { return a > b ? a : b; }
static int32_t min_(int32_t a, int32_t b) { return a < b ? a : b; }
static int32_t abs_(int32_t v) { return v < 0 ? -v : v; }

void flight_load_tables(FlightTables *t, Bytes exe) {
  if (exe.size < 512) ort_fail("flight tables: X.EXE is too short");
  const uint8_t *img = exe.data + 512;
  const size_t size = exe.size - 512;
  const struct { const char *name; int pattern[6]; int n, skip; } find[] = {
    { "sine", { 0x8b, 0x85, -1, -1, 0xf7, 0xe9 }, 6, 2 },
    { "runways", { 0xbe, -1, -1, 0x03, 0xf0, 0xad }, 6, 1 },
    { "limit", { 0xbb, -1, -1, 0xd7, 0x8a, 0xc8 }, 6, 1 },
    { "ref", { 0x8a, 0x87, -1, -1, 0x8a, 0xe7 }, 6, 2 },   // followed by 75
    { "ceil", { 0x8a, 0x87, -1, -1, 0x8a, 0xe7 }, 6, 2 },  // followed by d1 e0
  };
  size_t at[5];
  for (int f = 0; f < 5; f++) {
    size_t i = 0;
    for (;; i++) {
      if (i + 8 > size) ort_fail("flight table not found in X.EXE: %s", find[f].name);
      int k = 0;
      while (k < find[f].n && (find[f].pattern[k] < 0 || img[i + (size_t)k] == find[f].pattern[k])) k++;
      if (k < find[f].n) continue;
      if (f == 3 && img[i + 6] != 0x75) continue;
      if (f == 4 && (img[i + 6] != 0xd1 || img[i + 7] != 0xe0)) continue;
      break;
    }
    at[f] = rd16(img + i + (size_t)find[f].skip);
  }
  ort_need(size, at[0], 2 * 1280, "sine table");
  ort_need(size, at[1], 20 * 4, "runway table");
  ort_need(size, at[2], sizeof t->limit, "load limit table");
  ort_need(size, at[3], sizeof t->ref, "stall speed table");
  ort_need(size, at[4], sizeof t->ceil, "speed ceiling table");
  for (int i = 0; i < 1280; i++) t->sine[i] = rds16(img + at[0] + 2 * i);
  for (int th = 0; th < 4; th++) for (int r = 0; r < 5; r++) {
    const uint8_t *w = img + at[1] + 20 * th + 4 * r;
    t->runways[th][r].x = rd16(w);
    t->runways[th][r].z = rd16(w + 2);
  }
  memcpy(t->limit, img + at[2], sizeof t->limit);
  memcpy(t->ref, img + at[3], sizeof t->ref);
  memcpy(t->ceil, img + at[4], sizeof t->ceil);
}

// Keyboard: two key bits per axis -> -full, 0, +full, or half in the current direction.
static void axes(int keys, int *roll, int *pitch) {
  int al = keys & 0x94;
  al = ((al << 1) | (al >> 7)) & 0xff;
  int ax = u16(al | (keys & 0xff00));
  ax = u16((ax << 1) | (ax >> 15));
  al = ax & 0xff;
  int t = al + 0xc0; al = ((t << 1) | (t >> 8)) & 0x3f;
  t = al + 0xe0; al = ((t << 1) | (t >> 8)) & 0xff;
  al = ((al >> 2) | (al << 6)) & 0xff; *roll = al >> 6;
  al = ((al >> 2) | (al << 6)) & 0xff; *pitch = al >> 6;
}

// full is negative for pitch: the same key bits mean the opposite sign there.
static int command(int code, int full, int previous) {
  if (code == 1) return -full;
  if (code == 2) return full;
  if (code == 3) return previous < 0 ? -(abs_(full) >> 1) : abs_(full) >> 1;
  return 0;
}

typedef struct { int raw, value, out; } Axis;
static Axis one_axis(int dt88, int code, int full, int last, int target, int slew) {
  const int raw = command(code, full, last);
  const int mean = sar(raw - s16(target), 1) + s16(target);     // half-way to the new target
  const int step = mean ? dt88 >> 1 : dt88;                     // slew: half speed away from zero
  const int from = s16(slew);
  const int value = from <= mean ? min_(from + step, mean) : max_(from - step, mean);
  return (Axis){ raw, value, sar((int64_t)dt88 * value, 16) };
}

// Keys to roll and pitch commands.
FlightInput flight_input(const FlightState *s, int dt88, int keys, int shift) {
  int roll, pitch;
  axes(keys, &roll, &pitch);
  const Axis r = one_axis(dt88, roll, shift ? 0x2600 : 0x1300, s16(s->rollCmd), s->rollTarget, s->rollSlew);
  const Axis p = one_axis(dt88, pitch, shift ? -0x1800 : -0x1000, s16(s->pitchCmd), s->pitchTarget, s->pitchSlew);
  const bool dead = s->state == 12 || (s->flags & 8);
  return (FlightInput){
    u16(r.raw), u16(r.value), u16(dead ? 0 : r.out),
    u16(p.raw), u16(p.value), u16(dead ? 0 : div_((int64_t)p.out * 32768, dt88)),
  };
}

// The original's joystick (56AF): half-way to where the stick is, 7/64 of it a tick, which is more than an arrow gives;
// nothing in the middle seventh.
static int stick_command(int dt88, int now, int before) {
  const int full = (dt88 >> 3) - (dt88 >> 6), least = dt88 >> 6;
  const int out = div_((int64_t)(sar(now - before, 1) + before) * full, STICK_FULL);
  return abs_(out) < least ? 0 : out;
}

int flight_g_target(int c, int cmd, int limit) {
  int a = s16(cmd) >> 1;
  a = max_(-0x2cff, min_(0x2cff, a));
  const int cu = u16(c);
  int hold = 0x63;                                            // 10 sec(bank) - 10 + 10 cos(bank)
  if (cu >= 10 && cu <= 0xfff6) {
    const int q = abs_(div_(0x4ffff, c));
    if (q < 100) hold = (0xf6 + q + (u16(20 * s8(cu >> 8) + 0x80) >> 8)) & 0xff;
  }
  int al = s8(hold);
  if (limit < al) al = s8(((al + limit) & 0xff) >> 1);        // over the envelope: average with it
  const int demand = s8(div_(a, 90));
  const int sum = al + demand;
  if (sum > 127 || sum < -128) return (al & 0xff) + (demand & 0xff) > 0xff ? -30 : 90;
  return max_(-30, min_(90, sum));
}

static int ground_pitch(int value, int alt, int speed, int dt88) {
  if (alt > 20) return value;
  int a = value;
  if (a & 0x8000) a = min_(a + (dt88 >> 2), 0x10000) & 0xffff;
  else a = max_(a - (dt88 >> 4), 0);
  int up = u16((int64_t)speed * 2);
  if (up >> 8 >= 8) up = 0x7ff;
  if (a < up) return a;
  if (s16(a) > s16(up)) return up;
  if (up >> 8 >= 1) up = 0x100;
  const int down = s16(-up);
  return s16(a) >= down ? a : u16(down);
}

// The position along one axis: 8 bits past the map's edge, the word, the fraction.
static void move_(int ext, int high, int low, int64_t d, int32_t *out_ext, int32_t *out_high, int32_t *out_low) {
  int64_t t = ((int64_t)s8(ext) * 65536 + high) * 65536 + low + d;
  const int64_t e = floor_shift(t, 32);
  t -= e * 4294967296LL;
  *out_ext = (int32_t)(e & 0xff);
  *out_high = (int32_t)(t >> 16);
  *out_low = (int32_t)(t & 0xffff);
}

FlightState flight_step(const FlightTables *tables, const FlightState *p, const FlightFrame *frame) {
#define SIN(off) tables->sine[(off) >> 1]
#define COS(off) tables->sine[256 + ((off) >> 1)]
  const int dt = frame->dt, dt88 = dt << 8;
  FlightState s = *p;
  const FlightInput in = flight_input(p, dt88, frame->keys, frame->shift);
  s.rollTarget = in.roll_target; s.rollSlew = in.roll_slew; s.rollCmd = in.roll_cmd;
  s.pitchTarget = in.pitch_target; s.pitchSlew = in.pitch_slew; s.pitchCmd = in.pitch_cmd;
  if (frame->joystick) { // in the middle the arrows count; else they wait as they were
    const int roll = stick_command(dt88, frame->stick_roll, p->stick_roll), pitch = stick_command(dt88, frame->stick_pitch, p->stick_pitch);
    s.stick_roll = frame->stick_roll; s.stick_pitch = frame->stick_pitch;
    if (roll || pitch) {
      const bool dead = p->state == 12 || (p->flags & 8);
      s.rollTarget = p->rollTarget; s.rollSlew = p->rollSlew; s.pitchTarget = p->pitchTarget; s.pitchSlew = p->pitchSlew;
      s.rollCmd = u16(dead ? 0 : roll); s.pitchCmd = u16(dead ? 0 : div_((int64_t)pitch * 32768, dt88));
    }
  }
  if (frame->before) frame->before(&s, frame->context);

  // overspeed damage to flaps (low byte) and gear (high byte)
  int lo = s.devices & 3, hi = (s.devices >> 8) & 3;
  if (lo & 2) { if (p->speed >= 0x820) lo |= 4; if (p->speed >= 0xb68) lo = 7; }
  if (hi & 2) { if (p->speed >= 0x790) hi |= 4; if (p->speed >= 0xa28) hi = 7; }
  s.devices = lo | (hi << 8);
  if (s.auto_ & 2) {                                           // throttle ramp to full (Z)
    const int t = s.throttle + 4 * dt;
    if (t < 500) s.throttle = t; else { s.throttle = 500; s.auto_ &= ~2; }
  }
  // autopilot speed hold: the speed brake opens above the speed it was switched on at
  if ((p->options & 0x40) && (s.pilot & 2) && p->alt > 20) s.modes = (s.modes & ~2) | (p->speed >= s.autoSpeed ? 2 : 0);
  if (s.auto_ & 0x20) {                                        // self levelling
#define TOWARD0(v, by) u16(s16(v) < 0 ? -max_(abs_(s16(v)) - (by), 0) : max_(abs_(s16(v)) - (by), 0))
    s.pitch = TOWARD0(s.pitch, 32 * dt);
    if (!s.pitch) { s.bank = TOWARD0(s.bank, 128 * dt); if (!s.bank) s.auto_ &= ~0x20; }
  }
  // fuel
  bool empty = (s.engine & 8) != 0;
  if (!empty) {
    int64_t f = (int64_t)s.fuel * 65536 + s.fuelLo - (int64_t)s.throttle * 16 * dt;
    const bool borrow = f < 0;
    if (borrow) f += 4294967296LL;
    s.fuel = (int32_t)floor_shift(f, 16); s.fuelLo = (int32_t)(f % 65536);
    if (borrow || s.fuel == 0) { s.fuel = 0; empty = true; }
  }
  if (empty) s.throttle = max_(s.throttle - (dt >> 1), 0);

  // pitch rate
  const int bank_off = angle(s.bank);
  int cmd = s16(s.pitchCmd);
  if ((((bank_off >> 8) + 1) & 2) && !odd_(((s.pitch >> 8) & 0x60) << 1)) cmd >>= 2;
  const int64_t prod = (int64_t)cmd * COS(bank_off);
  const int64_t top = floor_shift(prod, 16);
  int64_t v = prod;
  if (top >= 0x1000) v = 0x10000000; else if (top < -0x1000) v = -0x10000000;
  const int rate = div_(floor_shift(v, 1), 4 * (int64_t)max_(s16(p->speed), 2000));

  // load factor
  const int alt_hi = p->alt >> 8, spd = p->speed >> 9;
  const int limit = spd >= 10 ? 15 : tables->limit[((alt_hi & 0x38) >> 3) * 10 + spd];
  int want = flight_g_target(COS(bank_off), s.pitchCmd, limit);
  if (p->alt <= 20 && p->speed < 0x230) want = 10;
  const int g = s8(p->g), far = abs_(s8((want - g) & 0xff));
  s.g = u16(far <= dt ? want : s8((want - g) & 0xff) < 0 ? g - dt : g + dt) & 0xff;

  // pitch, with the flip over the vertical
  int pitch = u16(s.pitch + floor_shift((int64_t)rate * dt88 * 8, 16));
  int heading = s.heading, bank = s.bank;
  if (odd_(pitch >> 8)) { heading = u16(heading + 0x8000); bank = u16(bank + 0x8000); pitch = u16(~pitch) ^ 0x8000; }
  s.pitch = ground_pitch(pitch, p->alt, p->speed, dt88);
  const int pitch_off = angle(s.pitch);

  // heading: the bank part is per frame, the pull part is scaled by time
  int lean = bank;
  if (odd_(lean >> 8)) lean = u16(-lean) ^ 0x8000;
  int turn = sar((int64_t)s16(lean) * COS(pitch_off), 21);
  if (frame->turn_rate) {                               // hundredths of a unit are carried over
    const int64_t t = p->turnCarry + (int64_t)turn * frame->turn_rate * dt;
    turn = (int)floor_div(t, 100);
    s.turnCarry = (int32_t)(t - (int64_t)turn * 100);
  }
  heading = u16(heading + turn);
  if (!(((pitch_off >> 8) ^ (pitch_off >> 9)) & 1)) {
    int64_t q = (int64_t)s16(s.pitchCmd) * SIN(bank_off);
    const int64_t h = floor_shift(q, 16);
    if (h >= 0x1000) q = 0x0fff * 65536LL + 0xff00 + (q & 0xff); else if (h < -0x1000) q = -0x10000000LL + (q & 0xff);
    heading = u16(heading + sar((int64_t)s16(u16(floor_shift(q * 8, 16))) * dt88, 16));
  }

  // stall reference, speed ceiling, sink or surplus, departure
  s.flags &= ~8;
  const int load = max_(abs_(s8(s.g)) - 5, 0);
  int row = (alt_hi << 1) & 0xff;
  if (row >= 0x48) row = 0x40;
  const int index = (row & 0x78) | min_(load / 10, 7);
  const bool flaps_out = ((s.devices ^ 2) & 3) == 0;
  const int ref = u16((int64_t)(tables->ref[index] - (flaps_out ? 23 : 0)) * 32);
  s.ceiling = tables->ceil[index] << 5;
  const int k = s8(u16((int64_t)(s8(u16(COS(pitch_off)) >> 8) * s8(u16(COS(bank_off)) >> 8)) * 2) >> 8);
  int lift;
  if (p->speed >= ref) lift = u16((int64_t)s8(u16((int64_t)(p->speed - ref) * 4) >> 8) * k - 0x0c00);
  else if (p->speed - ref + (ref >> 2) >= 0) {
    const int q = (int)floor_div((int64_t)(p->speed - ref + (ref >> 2)) * 65536, ref);
    lift = u16((q >> 3) + (q >> 4) - 0x0c00);
  } else {                                                    // departure: nose drops
    int a = u16(s.pitch - (dt88 >> 2));
    if (s16(a) <= s16(0xc001)) { heading = u16(heading + bank); bank = 0; a = 0xc001; }
    s.pitch = ground_pitch(a, p->alt, p->speed, dt88);
    s.flags |= 8;
    lift = u16(-0x0c00);
  }

  // position: speed*dt/512 units of distance per frame
  const int along = sar((int64_t)dt88 * s16(p->speed), 16);
  const int64_t y = (int64_t)p->alt * 65536 + p->altFrac + (int64_t)s16(lift) * (dt88 >> 4) + (int64_t)SIN(pitch_off) * along;
  int64_t alt = floor_shift(y, 16), frac = y - alt * 65536;
  if (s16(u16(alt)) <= 20) { alt = 20; frac = 0; s.flags &= ~8; }
  else if (u16(alt) >> 8 >= 0x40) { alt = 0x3fff; frac = 0xffff; }
  s.alt = u16(alt); s.altFrac = (int32_t)frac;
  const int hdg = angle(heading), flat = sar((int64_t)COS(pitch_off) * along * 2, 16);
  move_(p->xExt, p->x, p->xLo, (int64_t)flat * s16(u16(-SIN(hdg))), &s.xExt, &s.x, &s.xLo);
  move_(p->zExt, p->z, p->zLo, (int64_t)flat * COS(hdg), &s.zExt, &s.z, &s.zLo);

  // roll
  int roll = max_(-dt88, min_(dt88, s16(s.rollCmd)));
  if (s.alt <= 20) { if (p->speed >> 8) heading = u16(heading + roll); roll = 0; }  // nosewheel above 32 kt
  s.bank = u16(bank + roll * 8);
  s.heading = heading;

  // airspeed: thrust against drag
  // The F-29's numbers are set at EEEC: less drag with the speed, a stronger brake.
  const bool f29 = s.plane == PLANE_F29;
  const int d = ((63 - (s.alt >> 8)) & 0xff) + (((((p->speed >= 0x1220 ? p->speed + 0x50 : p->speed) >> 1) * (f29 ? 5 : 6)) >> 8) & 0xff);
  int a = div_((int64_t)max_(s.throttle - 135, 0) * 8, max_(abs_(s8(s.g)), 10));
  a -= 2 * s8(u16(SIN(pitch_off)) >> 8);
  a -= d + (d >> 2);
  if (s.alt <= 20) a -= 50;
  if (s.modes & 2) a -= f29 ? 159 : 153;
  if (flaps_out) a -= 15;
  int64_t sp = (int64_t)u16(p->speed) * 65536 + p->speedFrac + (int64_t)s16(u16((int64_t)a * 4)) * dt88 * 2;
  sp = ((sp % 4294967296LL) + 4294967296LL) % 4294967296LL;
  int speed = (int)(sp / 65536);
  s.speedFrac = (int32_t)(sp % 65536);
  if (speed >> 8 >= 0x20) speed = s8(speed >> 8) >= 0x20 ? 0x1fff : 0;
  if (s16(speed) > s16(s.ceiling)) speed = max_(speed - 6 * dt, s.ceiling);
  s.speed = u16(speed);

  if (s.alt <= 20) { s.groundBank = s.bank; s.bank = 0; }     // the ground test squares the wings
  if (frame->after) frame->after(&s, frame->context);
  return s;
#undef SIN
#undef COS
#undef TOWARD0
}

// ---- A whole flight: states, key events, ground test ----------------------

enum { LANDED = 0x10, RAMP = 2, LEVEL = 0x20, CRASHED = 7, DAMAGED = 15 };

static FlightState blank(void) {
  return (FlightState){
    .theatre = 2, .heading = 0x8000, .g = 10, .alt = 20, .throttle = 300, .fuel = FUEL_START, .ceiling = 0x1fff, .auto_ = 1,
  };
}

void flight_apply(FlightState *s, FlightEvent e) {
  switch (e.kind) {
    case EVENT_THROTTLE: s->throttle = max_(0, min_(500, s->throttle + e.amount)); s->auto_ &= ~RAMP; break;
    case EVENT_GEAR: if (s->alt > 20 && !(s->devices & 0x0100)) s->devices ^= 0x0200; break;
    case EVENT_FLAPS: if (!(s->devices & 1)) s->devices ^= 2; break;
    case EVENT_BRAKE: s->modes ^= 2; break;
    case EVENT_FULL: s->auto_ |= RAMP; break;
    case EVENT_LEVEL: s->auto_ |= LEVEL; break;
    case EVENT_AUTOPILOT:
      if (s->pilot & 2) { s->pilot &= ~2; s->modes &= ~2; s->auto_ &= ~LEVEL; }
      else { s->pilot |= 2; s->auto_ |= LEVEL; s->autoSpeed = s->speed; }
      break;
  }
}

// Angle limits are in 2048ths of a circle. Run every frame the plane is on the ground.
static FlightReason ground_test(const FlightTables *tables, const FlightState *s, bool touchdown) {
  bool on = false;
  for (int r = 0; r < 5 && !on; r++) {
    const int dx = s16(u16(s->x - tables->runways[s->theatre][r].x)), dz = s16(u16(s->z - tables->runways[s->theatre][r].z));
    on = abs_(dx) <= 150 && dz >= -2550 && dz <= 50;
  }
  if (!on) return REASON_RUNWAY;
  if (abs_(s16(s->groundBank)) >> 5 > 28) return REASON_BANK;
  // Only for coming down (957F): on the ground already, too much pitch ends the test and harms nothing.
  if (abs_(s16(s->pitch)) >> 5 > min_(s->speed, 880) >> 4) return touchdown ? REASON_PITCH : REASON_NONE;
  if (touchdown && s->speed < 40) return REASON_SLOW;
  if (((s->devices >> 8) & 3) != 2) return REASON_GEAR;
  if ((s->modes & 2) && s->throttle >= 350) return REASON_BRAKE;
  if (s->speed > 2608) return REASON_OVERSPEED;
  return REASON_NONE;
}

FlightState flight_start(const FlightTables *tables, bool runway, int theatre, int base) {
  FlightState s = blank();
  s.theatre = theatre;
  if (runway) {
    // The base each theatre begins with (DDC4): Arizona's second, the others' first.
    const int home = base >= 0 && base < 5 ? base : theatre == 0;
    const int x = tables->runways[theatre][home].x, z = u16(tables->runways[theatre][home].z - 100);
    s.x = x; s.z = z; s.xExt = s16(x) < 0 ? 255 : 0; s.zExt = s16(z) < 0 ? 255 : 0;
    s.throttle = 135; s.devices = 0x0200; s.modes |= 2; s.auto_ = 1 | LANDED; // brakes on
    return s;
  }
  s.alt = 3000; s.z = u16(-2533); s.zExt = 255; s.speed = 3200; s.autoSpeed = 3200; s.throttle = 500;
  return s;
}

void flight_touch(const FlightTables *tables, FlightState *s) {
  if (s->alt <= 20) {
    s->reason = ground_test(tables, s, !(s->auto_ & LANDED));
    if (s->reason) s->ending = s->reason == REASON_BRAKE || s->reason == REASON_OVERSPEED ? DAMAGED : CRASHED;
    else s->auto_ |= LANDED;
  } else s->auto_ &= ~LANDED;
}

static void apply_events(FlightState *s, void *context) {
  const FlightControls *c = context;
  for (int i = 0; i < c->event_count; i++) flight_apply(s, c->events[i]);
}

FlightState flight_advance(const FlightTables *tables, const FlightState *state, const FlightControls *controls, int ticks, int turn_rate) {
  if (state->ending) return *state;
  const int dt = max_(1, min_(25, ticks));
  const int keys = (controls->left ? KEY_LEFT : 0) | (controls->right ? KEY_RIGHT : 0) | (controls->up ? KEY_UP : 0) | (controls->down ? KEY_DOWN : 0);
  const FlightFrame frame = { .dt = dt, .keys = keys, .shift = controls->shift ? 4 : 0, .turn_rate = turn_rate, .before = apply_events, .context = (void *)controls,
    .joystick = controls->joystick, .stick_roll = (int)lround(-controls->joy_roll * STICK_FULL), .stick_pitch = (int)lround(controls->joy_pitch * STICK_FULL) };
  FlightState s = flight_step(tables, state, &frame);
  s.tick = state->tick + dt;
  const int often = s.plane == PLANE_F29 ? 5 : 6;
  s.options = (s.tick >> often) != (state->tick >> often) ? 0x40 : 0;  // speed hold decides every 64 ticks, the F-29's every 32
  flight_touch(tables, &s);
  return s;
}

// The picture's bank is positive to the right, the game's to the left.
Pose flight_pose(const FlightState *s) {
  // Past the edge of the map the position goes on in an overflow byte.
  Pose p = { 0 };
  p.theatre = s->theatre;
  p.x = s8(s->xExt) * 65536.0 + u16(s->x) + s->xLo / 65536.0;
  p.z = s8(s->zExt) * 65536.0 + u16(s->z) + s->zLo / 65536.0;
  p.altitude = s->alt + s->altFrac / 65536.0;
  p.heading = fmod(360 - (s->heading * 360.0) / 65536, 360);
  p.pitch = (s16(s->pitch) * 360.0) / 65536;
  p.bank = -((s16(s->bank) * 360.0) / 65536);
  p.speed = s->speed >> 3;
  p.g = s8(s->g) / 10.0;
  p.throttle = s->throttle / 500.0;
  p.fuel = fmin(1, (double)s->fuel / FUEL_FULL);
  p.fuel_left = s->fuel;
  p.stall = (s->flags & 8) != 0;
  p.gear = (uint8_t)(s->devices >> 8 & 7);
  p.flaps = (uint8_t)(s->devices & 7);
  p.brakes = (s->modes & 2) != 0;
  p.autopilot = (s->pilot & 2) != 0;
  return p;
}

// 5819, from the timer.
void flight_blackout(Blackout *b, int g, int counts) {
  for (; counts > 0; counts--) {
    const int to = g <= -24 ? 1 : g >= 50 ? -1 : 0;
    if (!to) {
      b->way -= (b->way > 0) - (b->way < 0);
      if (b->depth > 0) b->depth--;
      continue;
    }
    if (b->way != 100 * to) b->way += to;
    if (b->depth < 100) b->depth++;
  }
}

// 58CD, the VGA palette: red goes up or down, green and blue only down.
void flight_tint(const Blackout *b, int add[3]) {
  add[0] = 2 * b->way;
  add[1] = add[2] = -2 * b->depth;
}
