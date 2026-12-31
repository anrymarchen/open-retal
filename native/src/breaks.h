// The shapes of broken planes, made from the player's own models as they load (ours; docs/combat.md, "Planes that break").
// No game data here: everything is cut from the two enemy aircraft of the unit library.
#ifndef ORT_BREAKS_H
#define ORT_BREAKS_H
#include "mesh.h"

enum { BROKEN_BODIES = 16, BREAK_WINGS = 2, BREAK_BIG = 4, BREAK_PARTS = 90 };
// Parts 0 to 3 are the left and right wing's outer pieces and the left and right half of the tail, in the order of the LOST_
// bits; the rest are the body's plates, one face each. Each part lies flat, its thin way up and down.
typedef struct {
  MeshModel body[BROKEN_BODIES]; // the plane without what the LOST_ bits say, with chopped stumps
  MeshModel part[BREAK_PARTS];
  double centre[BREAK_PARTS][3]; // where each was on the plane
  double lies[BREAK_PARTS][3][3]; // rows: the part's right, down and nose, on the plane
  double size[BREAK_PARTS];      // half its length
  int parts;                     // 0: the model is not one we know how to cut
} Breaks;

void breaks_make(Breaks *out, const MeshModel *plane);
// Of a plane that only ever breaks on the ground: all its faces, the four largest first, and no broken bodies.
void breaks_plates(Breaks *out, const MeshModel *plane);

// The same flat patch in white, as foam on water.
MeshModel breaks_foam(const MeshModel *patch);

#endif
