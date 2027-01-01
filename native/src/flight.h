// The original's flight arithmetic (docs/flight.md): port of src/flight/core.js, which is checked
// against recordings of the running game. No files, timers or randomness. State values are the
// game's raw units. Lookup tables come from the player's own X.EXE.
#ifndef ORT_FLIGHT_H
#define ORT_FLIGHT_H
#include "util.h"

typedef struct {
  int16_t sine[1280];
  uint8_t limit[80]; // 8 rows x 10, max g in tenths
  uint8_t ref[72];   // 9 rows x 8, stall reference speed
  uint8_t ceil[72];  // 9 rows x 8, speed ceiling
  struct { uint16_t x, z; } runways[4][5];
} FlightTables;

typedef enum { REASON_NONE, REASON_RUNWAY, REASON_BANK, REASON_PITCH, REASON_SLOW, REASON_GEAR, REASON_BRAKE, REASON_OVERSPEED,
  REASON_OBJECT, REASON_NUKED } FlightReason; // the last two: combat_hurt, not the flight step

// Every field is a whole number; the names are the JavaScript's.
#define FLIGHT_FIELDS(X) \
  X(theatre) X(speed) X(speedFrac) X(bank) X(pitch) X(heading) X(g) X(alt) X(altFrac) X(x) X(xLo) X(xExt) X(z) X(zLo) X(zExt) \
  X(rollCmd) X(pitchCmd) X(rollTarget) X(pitchTarget) X(rollSlew) X(pitchSlew) X(throttle) X(fuel) X(fuelLo) X(ceiling) \
  X(devices) X(modes) X(auto_) X(pilot) X(autoSpeed) X(options) X(engine) X(state) X(flags) X(tick) X(turnCarry) X(groundBank) \
  X(ending) X(reason)
// Of the advanced model only (flight_advanced.c); all zeros: settled, the path along the nose. No padding: states are compared whole.
typedef struct {
  float roll, pull;                           // rate, 16-bit angle a tick; the stick's pull, 1 a full arrow
  float lead, side;                           // how far the nose is above and beside the way of the plane, radians
  float bank_rest, pitch_rest, heading_rest;  // fractions of the angles
  float path[3];                              // the plane's last movement in map units a tick: east, up, north; to look at only
  float calm;                                 // 1 while the autopilot flies, on its way there and back between
  int32_t lost;                               // LOST_ bits: what has broken off. Never of the player's plane
} FlightAir;
enum { LOST_LEFT = 1, LOST_RIGHT = 2, LOST_TAIL_LEFT = 4, LOST_TAIL_RIGHT = 8, LOST_ALL = 16 }; // the wings, then the halves of the tail
typedef struct {
#define FIELD(name) int32_t name;
  FLIGHT_FIELDS(FIELD)
#undef FIELD
  int stick_roll, stick_pitch; // where the joystick was the frame before, in the original's steps
  int plane; // PLANE_F22 or PLANE_F29, not in the JavaScript; the enemy's only in the advanced model
  FlightAir air;
} FlightState;
enum { PLANE_F22, PLANE_F29, PLANE_MIG, PLANE_BOMBER, PLANES }; // the player's two in the order of the menu, then the enemy's

enum { KEY_RIGHT = 4, KEY_LEFT = 16, KEY_UP = 128, KEY_DOWN = 32768 }; // arrows; down pulls up
enum { STICK_FULL = 0x1800 }; // the original's count from the middle to the end of the way
enum { FUEL_START = 8340, FUEL_FULL = 8192 };

// Key events: a number of throttle units to add (EVENT_THROTTLE), or a switch.
typedef enum { EVENT_THROTTLE, EVENT_GEAR, EVENT_FLAPS, EVENT_BRAKE, EVENT_FULL, EVENT_LEVEL, EVENT_AUTOPILOT } EventKind;
typedef struct { EventKind kind; int amount; } FlightEvent;

void flight_load_tables(FlightTables *tables, Bytes exe); // fails through ort_fail

typedef struct { int roll_target, roll_slew, roll_cmd, pitch_target, pitch_slew, pitch_cmd; } FlightInput;
FlightInput flight_input(const FlightState *s, int dt88, int keys, int shift);

typedef void (*FlightHook)(FlightState *s, void *context);
typedef struct {
  int dt, keys, shift;
  int turn_rate; // 0: as the original, bank turns once a frame; else that many reference frames a second
  FlightHook before, after; // key events on either side of the step
  void *context;
  bool joystick;
  int stick_roll, stick_pitch; // -STICK_FULL to STICK_FULL: left is +, pulled back is +
} FlightFrame;
// One frame of the flight step. p: the state after the previous frame (not changed).
FlightState flight_step(const FlightTables *tables, const FlightState *p, const FlightFrame *frame);

// Parts of the step that the advanced model shares: the load factor the plane goes for (cosine of the bank in Q15,
// pitchCmd, the table's limit), and after a step what the ground says: landed, crashed, or in the air.
int flight_g_target(int cosine, int cmd, int limit);
void flight_touch(const FlightTables *tables, FlightState *s);

void flight_apply(FlightState *s, FlightEvent event);
// 'air': as the quick mission starts. 'runway': stopped, gear down and flaps up, on a theatre's first runway.
FlightState flight_start(const FlightTables *tables, bool runway, int theatre, int base); // base -1: the theatre's own; the plane is the F-22 until set
// The original's flight takes the arrows: held or not. The advanced one can take a stick instead (stick is set): how far
// it is moved, -1 to 1, roll to the right and pitch pulled back (nose up); 1 is what a held arrow gives.
typedef struct { bool left, right, up, down, shift; const FlightEvent *events; int event_count; bool stick; double roll, pitch;
  bool joystick; double joy_roll, joy_pitch; } FlightControls; // joystick: for the original's flight, which has a way of its own for one
// One frame of `ticks` hundredths of a second (at most 25, as the original).
FlightState flight_advance(const FlightTables *tables, const FlightState *state, const FlightControls *controls, int ticks, int turn_rate);

// A state in the units the picture takes: map units, degrees, knots. Bank is positive to the right.
typedef struct {
  int theatre;
  double x, z, altitude, heading, pitch, bank, speed, g, throttle, fuel;
  int fuel_left;
  bool stall, brakes, autopilot;
  uint8_t gear, flaps; // 0 up, 2 down, 6 strained, 7 broken
} Pose;
Pose flight_pose(const FlightState *s);

// High g darkens the picture, negative g reddens it (docs/flight.md, "Blackout"). Only the picture: both flight models,
// and nothing in the flight knows of it. All zeros: none.
typedef struct { int way, depth; double part; } Blackout; // way: -100 dark .. 100 red; depth: 0..100; part: of the next count
void flight_blackout(Blackout *b, int g, int counts); // g in tenths; the original counts every second tick
void flight_tint(const Blackout *b, int add[3]);      // what it adds to red, green and blue (0..255 each, cut off there)

#endif
