// What src/flight/core.test.js checks about whole flights. Needs the player's game files; without
// them it passes and says so. The arithmetic itself is compared by native/tools/flight.js.
//   test_flight <project folder>
#include <string.h>

#include "check.h"
#include "files.h"
#include "flight.h"

static FlightTables tables;

static FlightState run(FlightState s, int frames, FlightControls c) {
  for (int i = 0; i < frames && !s.ending; i++) s = flight_advance(&tables, &s, &c, 2, 0);
  return s;
}
static FlightState press(FlightState s, const FlightEvent *events, int n) {
  const FlightControls c = { .events = events, .event_count = n };
  return flight_advance(&tables, &s, &c, 2, 0);
}
static FlightState on_runway(void) {
  FlightState s = flight_start(&tables, true, 2, -1);
  s.auto_ = 1;
  s.speed = 1200;
  return s;
}

int main(int argc, char **argv) {
  static Game game;
  static Notes notes;
  char error[700];
  if (argc != 2 || !files_open_game(argv[1], &game, &notes, error, sizeof error)) { puts("skipped: no game files"); return 0; }
  flight_load_tables(&tables, game.exe);
  const FlightControls none = { 0 }, up = { .up = true }, down = { .down = true };

  // The original's joystick (56AF), by hand: 200h a frame of 2 ticks, 7/64 of it all the way; half-way there in the first frame.
  {
    FlightControls stick = { .joystick = true, .joy_roll = 1, .joy_pitch = 1 };
    const FlightState start = flight_start(&tables, false, 2, -1);
    FlightState a = flight_advance(&tables, &start, &stick, 2, 0);
    CHECK_INT((int16_t)a.rollCmd, -28);
    CHECK_INT((int16_t)a.pitchCmd, 28 * 32768 / 512);
    for (int i = 0; i < 12; i++) a = flight_advance(&tables, &a, &stick, 2, 0);
    CHECK_INT((int16_t)a.rollCmd >= -56 && (int16_t)a.rollCmd <= -55, 1); // the halves are rounded down
    stick.joy_roll = stick.joy_pitch = 0.1; // the dead seventh: the arrows count
    stick.left = true;
    for (int i = 0; i < 40; i++) a = flight_advance(&tables, &a, &stick, 2, 0);
    CHECK_INT((int16_t)a.pitchCmd, 0);
    CHECK_INT((int16_t)a.rollCmd, 512 * 0x1300 >> 16);
    FlightState keys = start, both = start; // in the middle it changes nothing
    const FlightControls left = { .left = true }, with = { .left = true, .joystick = true };
    for (int i = 0; i < 100; i++) keys = flight_advance(&tables, &keys, &left, 2, 0), both = flight_advance(&tables, &both, &with, 2, 0);
    CHECK_INT(memcmp(&keys, &both, sizeof keys), 0);
  }

  // Resting on the runway does not end the mission.
  FlightState s = run(flight_start(&tables, true, 2, -1), 1500, none);
  CHECK_INT(s.ending, 0);
  CHECK_INT(s.speed, 0);
  s = run(run(s, 200, up), 200, down);
  CHECK_INT(s.reason, REASON_NONE);
  CHECK_INT(s.alt, 20);

  // Takes off.
  const FlightEvent brake_full[] = { { EVENT_FLAPS, 0 }, { EVENT_BRAKE, 0 }, { EVENT_FULL, 0 } };
  s = press(flight_start(&tables, true, 2, -1), brake_full, 3);
  for (int i = 0; i < 1500 && s.speed < 2200; i++) s = flight_advance(&tables, &s, &none, 2, 0);
  s = run(s, 60, down);
  const FlightEvent clean[] = { { EVENT_GEAR, 0 }, { EVENT_FLAPS, 0 } };
  s = run(press(s, clean, 2), 250, none);
  CHECK_INT(s.reason, REASON_NONE);
  CHECK_INT(s.alt > 100, 1);

  // Pulling up on the ground never crashes: too much pitch only matters when coming down. Held from a
  // standstill the nose holds the plane at about 560 (70 kt), as in the original (2026-12-29).
  for (int theatre = 0; theatre < 4; theatre++) for (int from = 0; from <= 2000; from += 1000) {
    s = press(flight_start(&tables, true, theatre, -1), brake_full, 3);
    for (int i = 0; i < 500 && !s.ending && s.alt < 200; i++) s = flight_advance(&tables, &s, s.speed >= from ? &down : &none, 2, 0);
    CHECK_INT(s.reason, REASON_NONE);
    if (!from) CHECK_INT(s.speed > 540 && s.speed < 590, 1);
    if (from == 2000) CHECK_INT(s.alt >= 200, 1);
  }
  s = on_runway(); // on the wheels and nose high while slowing down
  s.auto_ |= 0x10;
  s.speed = 300; s.alt = 20; s.pitch = 0x10000 - 900;
  CHECK_INT(flight_advance(&tables, &s, &none, 2, 0).reason, REASON_NONE);

  // The base a theatre begins with, as X.EXE's start has it.
  CHECK_INT(flight_start(&tables, true, 0, -1).x, tables.runways[0][1].x);
  for (int theatre = 1; theatre < 4; theatre++) CHECK_INT(flight_start(&tables, true, theatre, -1).x, tables.runways[theatre][0].x);

  // A good landing, braked to a stop.
  s = flight_start(&tables, true, 2, -1);
  s.alt = 60; s.speed = 1500; s.autoSpeed = 1500; s.pitch = 0x10000 - 700; s.auto_ = 1;
  for (int i = 0; i < 500 && s.alt > 20; i++) s = flight_advance(&tables, &s, &none, 2, 0);
  CHECK_INT(s.alt, 20);
  CHECK_INT(s.reason, REASON_NONE);
  const FlightEvent brake = { EVENT_BRAKE, 0 };
  s = run(press(s, &brake, 1), 1000, none);
  CHECK_INT(s.reason, REASON_NONE);
  CHECK_INT(s.speed, 0);

  // Each way of ending on the ground.
  FlightState cases[5] = { on_runway(), on_runway(), on_runway(), on_runway(), on_runway() };
  cases[0].x = 0; cases[0].xExt = 0;
  cases[1].bank = 2000;
  cases[2].speed = 30;
  cases[3].devices = 2;
  cases[4].modes = 2; cases[4].throttle = 400;
  const int reasons[5] = { REASON_RUNWAY, REASON_BANK, REASON_SLOW, REASON_GEAR, REASON_BRAKE };
  for (int i = 0; i < 5; i++) {
    const FlightState end = flight_advance(&tables, &cases[i], &none, 2, 0);
    CHECK_INT(end.reason, reasons[i]);
    CHECK_INT(end.ending, i == 4 ? 15 : 7);
    const FlightEvent full = { EVENT_FULL, 0 };
    const FlightState after = press(end, &full, 1);
    CHECK_INT(memcmp(&after, &end, sizeof end), 0); // nothing moves after the end
  }
  s = on_runway();
  s.alt = 24; s.pitch = 0x10000 - 2200;
  CHECK_INT(run(s, 100, none).reason, REASON_PITCH);

  // Gear cannot be raised on the ground; flaps can.
  const FlightEvent both[] = { { EVENT_GEAR, 0 }, { EVENT_FLAPS, 0 } };
  CHECK_INT(press(flight_start(&tables, true, 2, -1), both, 2).devices, 0x0202);

  const FlightState air = flight_start(&tables, false, 2, -1);
  // The F-29 has less drag at speed and a stronger brake; nothing else differs.
  const FlightEvent full[] = { { EVENT_FULL, 0 } };
  FlightState planes[2] = { air, air };
  planes[PLANE_F29].plane = PLANE_F29;
  for (int i = 0; i < 2; i++) planes[i] = run(press(planes[i], full, 1), 3000, none);
  CHECK_INT(planes[PLANE_F29].speed > planes[PLANE_F22].speed && planes[PLANE_F29].plane == PLANE_F29, 1);
  for (int i = 0; i < 2; i++) {
    planes[i] = air;
    planes[i].plane = i;
    planes[i].speed = 800; // the drag is all but the same here
    planes[i].modes |= 2;
    planes[i] = run(planes[i], 60, none);
  }
  CHECK_INT(planes[PLANE_F29].speed < planes[PLANE_F22].speed, 1);

  const Pose a = flight_pose(&air);
  CHECK_INT((long long)a.x, 0);
  CHECK_INT((long long)a.z, -2533);
  CHECK_INT((long long)a.altitude, 3000);
  CHECK_INT((long long)a.heading, 180);
  CHECK_INT((long long)a.speed, 400);

  // Blackout: two seconds of 5 g to the full, and two back; negative g reddens. Nothing in between.
  Blackout b = { 0 };
  int add[3];
  flight_blackout(&b, 49, 50);
  flight_blackout(&b, -23, 50);
  CHECK_INT(b.way == 0 && b.depth == 0, 1);
  flight_blackout(&b, 50, 60);
  flight_tint(&b, add);
  CHECK_INT(add[0] == -120 && add[1] == -120 && add[2] == -120, 1);
  flight_blackout(&b, 90, 100);
  CHECK_INT(b.way == -100 && b.depth == 100, 1);
  flight_blackout(&b, 10, 99);
  CHECK_INT(b.way == -1 && b.depth == 1, 1);
  flight_blackout(&b, 10, 5);
  CHECK_INT(b.way == 0 && b.depth == 0, 1);
  flight_blackout(&b, -24, 200);
  flight_tint(&b, add);
  CHECK_INT(add[0] == 200 && add[1] == -200 && add[2] == -200, 1);
  return failures != 0;
}
