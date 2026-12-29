// The mission hint: the targets left and their sector, in one line for the top of the picture.
#ifndef ORT_HINT_H
#define ORT_HINT_H
#include "combat/combat.h"

// false when nothing is left to destroy. x, z: the plane, for the nearest of several.
bool mission_hint(const Combat *c, const CombatState *s, const Goal *goals, int goal_count, double x, double z, char *out, size_t room);
const char *hint_name(int code, bool many); // NULL for a type no mission asks for
#endif
