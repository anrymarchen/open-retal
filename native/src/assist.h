// Aids for testing (owner, 2026-12-29), not in the original and off unless asked for. They act on
// the flight and the fight from outside, after a step, so that the rules stay as they are.
#ifndef ORT_ASSIST_H
#define ORT_ASSIST_H
#include "combat/combat.h"

// God mode, after a flight step: what would have ended the flight puts the plane back in the air,
// level, where it was before the step. On a runway any landing is a good one, however crooked or fast, the gear up or down
// (owner, 2026-12-31).
void assist_flight(FlightState *now, const FlightState *before);
// After a fight step. god: nothing damages the plane. ammo: every weapon, the cannon, chaff and
// flares stay full.
void assist_fight(CombatState *s, bool god, bool ammo);
#endif
