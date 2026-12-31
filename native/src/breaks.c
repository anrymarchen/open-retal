#include "breaks.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

enum { CUTS = 5, MOST_VERTS = 400, MOST_FACES = 200 };
// How far out the break runs, from the leading edge back: a torn edge, not a straight one.
static const double TORN[2][CUTS + 1] = { { 0.34, 0.52, 0.36, 0.60, 0.44, 0.56 }, { 0.50, 0.34, 0.55, 0.38, 0.62, 0.42 } };

typedef struct { double verts[MOST_VERTS][3]; int nv; struct { int n, c; uint16_t v[16]; } faces[MOST_FACES]; int nf; } Builder;

static int corner(Builder *b, const double p[3]) {
  if (b->nv >= MOST_VERTS) ort_fail("a broken plane has too many corners");
  memcpy(b->verts[b->nv], p, sizeof b->verts[0]);
  return b->nv++;
}
static void face(Builder *b, const double (*p)[3], int n, int colour) {
  if (b->nf >= MOST_FACES || n > 16) ort_fail("a broken plane has too many faces");
  b->faces[b->nf].n = n;
  b->faces[b->nf].c = colour;
  for (int i = 0; i < n; i++) b->faces[b->nf].v[i] = (uint16_t)corner(b, p[i]);
  b->nf++;
}
static void same_face(Builder *b, const MeshModel *m, const MeshFace *f) {
  double p[16][3];
  if (f->n > 16) return;
  for (int i = 0; i < f->n; i++) memcpy(p[i], m->verts[f->v[i]], sizeof p[i]);
  face(b, (const double (*)[3])p, f->n, f->c);
}
static MeshModel finish(const Builder *b) {
  double (*verts)[3] = ort_alloc((size_t)(b->nv ? b->nv : 1) * sizeof *verts);
  memcpy(verts, b->verts, (size_t)b->nv * sizeof *verts);
  MeshFace *faces = ort_alloc((size_t)(b->nf ? b->nf : 1) * sizeof *faces);
  for (int i = 0; i < b->nf; i++) {
    uint16_t *v = ort_alloc((size_t)b->faces[i].n * sizeof *v);
    memcpy(v, b->faces[i].v, (size_t)b->faces[i].n * sizeof *v);
    faces[i] = (MeshFace){ b->faces[i].n, v, b->faces[i].c };
  }
  return (MeshModel){ (const double (*)[3])verts, b->nv, faces, b->nf, 0, 0 };
}

static void mix(const double a[3], const double b[3], double t, double out[3]) { for (int i = 0; i < 3; i++) out[i] = a[i] + (b[i] - a[i]) * t; }
static void normal_of(const double (*p)[3], int n, double out[3]) {
  out[0] = out[1] = out[2] = 0;
  for (int i = 0; i < n; i++) {
    const double *a = p[i], *b = p[(i + 1) % n];
    for (int k = 0; k < 3; k++) out[k] += a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
  }
  const double l = sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
  for (int k = 0; k < 3; k++) out[k] = l > 0 ? out[k] / l : k == 1;
}

// A sheet between its root and its tip (front and back corner of each), torn across; outer: the piece beyond the tear, else
// the stump. Both sides of it, in their two colours.
static void sheet(Builder *b, const double root[2][3], const double tip[2][3], const double torn[CUTS + 1], double reach, bool outer, const int colours[2]) {
  for (int i = 0; i < CUTS; i++) {
    double from[2][3], to[2][3], cut[2][3], p[4][3];
    for (int k = 0; k < 2; k++) {
      mix(root[0], root[1], (i + k) / (double)CUTS, from[k]);
      mix(tip[0], tip[1], (i + k) / (double)CUTS, to[k]);
      mix(from[k], to[k], torn[i + k] * reach, cut[k]);
    }
    memcpy(p[0], outer ? cut[0] : from[0], sizeof p[0]);
    memcpy(p[1], outer ? to[0] : cut[0], sizeof p[0]);
    memcpy(p[2], outer ? to[1] : cut[1], sizeof p[0]);
    memcpy(p[3], outer ? cut[1] : from[1], sizeof p[0]);
    face(b, (const double (*)[3])p, 4, colours[0]);
    double back[4][3];
    for (int k = 0; k < 4; k++) memcpy(back[k], p[3 - k], sizeof back[k]);
    face(b, (const double (*)[3])back, 4, colours[1]);
  }
}

// What a face belongs to: BREAK_BIG for the body, else the part, by where its corners are on a plane of this span.
static int part_of(const MeshModel *m, const MeshFace *f, double span) {
  double near = INFINITY, far = 0, high = 0, side = 0;
  for (int i = 0; i < f->n; i++) {
    const double *p = m->verts[f->v[i]];
    near = fmin(near, fabs(p[0]));
    far = fmax(far, fabs(p[0]));
    high = fmin(high, p[1]);
    side += p[0];
  }
  if (near < 0.2 * span) return BREAK_BIG;
  if (far > 0.9 * span) return side > 0;
  if (far > 0.5 * span || high < -0.35 * span) return 2 + (side > 0);
  return BREAK_BIG;
}

// The front and back corner of a wing's or stabilizer's root and tip.
static bool ends(const MeshModel *m, int part, double span, double root[2][3], double tip[2][3], int colours[2]) {
  bool found = false;
  for (int n = 0; n < m->nf; n++) {
    const MeshFace *f = &m->faces[n];
    if (f->n != 4 || part_of(m, f, span) != part) continue;
    double near[4][3], far = 0;
    double p[16][3];
    int in = 0, out = 0;
    for (int i = 0; i < 4; i++) far = fmax(far, fabs(m->verts[f->v[i]][0]));
    if (far < 0.5 * span) continue; // a fin
    for (int i = 0; i < 4; i++) memcpy(p[i], m->verts[f->v[i]], sizeof p[i]);
    double normal[3];
    normal_of((const double (*)[3])p, 4, normal);
    colours[normal[1] * p[0][0] > 0] = f->c; // as sheet() winds them: the root's front, the tip's front, the tip's back
    for (int i = 0; i < 4; i++) {
      if (fabs(p[i][0]) > 0.75 * far) { if (out < 2) memcpy(tip[out++], p[i], sizeof p[i]); }
      else if (in < 2) memcpy(near[in++], p[i], sizeof p[i]);
    }
    if (in < 2 || out < 2) continue;
    const int a = near[0][2] < near[1][2], b = tip[0][2] < tip[1][2];
    memcpy(root[0], near[a], sizeof root[0]);
    memcpy(root[1], near[1 - a], sizeof root[1]);
    if (b) for (int i = 0; i < 3; i++) { const double t = tip[0][i]; tip[0][i] = tip[1][i]; tip[1][i] = t; }
    found = true;
  }
  return found;
}

// Lays a part flat about its middle, its thin way along its own height, and notes how it was on the plane.
static void add_part(Breaks *out, Builder *b, const double thin[3]) {
  if (out->parts >= BREAK_PARTS || !b->nv) return;
  const int n = out->parts++;
  double low[3] = { INFINITY, INFINITY, INFINITY }, high[3] = { -INFINITY, -INFINITY, -INFINITY };
  for (int i = 0; i < b->nv; i++) for (int k = 0; k < 3; k++) { low[k] = fmin(low[k], b->verts[i][k]); high[k] = fmax(high[k], b->verts[i][k]); }
  for (int k = 0; k < 3; k++) out->centre[n][k] = (low[k] + high[k]) / 2;
  double (*r)[3] = out->lies[n];
  memcpy(r[1], thin, sizeof r[1]);
  const int along = fabs(thin[2]) < 0.9 ? 2 : 0; // any direction across it
  double most = 0;
  for (int k = 0; k < 3; k++) r[2][k] = (k == along) - thin[along] * thin[k];
  const double l = sqrt(r[2][0] * r[2][0] + r[2][1] * r[2][1] + r[2][2] * r[2][2]);
  for (int k = 0; k < 3; k++) r[2][k] /= l;
  for (int k = 0; k < 3; k++) r[0][k] = r[1][(k + 1) % 3] * r[2][(k + 2) % 3] - r[1][(k + 2) % 3] * r[2][(k + 1) % 3];
  for (int i = 0; i < b->nv; i++) {
    double p[3], q[3];
    for (int k = 0; k < 3; k++) p[k] = b->verts[i][k] - out->centre[n][k];
    for (int k = 0; k < 3; k++) q[k] = p[0] * r[k][0] + p[1] * r[k][1] + p[2] * r[k][2];
    memcpy(b->verts[i], q, sizeof q);
    most = fmax(most, sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]));
  }
  out->size[n] = most;
  out->part[n] = finish(b);
}

void breaks_make(Breaks *out, const MeshModel *plane) {
  memset(out, 0, sizeof *out);
  double span = 0;
  for (int i = 0; i < plane->nv; i++) span = fmax(span, fabs(plane->verts[i][0]));
  double root[BREAK_BIG][2][3], tip[BREAK_BIG][2][3];
  int colours[BREAK_BIG][2];
  for (int p = 0; p < BREAK_BIG; p++) if (!ends(plane, p, span, root[p], tip[p], colours[p])) return;

  static Builder b;
  for (int lost = 0; lost < BROKEN_BODIES; lost++) {
    b.nv = b.nf = 0;
    for (int n = 0; n < plane->nf; n++) {
      const int part = part_of(plane, &plane->faces[n], span);
      if (part == BREAK_BIG || !(lost >> part & 1)) same_face(&b, plane, &plane->faces[n]);
    }
    for (int p = 0; p < BREAK_BIG; p++) if (lost >> p & 1)
      sheet(&b, (const double (*)[3])root[p], (const double (*)[3])tip[p], TORN[p & 1], p < BREAK_WINGS ? 1 : 0.7, false, colours[p]);
    out->body[lost] = finish(&b);
  }
  static const double flat[3] = { 0, 1, 0 };
  for (int p = 0; p < BREAK_BIG; p++) {
    b.nv = b.nf = 0;
    if (p < BREAK_WINGS) sheet(&b, (const double (*)[3])root[p], (const double (*)[3])tip[p], TORN[p & 1], 1, true, colours[p]);
    else for (int n = 0; n < plane->nf; n++) if (part_of(plane, &plane->faces[n], span) == p) same_face(&b, plane, &plane->faces[n]);
    add_part(out, &b, flat);
  }
  for (int n = 0; n < plane->nf; n++) {
    const MeshFace *f = &plane->faces[n];
    if (f->n < 3 || f->n > 16 || part_of(plane, f, span) != BREAK_BIG) continue;
    double p[16][3], normal[3];
    for (int i = 0; i < f->n; i++) memcpy(p[i], plane->verts[f->v[i]], sizeof p[i]);
    normal_of((const double (*)[3])p, f->n, normal);
    b.nv = b.nf = 0;
    same_face(&b, plane, f);
    add_part(out, &b, normal);
  }
}

void breaks_plates(Breaks *out, const MeshModel *plane) {
  memset(out, 0, sizeof *out);
  bool *done = ort_alloc((size_t)plane->nf * sizeof *done);
  memset(done, 0, (size_t)plane->nf * sizeof *done);
  static Builder b;
  while (out->parts < BREAK_PARTS) {
    int next = -1;
    double most = 0, thin[3] = { 0, 1, 0 };
    for (int n = 0; n < plane->nf; n++) {
      const MeshFace *f = &plane->faces[n];
      if (done[n] || f->n < 3 || f->n > 16) continue;
      double p[16][3], wide[3] = { 0 };
      for (int i = 0; i < f->n; i++) memcpy(p[i], plane->verts[f->v[i]], sizeof p[i]);
      for (int i = 0; i < f->n; i++) for (int k = 0; k < 3; k++) {
        const double *a = p[i], *e = p[(i + 1) % f->n];
        wide[k] += a[(k + 1) % 3] * e[(k + 2) % 3] - a[(k + 2) % 3] * e[(k + 1) % 3];
      }
      const double area = sqrt(wide[0] * wide[0] + wide[1] * wide[1] + wide[2] * wide[2]);
      if (next >= 0 ? area <= most : area <= 0) continue;
      next = n;
      most = area;
      normal_of((const double (*)[3])p, f->n, thin);
    }
    if (next < 0) break;
    done[next] = true;
    b.nv = b.nf = 0;
    same_face(&b, plane, &plane->faces[next]);
    add_part(out, &b, thin);
  }
  free(done);
}

MeshModel breaks_foam(const MeshModel *patch) {
  enum { WHITE = 34 + 15 }; // a face colour from 34 on is the palette's
  static Builder b;
  b.nv = b.nf = 0;
  for (int n = 0; n < patch->nf; n++) if (patch->faces[n].n > 2) { same_face(&b, patch, &patch->faces[n]); b.faces[b.nf - 1].c = WHITE; }
  return finish(&b);
}
