// Runs the C flight model on frames given by native/tools/flight.js, so that it can be compared
// with the JavaScript. Reads from standard input:
//   r <n> then n lines of a recording (40 numbers)    replay as emulator/check-flight.js does
//   x <seed> <frames> <turnRate> <runway> <theatre>    a flight with random keys
// and writes every resulting state.
#include <stdlib.h>
#include <string.h>

#include "flight.h"

enum { COLUMNS = 40 };
// The recordings' columns.
typedef struct {
  int speed, speedFrac, bank, pitch, heading, g, alt, altFrac, xLo, x, zLo, z, xExt, rollCmd, pitchCmd, throttle, fuelLo, fuel, ceiling,
    dt, frame, tick, devices, modes, auto_, rollTarget, pitchTarget, rollSlew, pitchSlew, shift, engine, options, autoSpeed, pilot,
    state, ending, flags, keys, zExt, unused;
} Recorded;
_Static_assert(sizeof(Recorded) == COLUMNS * sizeof(int), "one int a column");

static void print_state(const FlightState *s) {
#define PRINT(name) printf("%d ", s->name);
  FLIGHT_FIELDS(PRINT)
#undef PRINT
  putchar('\n');
}

static FlightState from_recorded(const Recorded *r) {
  return (FlightState){
    .speed = r->speed, .speedFrac = r->speedFrac, .bank = r->bank, .pitch = r->pitch, .heading = r->heading, .g = r->g, .alt = r->alt,
    .altFrac = r->altFrac, .xLo = r->xLo, .x = r->x, .zLo = r->zLo, .z = r->z, .xExt = r->xExt, .zExt = r->zExt, .rollCmd = r->rollCmd,
    .pitchCmd = r->pitchCmd, .throttle = r->throttle, .fuelLo = r->fuelLo, .fuel = r->fuel, .ceiling = r->ceiling, .tick = r->tick,
    .devices = r->devices, .modes = r->modes, .auto_ = r->auto_, .rollTarget = r->rollTarget, .pitchTarget = r->pitchTarget,
    .rollSlew = r->rollSlew, .pitchSlew = r->pitchSlew, .engine = r->engine, .options = r->options, .autoSpeed = r->autoSpeed,
    .pilot = r->pilot, .state = r->state, .ending = r->ending, .flags = r->flags };
}

// Throttle keys move it by 5 or 20 between flight steps.
static bool keyed(int got, int want) { const int d = abs(got - want); return d == 5 || d == 10 || d == 20 || d == 40; }

// Key events take effect just before or just after the flight step of their frame.
static void events(FlightState *s, void *context) {
  const Recorded *n = context;
  s->devices ^= (n->devices ^ s->devices) & 0x0202;
  s->auto_ |= n->auto_ & 0x22; s->autoSpeed = n->autoSpeed; s->pilot = n->pilot;
  if (!(n->pilot & 2)) s->modes = (s->modes & ~2) | (n->modes & 2);
  if (keyed(n->throttle, s->throttle)) s->throttle = n->throttle;
}

// p: state and keys after the previous frame. n: supplies what is input only.
static FlightState replay_step(const FlightTables *t, const FlightState *p, int keys, int shift, const Recorded *n, bool early) {
  // The game reads the keys early in the frame: what was held at the end of the previous one,
  // unless a key changed in between, which its stored target shows.
  const FlightInput got = flight_input(p, n->dt << 8, keys, shift & 4);
  const bool changed = got.roll_target != n->rollTarget || got.pitch_target != n->pitchTarget;
  const FlightFrame frame = { n->dt, changed ? n->keys : keys, (changed ? n->shift : shift) & 4, 0,
    early ? events : NULL, early ? NULL : events, (void *)n, false, 0, 0 };
  return flight_step(t, p, &frame);
}

static int wrong(const FlightState *s, const Recorded *n) {
  const int got[] = { s->rollCmd, s->pitchCmd, s->pitchSlew, s->g, s->pitch, s->bank, s->heading, s->speed, s->speedFrac, s->ceiling,
    s->alt, s->altFrac, s->x, s->xLo, s->xExt, s->z, s->zLo, s->zExt, s->throttle, s->fuel, s->fuelLo, s->flags & 8, s->devices };
  const int want[] = { n->rollCmd, n->pitchCmd, n->pitchSlew, n->g, n->pitch, n->bank, n->heading, n->speed, n->speedFrac, n->ceiling,
    n->alt, n->altFrac, n->x, n->xLo, n->xExt, n->z, n->zLo, n->zExt, n->throttle, n->fuel, n->fuelLo, n->flags & 8, n->devices };
  int count = 0;
  for (size_t i = 0; i < sizeof got / sizeof got[0]; i++) count += got[i] != want[i];
  return count;
}

static void replay(const FlightTables *t, const Recorded *f, int count) {
  FlightState free_run = from_recorded(&f[0]);
  int steps = 0, bad = 0;
  for (int i = 1; i < count && ((f[i].frame - f[i - 1].frame) & 255) == f[i].dt && f[i].ending == 0; i++) {
    FlightState p = from_recorded(&f[i - 1]);
    p.engine = f[i].engine; p.state = f[i].state;
    const int keys = f[i - 1].keys, shift = f[i - 1].shift;
    const FlightState late = replay_step(t, &p, keys, shift, &f[i], false), before = replay_step(t, &p, keys, shift, &f[i], true);
    const bool early = wrong(&late, &f[i]) > 0 && wrong(&before, &f[i]) < wrong(&late, &f[i]);
    const FlightState one = early ? before : late;
    free_run.options = f[i - 1].options; free_run.engine = f[i].engine; free_run.state = f[i].state;
    free_run = replay_step(t, &free_run, keys, shift, &f[i], early);
    print_state(&one);
    print_state(&free_run);
    bad += (wrong(&one, &f[i]) != 0) + (wrong(&free_run, &f[i]) != 0);
    steps++;
  }
  printf("run %d steps %d differ %d\n", count, steps, bad);
}

static uint32_t seed;
static int roll_dice(int n) { seed = seed * 1103515245u + 12345u; return (int)((seed >> 16) % (uint32_t)n); }

// The same sequence as native/tools/flight.js: keys held for a while, now and then a switch.
static void random_flight(const FlightTables *t, int frames, int turn_rate, int runway, int theatre) {
  FlightState s = flight_start(t, runway != 0, theatre, -1);
  FlightControls c = { 0 };
  int ticks = 2, restarts = 0;
  for (int i = 0; i < frames; i++) {
    if (roll_dice(40) == 0) {
      const int k = roll_dice(32);
      c.left = k & 1; c.right = (k & 2) != 0; c.up = (k & 4) != 0; c.down = (k & 8) != 0; c.shift = (k & 16) != 0;
    }
    if (roll_dice(100) == 0) ticks = 1 + roll_dice(6);
    FlightEvent e = { 0 };
    c.events = &e;
    c.event_count = 0;
    if (roll_dice(60) == 0) {
      static const int throttle[] = { 5, 20, -5, -20 };
      const int k = roll_dice(10);
      e = k < 4 ? (FlightEvent){ EVENT_THROTTLE, throttle[k] } : (FlightEvent){ (EventKind)(k - 3), 0 };
      c.event_count = 1;
    }
    s = flight_advance(t, &s, &c, ticks, turn_rate);
    print_state(&s);
    if (s.ending) s = flight_start(t, restarts++ % 2 == 0, theatre, -1);
  }
  const Pose p = flight_pose(&s);
  printf("pose %.17g %.17g %.17g %.17g %.17g %.17g\n", p.x, p.z, p.altitude, p.heading, p.pitch, p.bank);
}

int main(int argc, char **argv) {
  if (argc != 2) { fputs("openretal_flight <X.EXE>\n", stderr); return 1; }
  Bytes exe;
  static FlightTables tables;
  if (!ort_read_file(argv[1], 16 << 20, &exe)) { fputs("cannot read X.EXE\n", stderr); return 1; }
  flight_load_tables(&tables, exe);
  char what[4];
  while (scanf("%3s", what) == 1) {
    if (what[0] == 'r') {
      int n;
      if (scanf("%d", &n) != 1 || n < 1 || n > 1000000) return 1;
      Recorded *f = ort_alloc((size_t)n * sizeof *f);
      for (int i = 0; i < n; i++) {
        int *column = (int *)&f[i];
        for (int k = 0; k < COLUMNS - 1; k++) if (scanf("%d", &column[k]) != 1) return 1;
      }
      replay(&tables, f, n);
      free(f);
    } else {
      int from, frames, turn_rate, runway, theatre;
      if (scanf("%d %d %d %d %d", &from, &frames, &turn_rate, &runway, &theatre) != 5 || theatre < 0 || theatre > 3) return 1;
      seed = (uint32_t)from;
      random_flight(&tables, frames, turn_rate, runway, theatre);
    }
  }
  return 0;
}
