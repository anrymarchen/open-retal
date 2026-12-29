// The objects to draw this frame: visible() of src/classic/world.js, for both pictures.
#ifndef ORT_VISIBLE_H
#define ORT_VISIBLE_H
#include "picture.h"

typedef struct { double pos[3]; int colour; bool big; } Dot;

typedef struct { double pos[3], depth; Sprite sprite; } Burst;

typedef struct {
  Mesh mesh;       // face colour numbers in place of colours: r = the number, g = 1 for a wreck
  Dot *dots;
  int dot_count;
  double (*puffs)[4]; // the clouds drawn: x, height (down), north, and a number of their own
  int puff_count;
  Burst *bursts;   // the explosions, farthest first
  int burst_count;
} Visible;

// What only the enhanced looks ask for: the plane's and the pilot's own shadows (own_shadows),
// thrown by shapes in the air where the look has a sun low enough (sun_fall: east, north).
typedef struct { bool own_shadows, throws; double sun_fall[2]; } VisibleLook;

void visible_build(Visible *out, const ClassicData *data, const Scene *scene, const VisibleLook *look);
void visible_free(Visible *v);

// Camera matrix: rows are the view's right, up and forward in (east, up, north).
void view_basis(const Body *s, double m[3][3]);
// Game position of a file position, taking the copy nearest to the eye (the map wraps at 65536).
double view_nearest(double v, double at);

#endif
