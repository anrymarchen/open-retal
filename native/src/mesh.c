// LAYERING. Surfaces whose corners all lie at ground height (roads, rivers,
// runways, fields, markings) are coplanar, so depth cannot order them. They are
// drawn first, without depth test or writes, in a fixed painter's order:
// objects with the larger ground area first (ties: placement list order), and
// inside one object in the model's own surface order. So small things (roads,
// markings) lie on top of large patches. Solid surfaces are drawn afterwards
// with a depth buffer; where two of them are flush, the later one in the
// model's order wins by a tiny bias. Clouds are kept apart: they are drawn last
// and see-through, tested against depth but not written to it.
#include "mesh.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "jsmath.h"
#include "util.h"

enum { GROUND_TOLERANCE = 2, SHADOW = 32, LINES_FROM = 34 };

static void *grow(void *p, size_t bytes) {
  p = realloc(p, bytes);
  if (!p) ort_fail("out of memory");
  return p;
}

static void put(List *list, const double *p, const double *c, double bias) {
  if (list->n + 7 > list->cap) {
    list->cap = list->cap ? list->cap * 2 : 448;
    list->v = grow(list->v, list->cap * sizeof *list->v);
  }
  double *v = list->v + list->n;
  v[0] = p[0]; v[1] = -p[1]; v[2] = -p[2];
  v[3] = c[0] / 255; v[4] = c[1] / 255; v[5] = c[2] / 255;
  v[6] = bias;
  list->n += 7;
}

typedef struct { double area; int order; List tris, lines, points; } Flat;

static int compare_shorts(const void *a, const void *b) { return *(const uint16_t *)a - *(const uint16_t *)b; }

// The corner sets of a model's faces, to tell which surfaces are stored only once.
typedef struct { int n; uint16_t v[16]; } Corners;
static Corners corners_of(const MeshFace *f) {
  Corners c = { f->n, { 0 } };
  memcpy(c.v, f->v, (size_t)f->n * sizeof c.v[0]);
  qsort(c.v, (size_t)c.n, sizeof c.v[0], compare_shorts);
  return c;
}
static int compare_corners(const void *a, const void *b) { return memcmp(a, b, sizeof(Corners)); }

static void place(Mesh *out, Flat *flat, const MeshRecord *r, const double (*colours)[3], List *solid) {
  // What only throws a shadow is never ground painting, however low it is.
  const int standing = (r->flags & MESH_SHADOW_ONLY) != 0;
  const MeshModel *model = r->model;
  double (*world)[3] = ort_alloc((size_t)model->nv * sizeof *world);
  double radius = 1;
  for (int i = 0; i < model->nv; i++) {
    for (int k = 0; k < 3; k++) world[i][k] = model->verts[i][k] + r->pos[k];
    const double h = js_hypot3(model->verts[i][0], model->verts[i][1], model->verts[i][2]);
    if (h > radius) radius = h;
  }
  Corners *sides = ort_alloc((size_t)model->nf * sizeof *sides);
  int uses[256] = { 0 };
  for (int n = 0; n < model->nf; n++) {
    sides[n] = corners_of(&model->faces[n]);
    if (model->faces[n].n > 2) uses[model->faces[n].c & 255]++;
  }
  qsort(sides, (size_t)model->nf, sizeof *sides, compare_corners);
  int hull = -1;
  for (int c = 0; c < 256; c++) if (uses[c] && (hull < 0 || uses[c] > uses[hull])) hull = c;

  double foot = -INFINITY; // y is down
  for (int n = 0; r->no_base && n < model->nf; n++) {
    for (int i = 0; i < model->faces[n].n; i++) foot = fmax(foot, model->verts[model->faces[n].v[i]][1]);
  }

  // A wreck is marked in the green of its colour numbers.
  double col[3], far_col[3];
  for (int n = 0; n < model->nf; n++) {
    const MeshFace *f = &model->faces[n];
    const int count = f->n;
    const double *p[16];
    int on_ground = !standing;
    for (int i = 0; i < count; i++) {
      p[i] = world[f->v[i]];
      if (!(fabs(p[i][1]) <= GROUND_TOLERANCE)) on_ground = 0;
    }
    bool at_foot = r->no_base && count > 2;
    for (int i = 0; i < count; i++) at_foot = at_foot && model->verts[f->v[i]][1] == foot;
    if (at_foot) continue;
    const int number = count < 3 ? LINES_FROM + (f->c & 15) : f->c;
    memcpy(col, colours[number < 50 ? number : 0], sizeof col);
    if (r->wreck) col[1] = 255;
    else if (r->gone > 0) col[1] = -255 * r->gone; // and what fades, below nothing
    // With parts that stand free the order may only settle what truly lies together, or the body hides
    // them, or they show through it.
    const bool loose = model->loose && n >= model->loose;
    const double bias = loose ? 0 : (model->loose ? -0.01 : -0.15) * (n < 100 ? n : 100);
    if (count == 1) { put(on_ground ? &flat->points : &out->points, p[0], col, bias); continue; }
    if (count == 2) {
      for (int i = 0; i < 2; i++) put(on_ground ? &flat->lines : &out->lines, p[i], col, loose ? 0 : bias - (model->loose ? 0.1 : 2));
      continue;
    }
    const Corners key = corners_of(f);
    const Corners *at = bsearch(&key, sides, (size_t)model->nf, sizeof *sides, compare_corners);
    const int same_before = at > sides && !compare_corners(at - 1, &key);
    const int same_after = at + 1 < sides + model->nf && !compare_corners(at + 1, &key);
    const int lone = !same_before && !same_after;
    if (f->c == SHADOW) {
      for (int i = 2; i < count; i++) {
        put(&out->shadows, p[0], col, bias); put(&out->shadows, p[i - 1], col, bias); put(&out->shadows, p[i], col, bias);
        if (lone) { put(&out->shadows, p[0], col, bias); put(&out->shadows, p[i], col, bias); put(&out->shadows, p[i - 1], col, bias); }
      }
      continue;
    }
    for (int i = 2; i < count; i++) {
      const double *tri[3] = { p[0], p[i - 1], p[i] }, *back[3] = { p[0], p[i], p[i - 1] };
      if (on_ground) {
        // Seen from above only; a surface stored once shows either way.
        for (int k = 0; k < 3; k++) put(&flat->tris, tri[k], col, 0);
        if (lone) for (int k = 0; k < 3; k++) put(&flat->tris, back[k], col, 0);
        const double *a = tri[0], *b = tri[1], *c = tri[2];
        flat->area += fabs((b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0])) / 2;
      } else {
        for (int k = 0; k < 3; k++) put(solid, tri[k], col, bias);
        // One-sided surfaces block the view from behind, set back (view.js).
        if (lone && hull >= 0) {
          memcpy(far_col, colours[hull < 50 ? hull : 0], sizeof far_col);
          if (r->wreck) far_col[1] = 255;
          else if (r->gone > 0) far_col[1] = -255 * r->gone;
          for (int k = 0; k < 3; k++) put(solid, back[k], far_col, 0.03 * radius);
        }
      }
    }
  }
  free(sides);
  free(world);
}

static int by_area(const void *a, const void *b) {
  const Flat *x = a, *y = b;
  if (x->area != y->area) return x->area < y->area ? 1 : -1;
  return x->order - y->order;
}

static void append(List *to, const List *from) {
  if (!from->n) return;
  if (to->n + from->n > to->cap) {
    while (to->n + from->n > to->cap) to->cap = to->cap ? to->cap * 2 : 448;
    to->v = grow(to->v, to->cap * sizeof *to->v);
  }
  memcpy(to->v + to->n, from->v, from->n * sizeof *to->v);
  to->n += from->n;
}

void mesh_build(Mesh *out, const MeshRecord *records, int count, const double (*colours)[3]) {
  memset(out, 0, sizeof *out);
  Flat *flats = ort_alloc((size_t)count * sizeof *flats);
  out->parts = ort_alloc((size_t)count * sizeof *out->parts + 1);
  for (int i = 0; i < count; i++) {
    flats[i].order = i;
    const size_t solid = out->solid.n, lines = out->lines.n;
    place(out, &flats[i], &records[i], colours, &out->solid);
    if (records[i].flags) out->parts[out->nparts++] = (MeshPart){ records[i].flags, { solid, out->solid.n }, { lines, out->lines.n } };
  }
  qsort(flats, (size_t)count, sizeof *flats, by_area);
  for (int i = 0; i < count; i++) {
    append(&out->ground, &flats[i].tris);
    append(&out->ground_lines, &flats[i].lines);
    append(&out->ground_points, &flats[i].points);
  }
  int at[3] = { 0 };
  out->runs_cap = 3 * count + 1;
  out->runs = ort_alloc((size_t)out->runs_cap * sizeof *out->runs);
  for (int i = 0; i < count; i++) {
    const List *kinds[3] = { &flats[i].tris, &flats[i].lines, &flats[i].points };
    for (int kind = 0; kind < 3; kind++) {
      const int n = (int)(kinds[kind]->n / 7);
      if (!n) continue;
      if (out->nruns && out->runs[out->nruns - 1].kind == kind) out->runs[out->nruns - 1].count += n;
      else out->runs[out->nruns++] = (Run){ kind, at[kind], n };
      at[kind] += n;
    }
  }
  for (int i = 0; i < count; i++) { free(flats[i].tris.v); free(flats[i].lines.v); free(flats[i].points.v); }
  free(flats);
}

void mesh_free(Mesh *mesh) {
  List *lists[] = { &mesh->ground, &mesh->ground_lines, &mesh->ground_points, &mesh->solid, &mesh->clouds, &mesh->shadows, &mesh->lines, &mesh->points };
  for (int i = 0; i < 8; i++) free(lists[i]->v);
  free(mesh->runs);
  free(mesh->parts);
  memset(mesh, 0, sizeof *mesh);
}
