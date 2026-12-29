// What the graphics card draws: port of src/highres/scene.js and of the parts of looks.js, wall.js
// and soft.js that are worked out in the program. No SDL, no GPU.
#ifndef ORT_HIGHRES_H
#define ORT_HIGHRES_H
#include "../picture.h"
#include "../visible.h"

// A vertex: x, y, z (GL axes: x east, y up, z south), r, g, b, depth bias, a shift on the screen
// in original pixels (right, down), which widens lines and dots, and 1 for a wreck.
enum { STRIDE = 10 };
typedef struct { float *v; size_t n, cap; } Stream; // n counts numbers

typedef struct { int first, count; } Range; // vertices

typedef struct {
  bool unlimited, looks; // looks: an enhanced look is drawn
  double clutter_reach;  // the looks draw the ground dots further out; 0 otherwise
  double line_pixel;     // a device pixel in original pixels, or 0 for the original's fixed width
  int rows;              // of the original picture: 112, or 200 after ejecting
} SceneOptions;

// The view: eye in (east, up, north), rows right, up and forward.
typedef struct { double eye[3], right[3], up[3], forward[3]; } View;

typedef struct {
  View view;
  Range clutter, flat, solid, casters, air_casters, ground_casters, bursts, shadows, clouds;
  double (*puffs)[4]; // the clouds, for soft ones; free with scene_free
  int puff_count;
} Built;

View view_of(const Body *eye);
// Fills the stream. Returns the ranges to draw, in order.
void scene_build(Built *out, const ClassicData *data, const Scene *scene, const SceneOptions *options,
  const VisibleLook *look, Stream *stream);
void scene_free(Built *built);

// Clip coordinates from view coordinates: x = ax X + bx Z, y = ay Y + by Z, w = Z.
typedef struct { double ax, bx, ay, by, near_plane; } Projection;
Projection projection_of(int rows);

// How solid the war zone's wall is from a plane at (x, z): 0 inside the zone.
double wall_shade(double x, double z);
// The direction to the sun as (east, up, north), from bearing and height in degrees.
void sun_direction(const double sun[2], double out[3]);
// [from, to, square] of what fades with distance. reach: the original's range, or 0 for unlimited.
typedef struct { float clutter[3], flat[3], objects[3], none[3]; } Fades;
Fades fades_of(double reach);
void cloud_fade(double reach, double size, float out[3]);

// ---- soft clouds -----------------------------------------------------------
enum { OUTLINE_SIZE = 256, SHEET_FLOATS = 36 };
// The outline of the cloud's model seen from above, blurred: white inside (RGBA). half: the
// sheet's half sizes.
void cloud_outline(const MeshModel *model, uint8_t *rgba, double half[2]);
// Two triangles for each cloud at its place: x, y, z, u, v, seed. count * SHEET_FLOATS numbers.
void cloud_sheets(const double (*places)[4], int count, const double half[2], float *out);

#endif
