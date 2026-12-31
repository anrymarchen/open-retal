// The "Advanced" flight model (docs/flight.md, "The advanced model"): ours, optional. The original's numbers, reached
// the way a plane in the air reaches them. It reads and writes the same FlightState, so that all else goes on as it is;
// what it needs besides (rates, fractions, the path) is in FlightState.air, where all zeros mean "settled".
#ifndef ORT_FLIGHT_ADVANCED_H
#define ORT_FLIGHT_ADVANCED_H
#include "flight.h"

// The blackout of this model, in place of flight_blackout: a trained pilot in a suit. It gets half dark soon, stays about
// there for long, and goes black only when the pull goes on.
void flight_strain(Blackout *b, int g, int counts);

// As flight_advance, and in its place. In the air it goes by single ticks (1/100 s) whatever `ticks` is; on the ground
// it is still the original's step.
FlightState flight_advance_advanced(const FlightTables *tables, const FlightState *state, const FlightControls *controls, int ticks, int turn_rate);

// Where the nose and the top of the plane point: east, up, north.
void flight_axes(const FlightState *s, double nose[3], double top[3]);
// What the plane can do: what a full pull adds, in weights, and how fast it rolls, in degrees a second (both without Ctrl).
typedef struct { double pull, roll; } FlightReach;
FlightReach flight_reach(int plane);

// Rough air: how much the plane is shaken at this moment, in degrees (bank to the right, nose up, heading to the
// right). For the picture only: course, aim, autopilot and landing never know of it. The same moment, the same shake.
typedef struct { double bank, pitch, heading; } Bumps;
// cloud: 0 far from any, 1 in one.
Bumps flight_bumps(const FlightState *s, double cloud);

#endif
