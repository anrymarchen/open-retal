// The outside view as palette indexes (port of src/classic/world.js).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "jsmath.h"
#include "visible.h"

// Projection, fitted to screenshots of the original.
static const double CX = 160, FX = 256, FY = 256, NEAR = 8;
// An explosion's clear colour, and how far in front of its point it is drawn.
enum { CLEAR_SPRITE = 3, BURST_PULL = 400 };
// Ground reference dots on a 512 unit grid, seen on the original: reach and colour.
enum { GRID = 512, GRID_REACH = 3584, GRID_COLOUR = 2, GROUND = 11, SKY = 13, FACE_SHADOW = 32, FACE_CLOUD = 33 };

typedef struct { double v[3][3]; } Basis; // rows: the view's right, up and forward in (east, up, north)

typedef struct { double v[3]; } V3;

typedef struct {
  uint8_t *pixels;
  float *depth;
  int rows;
  double cy;
  const Scene *scene;
  Basis m;
  const ClassicData *data;
  double gone; // of what is being drawn, the share that has faded away
} Draw;

static V3 to_view(const Draw *d, double x, double y, double z) { // game y is down
  const Body *s = &d->scene->eye;
  const double p[3] = { x - s->x, -y - s->altitude, z - s->z };
  V3 out;
  for (int i = 0; i < 3; i++) out.v[i] = d->m.v[i][0] * p[0] + d->m.v[i][1] * p[1] + d->m.v[i][2] * p[2];
  return out;
}
// A vertex of the mesh is in GL axes: (x, -y, -z).
static V3 vertex(const Draw *d, const double *l) { return to_view(d, l[0], -l[1], -l[2]); }
static V3 screen(const Draw *d, V3 p) { return (V3){ { CX + p.v[0] * FX / p.v[2], d->cy - p.v[1] * FY / p.v[2], 1 / p.v[2] } }; }

// mode 0: paint over; 1: depth test and write; 2: see-through (every other pixel)
// What fades (d->gone) loses its pixels one after another, in the order of a pattern.
static void plot(Draw *d, int x, int y, double depth, const int colours[3], int mode) {
  static const uint8_t ORDER[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
  const int o = y * SCREEN_W + x, odd = (x + y) & 1;
  if (d->gone > 0 && (ORDER[y & 3][x & 3] + 0.5) / 16 < d->gone) return;
  if (mode) {
    if (depth < d->depth[o]) return;
    if (mode == 1) d->depth[o] = (float)depth;
  }
  if (mode == 2) { if (odd == 0) d->pixels[o] = (uint8_t)colours[2]; return; }
  d->pixels[o] = (uint8_t)colours[odd];
}

static void triangle(Draw *d, const V3 pts[3], const int colours[3], int mode) {
  V3 out[6];
  int n = 0;
  for (int i = 0; i < 3; i++) {
    const V3 p = pts[i], q = pts[(i + 1) % 3];
    if (p.v[2] >= NEAR) out[n++] = p;
    if ((p.v[2] >= NEAR) != (q.v[2] >= NEAR)) {
      const double t = (NEAR - p.v[2]) / (q.v[2] - p.v[2]);
      for (int k = 0; k < 3; k++) out[n].v[k] = p.v[k] + (q.v[k] - p.v[k]) * t;
      n++;
    }
  }
  for (int i = 0; i < n; i++) out[i] = screen(d, out[i]);
  for (int i = 2; i < n; i++) {
    const double *A = out[0].v, *B = out[i - 1].v, *C = out[i].v;
    const double area = (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]);
    if (area <= 0) continue; // facing sides only
    const double top = fmax(0, floor(fmin(fmin(A[1], B[1]), C[1]))), bottom = fmin(d->rows - 1, ceil(fmax(fmax(A[1], B[1]), C[1])));
    const double left = fmax(0, floor(fmin(fmin(A[0], B[0]), C[0]))), right = fmin(SCREEN_W - 1, ceil(fmax(fmax(A[0], B[0]), C[0])));
    if (!(top <= bottom && left <= right)) continue;
    for (int y = (int)top; y <= (int)bottom; y++) {
      for (int x = (int)left; x <= (int)right; x++) {
        const double X = x + 0.5 - A[0], Y = y + 0.5 - A[1];
        const double b = (X * (C[1] - A[1]) - Y * (C[0] - A[0])) / area, c = ((B[0] - A[0]) * Y - (B[1] - A[1]) * X) / area;
        if (b >= 0 && c >= 0 && b + c <= 1) plot(d, x, y, A[2] + b * (B[2] - A[2]) + c * (C[2] - A[2]), colours, mode);
      }
    }
  }
}

static V3 cut_near(V3 p, V3 q) {
  if (p.v[2] >= NEAR) return p;
  V3 out;
  for (int k = 0; k < 3; k++) out.v[k] = p.v[k] + (q.v[k] - p.v[k]) * (NEAR - p.v[2]) / (q.v[2] - p.v[2]);
  return out;
}

static void line(Draw *d, V3 a, V3 b, int colour, int mode) {
  if (a.v[2] < NEAR && b.v[2] < NEAR) return;
  const V3 A = screen(d, cut_near(a, b)), B = screen(d, cut_near(b, a));
  // Keep to the view before stepping: a clipped end can be very far off it.
  double t0 = 0, t1 = 1;
  const double edges[4][2] = {
    { A.v[0] - B.v[0], A.v[0] }, { B.v[0] - A.v[0], SCREEN_W - 0.01 - A.v[0] },
    { A.v[1] - B.v[1], A.v[1] }, { B.v[1] - A.v[1], d->rows - 0.01 - A.v[1] } };
  for (int i = 0; i < 4; i++) {
    const double p = edges[i][0], q = edges[i][1];
    if (p == 0) { if (q < 0) return; }
    else if (p < 0) t0 = fmax(t0, q / p);
    else t1 = fmin(t1, q / p);
  }
  if (t0 > t1) return;
  double P[3], Q[3];
  for (int k = 0; k < 3; k++) { P[k] = A.v[k] + (B.v[k] - A.v[k]) * t0; Q[k] = A.v[k] + (B.v[k] - A.v[k]) * t1; }
  const double n = fmax(1, ceil(fmax(fabs(Q[0] - P[0]), fabs(Q[1] - P[1]))));
  if (!(n <= 4 * SCREEN_W)) return;
  const int colours[3] = { colour, colour, 0 };
  for (int i = 0; i <= (int)n; i++) {
    const double x = floor(P[0] + (Q[0] - P[0]) * i / n), y = floor(P[1] + (Q[1] - P[1]) * i / n);
    if (x >= 0 && x < SCREEN_W && y >= 0 && y < d->rows) plot(d, (int)x, (int)y, (P[2] + (Q[2] - P[2]) * i / n) * 1.002, colours, mode);
  }
}

// A face colour number: a two-colour dither; from 34 up a palette entry.
static void pair(const Draw *d, int c, int out[3]) {
  for (int i = 0; i < 2; i++) out[i] = (c < 34 ? d->data->face_colours[c][i] : c - 34) & 15;
  out[2] = 0;
}

static void draw_list(Draw *d, const List *l, int kind, int from, int count, int mode) {
  const int per = kind == RUN_TRIS ? 3 : kind == RUN_LINES ? 2 : 1;
  for (int v = from; v < from + count; v += per) {
    const double *at = l->v + (size_t)v * 7;
    const int c = (int)js_round(at[3]);
    // Face colours 32 (shadow) and 33 (cloud) are see-through black and white.
    if (per == 3) {
      const V3 pts[3] = { vertex(d, at), vertex(d, at + 7), vertex(d, at + 14) };
      int colours[3] = { 0, 0, c == FACE_CLOUD ? 15 : 0 };
      const bool see = c == FACE_SHADOW || c == FACE_CLOUD;
      if (!see) pair(d, c, colours);
      d->gone = at[4] < 0 ? -at[4] : 0;
      triangle(d, pts, colours, see ? 2 : mode);
      d->gone = 0;
    } else {
      int colours[3];
      pair(d, c, colours);
      line(d, vertex(d, at), vertex(d, per == 2 ? at + 7 : at), colours[0], mode);
    }
  }
}

void picture_world(const ClassicData *data, const Scene *scene, int rows, uint8_t *pixels) {
  static float depth[SCREEN_PIXELS];
  memset(depth, 0, sizeof depth);
  Draw d = { pixels, depth, rows, rows / 2.0, scene, { { { 0 } } }, data, 0 };
  view_basis(&scene->eye, d.m.v);
  const Body *s = &scene->eye;
  const double *right = d.m.v[0], *up = d.m.v[1], *fwd = d.m.v[2];
  // Sky or ground by the direction of each pixel's ray.
  for (int y = 0; y < rows; y++) {
    for (int x = 0; x < SCREEN_W; x++) {
      const double u = (x + 0.5 - CX) / FX, v = (d.cy - y - 0.5) / FY;
      pixels[y * SCREEN_W + x] = u * right[1] + v * up[1] + fwd[1] < 0 ? GROUND : SKY;
    }
  }

  // The objects to draw this frame, and the dots of far ones.
  Visible v;
  Scene whole = *scene;
  whole.enemy_fade = 0; // the game's own drawing does not fade the enemy
  visible_build(&v, data, &whole, NULL);
  const Mesh *mesh = &v.mesh;

  const double reach = scene->no_clutter ? 0 : scene->unlimited ? GRID_REACH * 1.2 : outside_zone(s->x, s->z) ? 0 : GRID_REACH;
  const int grid_colour = scene->theatre == 1 ? 15 : GRID_COLOUR; // white over the Pacific
  for (double x = ceil((s->x - reach) / GRID) * GRID; x < s->x + reach; x += GRID) {
    for (double z = ceil((s->z - reach) / GRID) * GRID; z < s->z + reach; z += GRID) {
      const V3 p = to_view(&d, x, 0, z);
      line(&d, p, p, grid_colour, 0);
    }
  }
  const List *flat[3] = { &mesh->ground, &mesh->ground_lines, &mesh->ground_points };
  for (int i = 0; i < mesh->nruns; i++) draw_list(&d, flat[mesh->runs[i].kind], mesh->runs[i].kind, mesh->runs[i].first, mesh->runs[i].count, 0);
  draw_list(&d, &mesh->solid, RUN_TRIS, 0, (int)(mesh->solid.n / 7), 1);
  draw_list(&d, &mesh->lines, RUN_LINES, 0, (int)(mesh->lines.n / 7), 1);
  draw_list(&d, &mesh->points, RUN_POINTS, 0, (int)(mesh->points.n / 7), 1);
  for (int i = 0; i < v.dot_count; i++) {
    const Dot *dot = &v.dots[i];
    const V3 p = to_view(&d, dot->pos[0], dot->pos[1], dot->pos[2]);
    if (p.v[2] < NEAR) continue;
    const V3 on = screen(&d, p);
    const double x = floor(on.v[0]), y = floor(on.v[1]);
    const int colours[3] = { dot->colour, dot->colour, 0 };
    for (int k = 0; k < (dot->big ? 4 : 1); k++) {
      const double X = x + (k & 1), Y = y + (k >> 1);
      if (X >= 0 && X < SCREEN_W && Y >= 0 && Y < rows) plot(&d, (int)X, (int)Y, on.v[2] * 1.002, colours, 1);
    }
  }
  draw_list(&d, &mesh->shadows, RUN_TRIS, 0, (int)(mesh->shadows.n / 7), 2);
  // Explosions: flat pictures about the point, pulled towards the eye so that the object they
  // are on does not hide them.
  for (int i = 0; i < v.burst_count; i++) {
    const Sprite e = v.bursts[i].sprite;
    const V3 p = to_view(&d, v.bursts[i].pos[0], v.bursts[i].pos[1], v.bursts[i].pos[2]);
    if (p.v[2] < NEAR) continue;
    const double x0 = floor(CX + p.v[0] * FX / p.v[2]) - e.w / 2, y0 = floor(d.cy - p.v[1] * FY / p.v[2]) - e.h / 2;
    const double near_by = 1 / fmax(NEAR, p.v[2] - BURST_PULL);
    for (int py = 0; py < e.h; py++) for (int px = 0; px < e.w; px++) {
      const double X = x0 + px, Y = y0 + py;
      if (X < 0 || X >= SCREEN_W || Y < 0 || Y >= rows) continue;
      const int o = (int)Y * SCREEN_W + (int)X, c = e.px[py * e.w + px];
      if (c != CLEAR_SPRITE && near_by >= d.depth[o]) pixels[o] = (uint8_t)c;
    }
  }
  visible_free(&v);
}
