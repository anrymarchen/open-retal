// Flies the original's flight model and the advanced one side by side and compares the numbers that must stay the
// same (within the tolerances given here), then what must be different: inertia, the path, the sink in a bank.
// Prints the table. Needs the player's game files; without them it passes and says so.
//   test_flight_advanced <project folder>
#include <math.h>
#include <string.h>

#include "assist.h"
#include "check.h"
#include "files.h"
#include "flight.h"
#include "flight_advanced.h"

typedef FlightState Advance(const FlightTables *, const FlightState *, const FlightControls *, int, int);
static Advance *const MODEL[2] = { flight_advance, flight_advance_advanced };
static FlightTables tables;
enum { TURN = 40, STEP = 2, SECOND = 100 / STEP };
static const FlightControls NONE = { 0 }, LEFT = { .left = true }, UP = { .down = true }; // down pulls up

static double signed16(int32_t v) { return (int16_t)(uint16_t)v; }
static double degrees(int32_t v) { return signed16(v) * 180 / 32768; }
static FlightState start(int plane, int knots, int alt) {
  FlightState s = flight_start(&tables, false, 2, -1);
  s.plane = plane; s.speed = knots * 8; s.alt = alt;
  s.x = s.z = s.xExt = s.zExt = 0;
  return s;
}
static FlightState on_wheels(void) {
  FlightState s = flight_start(&tables, true, 2, -1);
  s.speed = 800; s.modes = 0;
  return s;
}
static FlightState step(int m, FlightState s, FlightControls c) { return MODEL[m](&tables, &s, &c, STEP, TURN); }

// old, new: a line of the table, and whether they agree to within so many percent or so much.
static void same(const char *what, double old, double new_, double percent, double least) {
  const double off = fabs(new_ - old), most = fmax(fabs(old) * percent / 100, least);
  printf("%-52s %9.2f %9.2f   (%g%% or %g)%s\n", what, old, new_, percent, least, off <= most ? "" : "  WRONG");
  if (off > most) failures++;
}
static void holds(const char *what, bool ok) { if (!ok) { printf("WRONG: %s\n", what); failures++; } }

// Degrees a second once it is steady. Kept at its height, speed and (for a turn) bank.
enum { ROLLING, PITCHING, TURNING };
static double rate(int m, int kind, int plane, int knots, double bank, FlightControls c) {
  FlightState s = start(plane, knots, 3000);
  double sum = 0;
  for (int i = 0; i < 3 * SECOND; i++) {
    s.bank = (int32_t)lround(bank * 32768 / 180) & 0xffff; // for the roll too: at a bank of 90 both may stall
    if (kind == TURNING || i % 25 == 0) s.pitch = 0; // not over the top
    const FlightState b = s;
    s = step(m, s, c);
    if (i >= 2 * SECOND) sum += kind == ROLLING ? degrees(s.bank - b.bank) : kind == PITCHING ? degrees(s.pitch - b.pitch) : degrees(s.heading - b.heading);
    s.speed = knots * 8; s.alt = 3000;
  }
  return sum;
}

// Level at this height, for so long: the speed at the end.
static double speed_after(int m, int plane, int from, int alt, int throttle, bool brake, int seconds) {
  FlightState s = start(plane, from, alt);
  s.throttle = throttle; s.modes = brake ? 2 : 0;
  for (int i = 0; i < seconds * SECOND; i++) { s = step(m, s, NONE); s.alt = alt; s.altFrac = 0; s.pitch = 0; s.fuel = 8000; }
  return s.speed / 8.0;
}
// Units a second up at this pitch and speed.
static double climb(int m, int plane, int knots, double pitch) {
  FlightState s = start(plane, knots, 3584);
  double up = 0;
  for (int i = 0; i < 4 * SECOND; i++) {
    s.pitch = (int32_t)lround(pitch * 32768 / 180) & 0xffff; s.speed = knots * 8;
    s = step(m, s, NONE);
    if (i >= 2 * SECOND) up += s.alt - 3584 + s.altFrac / 65536.0;
    s.alt = 3584; s.altFrac = 0;
  }
  return up / 2;
}
static double climbed(int m, int plane) { // full throttle and the nose at 20 degrees: units in 20 s
  FlightState s = start(plane, 500, 1000);
  for (int i = 0; i < 20 * SECOND; i++) { s.pitch = 3641; s = step(m, s, NONE); }
  return s.alt - 1000;
}
static double stall_speed(int m, int plane, int alt, bool flaps) {
  FlightState s = start(plane, 300, alt);
  s.throttle = 0; s.devices = flaps ? 2 : 0;
  for (int i = 0; i < 60 * SECOND && !(s.flags & 8) && s.speed > 50 * 8; i++) { s.pitch = 0; s.alt = alt; s = step(m, s, NONE); }
  return s.speed / 8.0;
}
static double fuel_used(int m) {
  FlightState s = start(PLANE_F22, 400, 3000);
  for (int i = 0; i < 60 * SECOND; i++) { s = step(m, s, NONE); s.pitch = 0; s.alt = 3000; }
  return FUEL_START - (s.fuel + s.fuelLo / 65536.0);
}

// Flown with the arrow only: rolls to this bank, lets go, and tells how fast the height then changes. hold: a light
// pull, an arrow for that many steps.
enum { HERE = 2200 }; // so that it stays within one row of the tables, as in climb()
static double sink(int m, int knots, int bank, int pull, double *nose) {
  FlightState best = { 0 };
  double off = 1e9;
  for (int n = 0; n < 60; n++) {
    FlightState s = start(PLANE_F22, knots, HERE);
    for (int i = 0; i < 2 * SECOND; i++) { s = step(m, s, i < n ? LEFT : NONE); s.speed = knots * 8; s.alt = HERE; }
    if (fabs(degrees(s.bank) - bank) < off) { off = fabs(degrees(s.bank) - bank); best = s; }
  }
  if (nose) *nose = degrees(best.pitch);
  for (int i = 0; i < pull; i++) best = step(m, best, UP);
  for (int i = 0; i < SECOND; i++) { best = step(m, best, NONE); best.speed = knots * 8; }
  const double from = best.alt + best.altFrac / 65536.0;
  for (int i = 0; i < SECOND; i++) { best = step(m, best, NONE); best.speed = knots * 8; }
  return best.alt + best.altFrac / 65536.0 - from;
}

// Height, with what the speed is worth in height: 1.5625 units a second a knot, and a fall that gains 155 of them a second.
static double energy(int alt, int knots) { return alt + pow(knots * 1.5625, 2) / 310; }

// By how many degrees the picture turns from one state to the next, heading, pitch, bank and shaking together.
static void axes(const FlightState *s, double out[2][3]) {
  Pose p = flight_pose(s);
  const Bumps b = flight_bumps(s, 1);
  const double r = 3.14159265358979 / 180, h = (p.heading + b.heading) * r, n = (p.pitch + b.pitch) * r, k = (p.bank + b.bank) * r;
  const double ahead[3] = { sin(h) * cos(n), sin(n), cos(h) * cos(n) }, up[3] = { -sin(h) * sin(n), cos(n), -cos(h) * sin(n) }, right[3] = { cos(h), 0, -sin(h) };
  for (int i = 0; i < 3; i++) { out[0][i] = ahead[i]; out[1][i] = up[i] * cos(k) + right[i] * sin(k); }
}
static double turned_by(const FlightState *a, const FlightState *b) {
  double p[2][3], q[2][3], most = 0;
  axes(a, p); axes(b, q);
  for (int k = 0; k < 2; k++) most = fmax(most, acos(fmin(1, p[k][0] * q[k][0] + p[k][1] * q[k][1] + p[k][2] * q[k][2])));
  return most * 180 / 3.14159265358979;
}

int main(int argc, char **argv) {
  static Game game;
  static Notes notes;
  char error[700], name[80];
  if (argc != 2 || !files_open_game(argv[1], &game, &notes, error, sizeof error)) { puts("skipped: no game files"); return 0; }
  flight_load_tables(&tables, game.exe);
  FlightControls hard = LEFT, both = UP;
  hard.shift = both.shift = true;

  printf("%-52s %9s %9s   (tolerance)\n", "", "original", "advanced");
#define SAME(what, percent, least, ...) do { double v_[2]; for (int m = 0; m < 2; m++) v_[m] = __VA_ARGS__; same(what, v_[0], v_[1], percent, least); } while (0)
  SAME("roll, degrees a second", 2, 0, rate(m, ROLLING, 0, 400, 0, LEFT));
  SAME("roll with Ctrl", 2, 0, rate(m, ROLLING, 0, 400, 0, hard));
  for (int v = 500; v <= 700; v += 100) { // slower, the wings do not give that much
    snprintf(name, sizeof name, "nose up at %d kt, degrees a second", v);
    SAME(name, 4, 0, rate(m, PITCHING, 0, v, 0, UP)); // it gets steep and heavy on the way
  }
  SAME("nose up at 600 kt with Ctrl", 4, 0, rate(m, PITCHING, 0, 600, 0, both));
  holds("slow wings pull less", rate(1, PITCHING, 0, 250, 0, UP) < 0.4 * rate(0, PITCHING, 0, 250, 0, UP));
  for (int b = -75; b <= 75; b += 15) if (abs(b) > 15) {
    const double alone = rate(1, TURNING, 0, 400, b, NONE) / rate(0, TURNING, 0, 400, b, NONE);
    printf("turn at bank %d alone: %.2f of the original's\n", b, alone);
    holds("a bank alone turns the plane, but less", alone > 0.3 && alone < 0.65);
    snprintf(name, sizeof name, "turn at bank %d, pulling", b);
    SAME(name, 16, 0, rate(m, TURNING, 0, 400, b, UP));
  }
  // A stick: the response goes with how far it is moved, and all the way is an arrow, to the bit.
  puts("\nstick moved so far: roll, nose up at 500 kt, turn at bank 30 with that pull (degrees a second)");
  const double rest = rate(1, TURNING, 0, 500, 30, NONE), full[3] = { rate(1, ROLLING, 0, 400, 0, LEFT), rate(1, PITCHING, 0, 500, 0, UP), rate(1, TURNING, 0, 500, 30, UP) - rest };
  static const double parts[] = { 0.02, 0.1, 0.25, 0.5, 0.75, 1 };
  for (int i = 0; i < 6; i++) for (int way = -1; way <= 1; way += 2) {
    const double part = way * parts[i];
    const FlightControls left = { .stick = true, .roll = -part }, back = { .stick = true, .pitch = part };
    const double got[3] = { rate(1, ROLLING, 0, 400, 0, left), rate(1, PITCHING, 0, 500, 0, back), rate(1, TURNING, 0, 500, 30, back) - rest };
    printf("  %5.2f: %6.2f %6.2f %6.2f\n", part, got[0], got[1], got[2] + rest);
    for (int k = 0; k < (way < 0 ? 2 : 3); k++) holds("part of the stick gives that part of the response", fabs(got[k] - part * full[k]) < (k == 2 ? 0.06 : 0.03) * fabs(full[k]));
  }
  FlightState arrow = start(0, 450, 3000), stick = arrow;
  for (int i = 0; i < 10 * SECOND; i++) {
    const bool l = i / 40 % 4 == 1, r = i / 40 % 5 == 3, u = i / 40 % 7 == 6, d = i / 40 % 3 == 1;
    arrow = step(1, arrow, (FlightControls){ .left = l, .right = r, .up = u, .down = d, .shift = i > 300 });
    stick = step(1, stick, (FlightControls){ .stick = true, .roll = r - l, .pitch = d - u, .shift = i > 300 });
  }
  holds("a stick all the way is an arrow", !memcmp(&arrow, &stick, sizeof stick));
  FlightState wheels[2] = { on_wheels(), on_wheels() };
  for (int i = 0; i < SECOND; i++) for (int k = 0; k < 2; k++) wheels[k] = step(1, wheels[k], (FlightControls){ .stick = true, .roll = k ? 0.6 : 0.2 });
  holds("on the ground a stick steers from half way on", degrees(wheels[0].heading - 32768) == 0 && wheels[1].heading != 32768);
  puts("");

  static const char *const planes[2] = { "F-22", "F-29" };
  // The original's numbers for each 1024 units of height, at the middle of them; between them no step.
  double most_step = 0, before_step = speed_after(1, 0, 500, 200, 500, false, 60);
  for (int alt = 250; alt <= 9000; alt += 50) {
    const double now = speed_after(1, 0, 500, alt, 500, false, 60);
    most_step = fmax(most_step, fabs(now - before_step));
    before_step = now;
  }
  printf("top speed: at most %.1f kt more or less in 200 ft of height\n", most_step);
  holds("the top speed changes gradually with height", most_step < 12);
  for (int p = 0; p < 2; p++) {
#define NAMED(...) (snprintf(name, sizeof name, __VA_ARGS__), name)
    for (int alt = 1536; alt <= 15872; alt += alt == 1536 ? 2048 : 5700)
      SAME(NAMED("%s: top speed at %d units, kt", planes[p], alt), 1, 0, speed_after(m, p, 500, alt, 500, false, 120));
    SAME(NAMED("%s: from 300 kt, 3 s of full throttle", planes[p]), 1, 0, speed_after(m, p, 300, 3000, 500, false, 3));
    SAME(NAMED("%s: from 500 kt, 3 s of brake, no throttle", planes[p]), 1, 0, speed_after(m, p, 500, 3000, 0, true, 3));
    SAME(NAMED("%s: units climbed in 20 s, nose at 20 degrees", planes[p]), 3, 0, climbed(m, p));
    SAME(NAMED("%s: stall speed at 1536 units, kt", planes[p]), 1, 1, stall_speed(m, p, 1536, false));
    SAME(NAMED("%s: the same with flaps", planes[p]), 1, 1, stall_speed(m, p, 1000, true));
    SAME(NAMED("%s: stall speed at 9000 units", planes[p]), 1, 1, stall_speed(m, p, 9000, false));
  }
  for (int v = 300; v <= 700; v += 200) {
    SAME(NAMED("height, wings and nose level at %d kt, units/s", v), 3, 6, climb(m, 0, v, 0));
    SAME(NAMED("height, nose at 10 degrees at %d kt", v), 5, 6, climb(m, 0, v, 10));
    SAME(NAMED("height, nose at -10 degrees at %d kt", v), 5, 6, climb(m, 0, v, -10));
  }
  SAME("fuel in a minute", 1, 0, fuel_used(m));

  // The bank: not the same. The original's loss of height against ours, from what it does with the wings level.
  puts("\nheight lost in a bank against wings level, units a second (nose in the bank, degrees; after a pull of 0.1 s)");
  for (int v = 400; v <= 800; v += 200) for (int b = 30; b <= 75; b += 15) {
    static double before_;
    double nose[2], lost[2];
    for (int m = 0; m < 2; m++) lost[m] = climb(m, 0, v, 0) - sink(m, v, b, 0, &nose[m]);
    const double pulled = climb(1, 0, v, 0) - sink(1, v, b, 5, NULL);
    printf("  %d kt, bank %d: original %6.1f (%.2f), advanced %6.1f (%.2f; %.1f)\n", v, b, lost[0], nose[0], lost[1], nose[1], pulled);
    holds("height is lost, more the steeper", lost[1] > (b < 60 ? 5 : lost[0]) && (b == 30 || lost[1] > before_));
    before_ = lost[1];
  }

  // On its side the lift is sideways: the plane falls as anything does, 155 units a second a second, and does not stall.
  for (int v = 300; v <= 700; v += 200) {
    FlightState a = start(0, v, 6000);
    a.bank = 16384; a.throttle = 400;
    bool stall = false;
    for (int i = 0; i < 2 * SECOND; i++) { a = step(1, a, NONE); stall |= (a.flags & 8) != 0; }
    printf("%d kt, on its side for 2 s: %d units lower, nose at %.1f\n", v, 6000 - a.alt, degrees(a.pitch));
    holds("on its side the plane falls and does not stall", 6000 - a.alt > 350 && !stall && degrees(a.pitch) < -10);
  }
  // The g to read: a full arrow and Ctrl when fast.
  for (int k = 0; k < 2; k++) {
    FlightState a = start(0, 600, 1000);
    int g = 0;
    for (int i = 0; i < SECOND * 3; i++) { a = step(1, a, k ? both : UP); if ((int8_t)a.g > g) g = (int8_t)a.g; }
    printf("600 kt, a pull%s: %.1f g\n", k ? " with Ctrl" : "", g / 10.0);
    holds("6 g for the arrow, 9 with Ctrl", k ? g >= 80 : g >= 55 && g <= 75);
  }
  // Half dark soon at 9 g, black only much later; an arrow's pull later still.
  static const int strains[2][3] = { { 90, 2, 10 }, { 65, 4, 22 } }; // g, seconds to half dark, to black
  for (int k = 0; k < 2; k++) {
    Blackout b = { 0 };
    int half = 0, black = 0;
    for (int i = 1; i <= 60 * 50 && !black; i++) {
      flight_strain(&b, strains[k][0], 1);
      if (!half && b.depth >= 50) half = i;
      if (b.depth >= 100) black = i;
    }
    printf("blackout at %.1f g: half dark after %.1f s, black after %.1f\n", strains[k][0] / 10.0, half / 50.0, black / 50.0);
    holds("the blackout takes its time", abs(half - strains[k][1] * 50) < 50 && abs(black - strains[k][2] * 50) < 100);
    flight_strain(&b, 10, 100);
    holds("and clears", !b.depth && !b.way);
  }

  const FlightControls FORWARD = { .up = true };
  // The red-out: at the original's g, in two thirds of its time, whatever the frame rate; it clears as the original's.
  static const int pushes[4] = { -23, -24, -27, -30 };
  for (int k = 0; k < 4; k++) {
    int half[2] = { 0 }, all[2] = { 0 };
    for (int m = 0; m < 2; m++) {
      Blackout b = { 0 };
      for (int i = 1; i <= 4 * 50; i++) {
        (m ? flight_strain : flight_blackout)(&b, pushes[k], 1);
        if (!half[m] && b.way >= 50) half[m] = i;
        if (!all[m] && b.way >= 100 && b.depth >= 100) all[m] = i;
      }
    }
    printf("red-out at %.1f g, half and all, seconds: original %.2f %.2f, advanced %.2f %.2f\n", pushes[k] / 10.0, half[0] / 50.0, all[0] / 50.0, half[1] / 50.0, all[1] / 50.0);
    if (k) holds("the red-out takes two thirds of the time", all[0] == 100 && abs(all[1] * 3 - all[0] * 2) <= 3 && abs(half[1] * 3 - half[0] * 2) <= 3);
    else holds("none above -2.4 g", !half[0] && !half[1]);
  }
  Blackout once = { 0 }, often = { 0 };
  flight_strain(&once, -30, 31);
  for (int i = 0; i < 31; i++) flight_strain(&often, -30, 1);
  holds("the red-out is the same at any frame rate", once.way == often.way && once.depth == often.depth && once.way == 46);
  flight_strain(&once, 10, 46);
  holds("and it clears in the original's time", !once.way && !once.depth);
  // From level flight with Ctrl: red against black. And what must never redden.
  for (int v = 500; v <= 700; v += 200) {
    int half[2] = { 0 }, all[2] = { 0 };
    for (int k = 0; k < 2; k++) {
      FlightState a = start(0, v, 4000);
      FlightControls hard_ = k ? FORWARD : UP;
      hard_.shift = true;
      Blackout b = { 0 };
      for (int i = 1; i <= 12 * SECOND && !a.ending; i++) {
        a = step(1, a, hard_);
        flight_strain(&b, (int8_t)a.g, 1);
        if (!half[k] && b.depth >= 50) half[k] = i;
        if (!all[k] && b.depth >= 100) all[k] = i;
      }
    }
    printf("%d kt, from level, Ctrl: half dark after %.1f s, black %.1f (0: never); half red after %.1f, all red %.1f\n", v, half[0] / 50.0, all[0] / 50.0, half[1] / 50.0, all[1] / 50.0);
    holds("red comes well before black", all[1] && half[1] && (!all[0] || all[1] < 0.75 * all[0]) && (!half[0] || half[1] < half[0]));
  }
  for (int v = 300; v <= 700; v += 200) for (int k = 0; k < 4; k++) {
    static const char *const flown[4] = { "a push of 1 s", "half a stick forward for 3 s", "a loop", "on its back, hands off" };
    FlightState a = start(0, v, 5000);
    if (k == 3) a.bank = 32768;
    FlightControls gentle = { .stick = true, .pitch = -0.5 };
    Blackout b = { 0 };
    int least = 0, red = 0;
    for (int i = 0; i < 12 * SECOND && !a.ending; i++) {
      a = step(1, a, k == 0 && i < SECOND ? FORWARD : k == 1 && i < 3 * SECOND ? gentle : k == 2 ? UP : NONE);
      if ((int8_t)a.g < least) least = (int8_t)a.g;
      flight_strain(&b, (int8_t)a.g, 1);
      if (b.way > red) red = b.way;
    }
    printf("%d kt, %s: %.1f g at least, red %d of 100\n", v, flown[k], least / 10.0, red);
    holds("no red in ordinary flying", !red);
  }

  // Inertia: the roll builds up and dies away, and nothing swings back.
  FlightState s = start(0, 400, 3000);
  puts("\nroll, degrees: arrow held 0.5 s, then let go; original, advanced");
  FlightState o = s;
  double let_go[2] = { 0 };
  for (int i = 0; i < 2 * SECOND; i++) {
    const FlightState was = s;
    o = step(0, o, i < SECOND / 2 ? LEFT : NONE);
    s = step(1, s, i < SECOND / 2 ? LEFT : NONE);
    holds("the bank never swings back", signed16(s.bank - was.bank) >= 0);
    if (i == SECOND / 2 - 1) { let_go[0] = degrees(o.bank); let_go[1] = degrees(s.bank); }
    if (i % 5 == 4 && i < 60) printf("  %.1f s: %6.1f %6.1f\n", (i + 1) / (double)SECOND, degrees(o.bank), degrees(s.bank));
  }
  printf("  goes on after letting go: original %.1f, advanced %.1f\n", degrees(o.bank) - let_go[0], degrees(s.bank) - let_go[1]);
  holds("the roll goes on for a little", degrees(s.bank) - let_go[1] > 3 && degrees(s.bank) - let_go[1] < 20);
  holds("and has stopped", fabs((double)s.air.roll) < 1);

  // The path is behind the nose while it moves and with it soon after.
  s = start(0, 400, 3000);
  s = step(1, s, NONE);
  const double forward = hypot((double)s.air.path[0], (double)s.air.path[2]), before = (double)s.air.path[1];
  for (int i = 0; i < SECOND / 2; i++) s = step(1, s, UP);
  const double behind = degrees(s.pitch) - atan(((double)s.air.path[1] - before) / forward) * 180 / 3.14159265;
  printf("\nafter a pull of 0.5 s the nose is at %.1f degrees, the path %.1f behind it\n", degrees(s.pitch), behind);
  holds("the path follows a moment later", behind > 2 && behind < 15);

  // The same flight however time is cut, to the bit.
  FlightState cut[3];
  static const int cuts[3] = { 1, 2, 5 };
  for (int k = 0; k < 3; k++) {
    cut[k] = start(1, 450, 3000);
    for (int t = 0; t < 1000; t += cuts[k]) {
      const FlightControls c = { .left = t / 100 % 4 == 1, .right = t / 100 % 5 == 3, .down = t / 100 % 3 == 1, .up = t / 100 % 7 == 6 };
      cut[k] = flight_advance_advanced(&tables, &cut[k], &c, cuts[k], TURN);
    }
  }
  for (int k = 1; k < 3; k++) holds("the same at any frame rate", !memcmp(&cut[k], &cut[0], sizeof cut[0]));

  // Loops, rolls, dives and stalls: always whole numbers in their ranges, and the path never faster than the plane can be.
  s = start(0, 500, 9000);
  unsigned seed = 1;
  FlightControls any = NONE;
  for (int i = 0; i < 200000; i++) {
    if (i % 40 == 0) {
      seed = seed * 1103515245u + 12345u;
      const unsigned r = seed >> 16;
      any = (FlightControls){ .left = r & 1, .right = r & 2, .up = r & 4, .down = r & 8, .shift = r & 16 };
      s.throttle = (int)(r >> 5 & 511) > 500 ? 500 : (int)(r >> 5 & 511);
    }
    const FlightState was = s;
    s = step(1, s, any);
    if (s.alt < 2000) s.alt = 9000;
    s.fuel = 8000;
    const double moved = hypot(hypot(flight_pose(&s).x - flight_pose(&was).x, flight_pose(&s).z - flight_pose(&was).z), 0);
    if (s.ending || fabs(signed16(s.pitch)) > 16384 || s.speed < 0 || s.speed > 0x1fff || moved > 33 || s.x >> 16 || s.z >> 16) {
      printf("WRONG: step %d of the wild flight\n", i);
      failures++;
      break;
    }
  }

  // The weight in a loop: the pull is strong at the bottom and weak over the top, at any frame rate.
  for (int p = 0; p < 2; p++) for (int v = 400; v <= 600; v += 100) {
    FlightState a = start(p, v, 2500);
    double most = 0, least = 1e9;
    for (int i = 0; i < 12 * SECOND && !a.ending; i++) {
      const FlightState was = a;
      a = step(1, a, UP);
      const double turned = turned_by(&was, &a) * SECOND, up = degrees(a.pitch);
      if (i > SECOND / 2 && turned > most && fabs(signed16(a.bank)) < 16384) most = turned;
      if (fabs(signed16(a.bank)) > 16384 && fabs(up) < 30 && turned < least) least = turned;
    }
    printf("%s, loop from %d kt: the nose turns %.0f degrees a second at most on the way round, %.0f at least over the top\n", planes[p], v, most, least);
    holds("over the top the pull is weak", least < most * (v > 500 ? 0.85 : 0.75));
  }
  // 450 kt is enough for a loop from 10,000 feet, slow over the top but never stalled. At its bottom the plane has weight:
  // the nose takes its time to come up, and once it is level the plane still sinks.
  for (int p = 0; p < 2; p++) for (int v = 450; v <= 600; v += 150) {
    FlightState a = start(p, v, 2500);
    int part = 0, slow = 9999, out = 0, sinks = 0, down = 0;
    bool stall = false;
    for (int i = 0; i < 25 * SECOND && !a.ending && part < 4; i++) {
      a = step(1, a, UP);
      const bool over = abs((int)signed16(a.bank)) > 16384;
      stall |= (a.flags & 8) != 0;
      if (a.speed / 8 < slow) slow = a.speed / 8;
      if (part == 0 && over) part = 1;
      else if (part == 1 && !over && degrees(a.pitch) < -60) part = 2;
      else if (part == 2) { out++; if (degrees(a.pitch) >= 0) { part = 3; down = a.alt; } }
      else if (part == 3) { sinks++; if (a.air.path[1] >= 0) part = 4; }
    }
    printf("%s, loop from %d kt: %d kt at the slowest; from 60 down to level %.1f s, then sinks on for %.1f s and %d units; lowest %d\n", planes[p], v, slow, out / 50.0, sinks / 50.0, down - a.alt, a.alt);
    holds("450 kt is enough for a loop", part == 4 && !stall && a.alt > 1000);
    holds("and its bottom is heavy", out >= 2.4 * SECOND && sinks >= SECOND / 4 && down - a.alt > 40);
  }
  // Too slow for a loop: the stick all the way back, the nose up, and the plane stops climbing and sinks, belly first. Let go, and it flies again.
  for (int p = 0; p < 2; p++) for (int v = 250; v <= 300; v += 50) {
    FlightState a = start(p, v, 2500);
    int top = 0, hung = 0;
    double nose = 0, lead = 0;
    for (int i = 1; i < 10 * SECOND && !hung; i++) {
      a = step(1, a, UP);
      if (a.alt > top) top = a.alt;
      nose = degrees(a.pitch); lead = (double)a.air.lead * 57.3;
      if (i > SECOND && a.alt < top - 10) hung = i;
    }
    const int sank = a.alt;
    int flies = 0;
    for (int i = 1; i < 15 * SECOND && !flies; i++) { a = step(1, a, NONE); if (a.speed > 250 * 8 && fabs((double)a.air.lead) < 0.2) flies = i; }
    const double after = degrees(a.pitch);
    const FlightEvent level = { EVENT_LEVEL, 0 };
    FlightControls l = NONE;
    l.events = &level; l.event_count = 1;
    a = step(1, a, l);
    for (int i = 0; i < 8 * SECOND && a.air.path[1] < 0; i++) a = step(1, a, NONE);
    printf("%s, %d kt, all the way back: sinks after %.1f s, nose %.0f up, the way %.0f below it; let go, flies %.1f s later, nose %.0f; L, and level %d units below the top\n",
      planes[p], v, hung / (double)SECOND, nose, lead, flies / (double)SECOND, after, top - a.alt);
    holds("it hangs with the nose up and sinks", hung && nose > 20 && fabs(lead) > 25 && sank < top);
    holds("let go, it flies again and little height is lost", flies && !a.ending && top - a.alt < 1700);
  }
  // Straight up until it stops: it slides back, the nose falls through by itself, and it flies, at any frame rate.
  for (int p = 0; p < 2; p++) {
    FlightState ends[3];
    static const int frames[3] = { 1, 2, 5 };
    for (int f = 0; f < 3; f++) {
      FlightState a = start(p, 500, 3000);
      a.pitch = 16000;
      int top = 0, slow = 9999, back = 0, flies = 0, at = 0;
      for (int i = 0; i < 1500 && !a.ending; i += frames[f]) {
        if (i >= 100) a.throttle = 0;
        a = flight_advance_advanced(&tables, &a, &NONE, frames[f], 40);
        if (a.alt > top) top = a.alt;
        if (a.speed / 8 < slow) slow = a.speed / 8;
        if (a.air.path[1] < 0 && degrees(a.pitch) > 20) back += frames[f];
        if (!flies && a.alt < top && a.speed > 250 * 8 && fabs((double)a.air.lead) < 0.2) { flies = i; at = a.alt; }
        if (i < 800) ends[f] = a;
      }
      if (!f) {
        printf("%s, straight up, engine off: %d kt at the top (%d units); sinks nose up for %.1f s; flies again %d units lower\n", planes[p], slow, top, back / 100.0, top - at);
        holds("it stops, falls with the nose up, and flies again by itself", slow < 40 && back >= 80 && back < 400 && flies && top - at < 1300);
      }
    }
    holds("the same at any frame rate", abs(ends[0].alt - ends[1].alt) < 3 && abs(ends[0].alt - ends[2].alt) < 3 && ends[0].pitch == ends[1].pitch);
  }

  // The autopilot levels, then holds the speed with the brake.
  s = start(0, 400, 3000);
  s.bank = 9000; s.pitch = 3000; s.throttle = 300;
  const FlightEvent autopilot = { EVENT_AUTOPILOT, 0 };
  FlightControls c = NONE;
  c.events = &autopilot; c.event_count = 1;
  o = step(0, s, c);
  s = step(1, s, c);
  int levelled = 0;
  double other_side = 0;
  for (int i = 0; i < 20 * SECOND; i++) {
    o = step(0, o, NONE);
    s = step(1, s, NONE);
    other_side = fmin(other_side, degrees(s.bank));
    if (!levelled && !(s.auto_ & 0x20)) levelled = i + 1;
  }
  printf("autopilot: level from bank 49, nose 16 in %.1f s, past level by %.1f; %d kt after 20 s\n", levelled / (double)SECOND, -other_side, s.speed >> 3);
  holds("the autopilot levels", levelled && !s.bank && !s.pitch && other_side > -3);
  same("speed after 20 s of autopilot, kt", o.speed / 8.0, s.speed / 8.0, 2, 0);

  // From any attitude and speed it saves the plane about as well as the original's: whether it stays up, how soon it is level.
  int starts = 0, lost[2] = { 0 }, only = 0;
  double lower = 0, sum[2] = { 0 };
  for (int v = 130; v <= 600; v += 47) for (int p = -60; p <= 60; p += 15) for (int b = 0; b <= 180; b += 30) {
    double low[2], time[2];
    bool down[2];
    for (int m = 0; m < 2; m++) {
      FlightState a = start(0, v, 2500);
      a.pitch = (p * 32768 / 180) & 0xffff; a.bank = (b * 32768 / 180) & 0xffff; a.throttle = 400;
      flight_apply(&a, autopilot);
      low[m] = a.alt; time[m] = 30;
      for (int i = 0; i < 30 * SECOND && !a.ending; i++) {
        a = step(m, a, NONE);
        low[m] = fmin(low[m], a.alt);
        if (time[m] > 29.9 && !(a.auto_ & 0x20)) time[m] = i / (double)SECOND;
      }
      down[m] = a.ending != 0;
      lost[m] += down[m];
      sum[m] += time[m];
    }
    starts++;
    only += down[1] && !down[0];
    lower = fmax(lower, low[0] - low[1]);
  }
  printf("autopilot from %d attitudes at 2500 units: lost %d and %d (%d only ours), level after %.1f and %.1f s on average; ours at most %.0f units lower\n", starts, lost[0], lost[1], only, sum[0] / starts, sum[1] / starts, lower);
  holds("the autopilot saves whatever the original's saves", !only && lower < 800);

  // Loops on full throttle, only pulling, both planes: in, over the top, out. The original ends in the ground from
  // 10,000 feet (2520 units) and 400 kt on. And the picture turns evenly all the way, the vertical too.
  puts("loops on full throttle: in, over the top, out (units, kt; - into the ground); the most g; lowest");
  for (int plane = 0; plane < 2; plane++) for (int in = 1500; in <= 5500; in += in == 1500 ? 1020 : 1490) for (int v = 300; v <= 700; v += 200) {
    printf("  %s %4d, %d kt:", plane ? "F-29" : "F-22", in, v);
    int low = 0;
    for (int m = 0; m < 2; m++) {
      FlightState a = start(plane, v, in);
      a.throttle = 500; a.fuel = 8000;
      int top = in, fast = v, g = 0, over = 0;
      low = in;
      for (int i = 0; i < 20 * SECOND && !a.ending; i++) {
        const FlightState was = a;
        a = step(m, a, UP);
        if (a.alt > top) { top = a.alt; fast = a.speed / 8; }
        if (a.alt < low) low = a.alt;
        if ((int8_t)a.g > g) g = (int8_t)a.g;
        if (m) {
          const double turned = turned_by(&was, &a);
          if (turned > 3) { printf(" [%.2f degrees at once]", turned); holds("no jump in the picture", false); }
        }
        const bool back = fabs(signed16(a.bank)) > 16384;
        over |= back;
        if (over && !back && signed16(a.pitch) >= 0) break;
      }
      const bool round = over && fabs(signed16(a.bank)) <= 16384 && signed16(a.pitch) >= 0;
      if (m && v >= 500 && round) holds("a loop gives next to nothing for free: speed and height together, but for what the engine adds high up", energy(a.alt, a.speed / 8) < energy(in, v) * 1.25);
      if (m && v == 300) holds("300 kt is too slow for a loop: the plane hangs", fast < 150);
      if (m && (v >= 700 || (v >= 500 && in < 3000))) holds("a loop from 500 kt goes round, slow over the top, and gets speed back coming down", round && fast < v * 0.55 && a.speed / 8 > fast * 1.25);
      printf("  %s top %4d %3d", m ? "advanced" : "original", top, fast);
      if (a.ending) { printf(", out    -"); low = 0; }
      else if (!round) printf(", fell out of it");
      else printf(", out %4d %3d", a.alt, a.speed / 8);
      printf(" (%.1f g, %4d)", g / 10.0, low);
    }
    puts("");
    if (in >= 2500 && v >= 500) holds("a loop from 10,000 feet comes out well above the ground", low > 1400);
  }

  // Out of a dive: the nose is up and the plane still goes down for a while, longer when it is slow.
  puts("pulled out of a dive, nose 40 down: how long the nose is up and the plane still sinks, and how far; original, advanced");
  double sinks[2][3];
  for (int v = 0; v < 3; v++) {
    int deep[2] = { 0 };
    for (int m = 0; m < 2; m++) {
      FlightState a = start(0, 300 + 150 * v, 5000);
      a.pitch = 0x10000 - 7282; a.throttle = 300;
      for (int i = 0; i < SECOND; i++) a = step(m, a, NONE);
      int from = 0, i = 0;
      sinks[m][v] = 0;
      for (; i < 10 * SECOND; i++) {
        const FlightState was = a;
        a = step(m, a, signed16(a.pitch) < 1820 ? UP : NONE); // to 10 degrees up
        if (signed16(a.pitch) <= 0) continue;
        if (!from) from = was.alt;
        if (a.alt * 65536.0 + a.altFrac >= was.alt * 65536.0 + was.altFrac) break;
        sinks[m][v] += STEP / 100.0;
        deep[m] = from - a.alt;
      }
    }
    printf("  %d kt: %.2f s, %d units; %.2f s, %d units\n", 300 + 150 * v, sinks[0][v], deep[0], sinks[1][v], deep[1]);
  }
  holds("nose up and still sinking", sinks[1][0] > 0.4 && sinks[1][1] > 0.05 && sinks[1][0] > sinks[1][2]);

  // Rough air: small, smooth, about nothing on average, calmer high up, none on the ground; the flight never knows.
  s = start(0, 450, 800);
  double most[2] = { 0 }, mean = 0, jump = 0, was_bank = flight_bumps(&s, 0).bank;
  for (int high = 0; high < 2; high++) for (s.tick = 0; s.tick < 60000; s.tick++) {
    s.alt = high ? 9000 : 800;
    const Bumps b = flight_bumps(&s, 0);
    most[high] = fmax(most[high], fabs(b.bank));
    if (!high) { mean += b.bank / 60000; if (s.tick) jump = fmax(jump, fabs(b.bank - was_bank)); }
    was_bank = b.bank;
    if (fabs(b.pitch) > 0.4 || fabs(b.heading) > 0.2) { holds("the nose is hardly shaken", false); break; }
  }
  printf("rough air, 10 minutes: bank up to %.2f degrees low down, %.2f high up; mean %.3f; at most %.3f in 1/100 s\n", most[0], most[1], mean, jump);
  holds("rough air is mild and smooth", most[0] > 0.6 && most[0] < 1.8 && most[1] < 0.7 && fabs(mean) < 0.05 && jump < 0.12);
  s.alt = 20;
  holds("none on the ground", flight_bumps(&s, 1).bank == 0);
  s = start(0, 400, 800);
  s.throttle = 300;
  flight_apply(&s, autopilot);
  for (int i = 0; i < 4 * SECOND; i++) s = step(1, s, NONE);
  double steady = 0;
  for (int i = 0; i < 1000; i++) { s.tick++; steady = fmax(steady, fabs(flight_bumps(&s, 1).bank)); }
  holds("the autopilot flies smoothly", steady < 0.02);

  // God mode: the gear up, crooked and nose first, but on the runway: it stays down and stops, in either model.
  for (int m = 0; m < 2; m++) {
    FlightState a = flight_start(&tables, true, 2, -1);
    a.alt = 60; a.speed = 1500; a.pitch = 0x10000 - 2600; a.bank = 1500; a.auto_ = 1; a.modes = 2; a.throttle = 0; a.devices = 0;
    int down = 0;
    for (int i = 0; i < 20 * SECOND; i++) {
      const FlightState was = a;
      a = step(m, a, NONE);
      assist_flight(&a, &was);
      if (a.alt == 20) down = 1;
      if (down) holds("god mode: down is down", a.alt == 20 && !a.ending);
    }
    holds("god mode: it stops", down && !a.speed);
  }

  // Take-off, and a landing braked to a stop: the original's rules.
  const FlightEvent go[] = { { EVENT_BRAKE, 0 }, { EVENT_FULL, 0 } };
  s = flight_start(&tables, true, 2, -1);
  c.events = go; c.event_count = 2;
  s = step(1, s, c);
  for (int i = 0; i < 1500 && s.speed < 2200; i++) s = step(1, s, NONE);
  for (int i = 0; i < SECOND; i++) s = step(1, s, UP);
  for (int i = 0; i < 3 * SECOND; i++) s = step(1, s, NONE);
  holds("it takes off", !s.ending && s.alt > 200);
  s = flight_start(&tables, true, 2, -1);
  s.alt = 60; s.speed = 1500; s.pitch = 0x10000 - 700; s.auto_ = 1; s.modes = 0;
  for (int i = 0; i < 10 * SECOND && s.alt > 20; i++) s = step(1, s, NONE);
  holds("it lands", s.alt == 20 && !s.ending);
  c.event_count = 1;
  s = step(1, s, c);
  for (int i = 0; i < 20 * SECOND; i++) s = step(1, s, NONE);
  holds("it stops", s.alt == 20 && !s.speed && !s.ending);
  s = start(0, 400, 200);
  s.pitch = 0x10000 - 5000;
  for (int i = 0; i < 10 * SECOND && !s.ending; i++) s = step(1, s, NONE);
  holds("the ground ends it", s.ending == 7);
  return failures != 0;
}
