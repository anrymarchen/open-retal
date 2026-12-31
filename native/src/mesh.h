// Turns placed objects into vertex lists (port of tools/trial/mesh.js; the parts only the
// enhanced renderers use, the lists of shadows not thrown and the viewpoints, are left to later).
// Game axes: x east, y DOWN, z north. Mesh axes: (x, -y, -z).
// A vertex is 7 numbers: x, y, z, r, g, b, bias (depth bias in world units, + = farther).
#ifndef ORT_MESH_H
#define ORT_MESH_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

enum { GEAR_STEPS = 8 }; // our own movement of the landing gear, for the plane seen from outside
typedef struct { int n; const uint16_t *v; int c; } MeshFace;
typedef struct { const double (*verts)[3]; int nv; const MeshFace *faces; int nf;
  int gear; // faces of the landing gear behind the nf others
  int loose; // the faces from here on stand free of the others and keep their true depth; 0: none
} MeshModel;
// flags, for the enhanced pictures: throws no shadow; only throws one, unseen; is in the air.
enum { MESH_NO_SHADOW = 1, MESH_SHADOW_ONLY = 2, MESH_AIRBORNE = 4 };
// no_base: leave out the faces that lie flat at the model's foot.
// gone: how much of it has faded away, 0 to 1 (not of a wreck).
typedef struct { const MeshModel *model; double pos[3]; int wreck, flags; bool no_base; double gone; } MeshRecord;
// Where in solid and lines the flagged objects lie: [from, to).
typedef struct { int flags; size_t solid[2], lines[2]; } MeshPart;

typedef struct { double *v; size_t n, cap; } List; // n counts numbers, not vertices
enum { RUN_TRIS, RUN_LINES, RUN_POINTS };
typedef struct { int kind, first, count; } Run;

typedef struct {
  List ground, ground_lines, ground_points, solid, clouds, shadows, lines, points;
  Run *runs; // ground layers interleave by object: runs in paint order
  int nruns, runs_cap;
  MeshPart *parts;
  int nparts;
} Mesh;

// colours: r, g, b for each face colour number, then the 16 palette entries for lines and points.
void mesh_build(Mesh *out, const MeshRecord *records, int count, const double (*colours)[3]);
// Frees the lists of a mesh, leaving it empty.
void mesh_free(Mesh *mesh);

#endif
