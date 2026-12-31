// What the high resolution picture draws this frame, as one vertex array: port of
// src/highres/scene.js, and of fades, cloudFade, sunDirection (looks.js) and wallShade (wall.js).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../jsmath.h"
#include "highres.h"
#include "shared.h"

// Projection, fitted to screenshots of the original.
static const double VIEW_W = 320, CX = 160, FX = 256, FY = 256, NEAR = 8;
// Ground reference dots on a 512 unit grid, seen on the original: reach and colour.
enum { GRID = 512, GRID_REACH = 3584, GRID_COLOUR = 2 };
// An explosion's clear colour, and how far in front of its point it is drawn.
enum { CLEAR_SPRITE = 3, BURST_PULL = 400 };

Projection projection_of(int rows) {
  const double h = rows, cy = rows / 2.0;
  return (Projection){ 2 * FX / VIEW_W, 2 * CX / VIEW_W - 1, 2 * FY / h, 1 - 2 * cy / h, NEAR };
}

View view_of(const Body *s) {
  double m[3][3];
  view_basis(s, m);
  View v = { .eye = { s->x, s->altitude, s->z } };
  memcpy(v.right, m[0], sizeof v.right);
  memcpy(v.up, m[1], sizeof v.up);
  memcpy(v.forward, m[2], sizeof v.forward);
  return v;
}

// A point in GL axes as (right, up, ahead) of the eye.
static void to_view(const View *view, const double p[3], double out[3]) {
  const double a = p[0] - view->eye[0], b = p[1] - view->eye[1], c = -p[2] - view->eye[2];
  out[0] = view->right[0] * a + view->right[1] * b + view->right[2] * c;
  out[1] = view->up[0] * a + view->up[1] * b + view->up[2] * c;
  out[2] = view->forward[0] * a + view->forward[1] * b + view->forward[2] * c;
}

static void push(Stream *s, const double p[3], const double colour[3], double bias, double right, double down, double wreck) {
  if (s->n + STRIDE > s->cap) {
    s->cap = s->cap ? s->cap * 2 : 1 << 16;
    s->v = realloc(s->v, s->cap * sizeof *s->v);
    if (!s->v) ort_fail("out of memory");
  }
  float *d = s->v + s->n;
  d[0] = (float)p[0]; d[1] = (float)p[1]; d[2] = (float)p[2];
  d[3] = (float)colour[0]; d[4] = (float)colour[1]; d[5] = (float)colour[2];
  d[6] = (float)bias; d[7] = (float)right; d[8] = (float)down; d[9] = (float)wreck;
  s->n += STRIDE;
}

// A square of size x size original pixels around a point.
static void dot(Stream *s, const View *view, const double p[3], const double colour[3], double size, double bias, double opacity) {
  double v[3];
  to_view(view, p, v);
  const double depth = v[2];
  if (depth < NEAR) return;
  const double b = bias - MARK_BIAS * depth, h = size / 2;
  const double seen = opacity < 1 ? -opacity : 0; // as a line thinner than a pixel
  // Clockwise on the screen: the facing side.
  push(s, p, colour, b, -h, -h, seen); push(s, p, colour, b, h, -h, seen); push(s, p, colour, b, h, h, seen);
  push(s, p, colour, b, -h, -h, seen); push(s, p, colour, b, h, h, seen); push(s, p, colour, b, -h, h, seen);
}

// The fading ground clutter. A dot `away` over the ground is whole and one original pixel big up to
// `from`; past it both follow its place on the screen, which goes with 1 / distance. Even steps of
// distance would squeeze the whole change into a strip under the horizon, where it looks like an edge.
static double grid_size(double away, double from) { return away <= from ? 1 : pow(from / away, 0.6); }

// Three of four are gone at `reach`, the others go on for half as far again, so that the distance does
// not fill up with dots. Round about the eye: in a square whole rows would come at once.
static double grid_opacity(double x, double z, double away, double from, double reach) {
  const bool lasts = !((int)(x / GRID) & 1) && !((int)(z / GRID) & 1);
  const double end = lasts ? 1.5 * reach : reach;
  return away <= from ? 1 : fmax(0, (1 / away - 1 / end) / (1 / from - 1 / end));
}

// At 320x200 a dot fills one whole pixel: between two it would come and go with every small move.
static void whole_dot(Stream *s, const View *view, double cy, const double p[3], const double colour[3]) {
  double v[3];
  to_view(view, p, v);
  if (v[2] < NEAR) return;
  const double x = CX + v[0] * FX / v[2], y = cy - v[1] * FY / v[2], b = -MARK_BIAS * v[2];
  const double l = floor(x) - x, t = floor(y) - y;
  push(s, p, colour, b, l, t, 0); push(s, p, colour, b, l + 1, t, 0); push(s, p, colour, b, l + 1, t + 1, 0);
  push(s, p, colour, b, l, t, 0); push(s, p, colour, b, l + 1, t + 1, 0); push(s, p, colour, b, l, t + 1, 0);
}

static void cut(double p[3], double v[3], const double q[3], const double vq[3]) {
  const double t = (NEAR - v[2]) / (vq[2] - v[2]);
  for (int k = 0; k < 3; k++) {
    p[k] = p[k] + (q[k] - p[k]) * t;
    v[k] = v[k] + (vq[k] - v[k]) * t;
  }
}

// Half the width of a line's end, and how solid it is (negative).
static void line_end(double depth, double pixel, double *half, double *solid) {
  if (!pixel) { *half = 0.5; *solid = 0; return; }
  const double wide = fmin(1, LINE_WIDTH * FX / depth), drawn = fmax(wide, pixel);
  *half = drawn / 2;
  *solid = wide < drawn ? -fmax(wide / drawn, FAINTEST) : 0;
}

// A line one original pixel wide: thick downwards when it is flat, sideways when it is steep,
// which is the shape of the 320x200 line scaled up.
static void line(Stream *s, const View *view, double cy, const double from[3], const double to[3],
    const double colour[3], double bias, double pixel) {
  double a[3], b[3], va[3], vb[3];
  memcpy(a, from, sizeof a);
  memcpy(b, to, sizeof b);
  to_view(view, a, va);
  to_view(view, b, vb);
  if (va[2] < NEAR && vb[2] < NEAR) return;
  if (va[2] < NEAR) cut(a, va, b, vb);
  else if (vb[2] < NEAR) cut(b, vb, a, va);
  const double A[2] = { CX + va[0] * FX / va[2], cy - va[1] * FY / va[2] };
  const double B[2] = { CX + vb[0] * FX / vb[2], cy - vb[1] * FY / vb[2] };
  const double du = B[0] - A[0], dv = B[1] - A[1];
  double ha, sa, hb, sb;
  line_end(va[2], pixel, &ha, &sa);
  line_end(vb[2], pixel, &hb, &sb);
  const bool flat = fabs(du) >= fabs(dv);
  const double sign = (flat ? du : dv) < 0 ? -1 : 1;
  // Corners as shifts: two at the start, two at the end, reaching half a pixel past each.
  const double a1[2] = { flat ? -ha * sign : -ha, flat ? -ha : -ha * sign };
  const double a2[2] = { flat ? -ha * sign : ha, flat ? ha : -ha * sign };
  const double b1[2] = { flat ? hb * sign : -hb, flat ? -hb : hb * sign };
  const double b2[2] = { flat ? hb * sign : hb, flat ? hb : hb * sign };
  const double ba = bias - MARK_BIAS * va[2], bb = bias - MARK_BIAS * vb[2];
  // Keep every line clockwise on the screen, whichever way it runs.
  const double turn = (B[0] + b1[0] - A[0] - a1[0]) * (B[1] + b2[1] - A[1] - a1[1])
    - (B[1] + b1[1] - A[1] - a1[1]) * (B[0] + b2[0] - A[0] - a1[0]);
  typedef struct { const double *p; double bias; const double *shift; double solid; } Corner;
  const Corner A1 = { a, ba, a1, sa }, A2 = { a, ba, a2, sa }, B1 = { b, bb, b1, sb }, B2 = { b, bb, b2, sb };
  const Corner order[2][6] = { { A1, B2, B1, A1, A2, B2 }, { A1, B1, B2, A1, B2, A2 } };
  for (int i = 0; i < 6; i++) {
    const Corner *c = &order[turn >= 0][i];
    push(s, c->p, colour, c->bias, c->shift[0], c->shift[1], c->solid);
  }
}

typedef struct {
  const Visible *seen;
  const View *view;
  Stream *s;
  double cy, line_pixel;
  int water; // the palette's colour of the sea, or of lakes and rivers
  bool fades; // what fades is see-through; without the looks it takes the colour of the water it sinks in
  double table[50][3];
} Builder;

// One colour per face colour number: the two dithered palette entries averaged, as the theatre
// viewer does. Shadow and cloud are black and white; 34.. are the palette itself.
static void colour_table(const ClassicData *data, int theatre, double table[50][3]) {
  const Palette *p = &data->palettes[theatre];
  for (int i = 0; i < 34; i++) {
    const int a = data->face_colours[i][0] & 15, b = data->face_colours[i][1] & 15;
    for (int k = 0; k < 3; k++) table[i][k] = ((p->rgb[a][k] + p->rgb[b][k]) >> 1) / 255.0;
  }
  for (int k = 0; k < 3; k++) {
    table[FACE_SHADOW_COLOUR][k] = p->rgb[0][k] / 255.0;
    table[FACE_CLOUD_COLOUR][k] = p->rgb[15][k] / 255.0;
    for (int i = 0; i < 16; i++) table[PALETTE_FROM + i][k] = p->rgb[i][k] / 255.0;
  }
}

static void position(const double *l, double p[3]) { p[0] = l[0]; p[1] = l[1]; p[2] = l[2]; }
static const double *colour_at(const Builder *b, const double *l) { return b->table[(int)js_round(l[3])]; }

static void corner(Builder *b, const double *l) {
  double p[3], c[3];
  position(l, p);
  memcpy(c, colour_at(b, l), sizeof c);
  if (l[4] < 0 && !b->fades) for (int k = 0; k < 3; k++) c[k] -= (b->table[PALETTE_FROM + b->water][k] - c[k]) * l[4]; // l[4] is below nothing
  push(b->s, p, c, l[6], 0, 0, l[4] > 0.5 ? 1 : l[4] < 0 && b->fades ? fmin(-1 - l[4], -0.01) : 0);
}
static void triangle(Builder *b, const double *l) { corner(b, l); corner(b, l + 7); corner(b, l + 14); }
static void line_at(Builder *b, const double *l, double pixel) {
  double a[3], c[3];
  position(l, a);
  position(l + 7, c);
  line(b->s, b->view, b->cy, a, c, colour_at(b, l), l[6], pixel);
}
static void point_at(Builder *b, const double *l) {
  double p[3];
  position(l, p);
  dot(b->s, b->view, p, colour_at(b, l), 1, l[6], 1);
}

// The flags of the part that the number at i of solid (lines = 0) or lines lies in. Parts come in order and do not overlap;
// `k` keeps the place from one number to the next, as there may be a thousand of them (pieces of planes).
static int part_flags(const Mesh *m, int lines, size_t i, int *k) {
  for (; *k < m->nparts; ++*k) {
    const MeshPart *p = &m->parts[*k];
    const size_t *r = lines ? p->lines : p->solid;
    if (i < r[1]) return i >= r[0] ? p->flags : 0;
  }
  return 0;
}

// Triangles of one kind (wanted: 0 for all but shadows and clouds, else that colour number).
// part: -1 for all of them, 0 for those that throw a shadow, 1 for the rest. air: -1 for all.
static void solid_triangles(Builder *b, int wanted, int part, bool hidden, int air) {
  const Mesh *m = &b->seen->mesh;
  int at = 0;
  for (size_t i = 0; i < m->solid.n; i += 21) {
    const int flags = part_flags(m, 0, i, &at);
    if (air >= 0 && !!(flags & MESH_AIRBORNE) != (air != 0)) continue;
    if (!!(flags & MESH_SHADOW_ONLY) != hidden) continue;
    if (part >= 0 && !!(flags & MESH_NO_SHADOW) != (part != 0)) continue;
    const int c = (int)js_round(m->solid.v[i + 3]);
    if ((c == FACE_SHADOW_COLOUR || c == FACE_CLOUD_COLOUR ? c : 0) == wanted) triangle(b, m->solid.v + i);
  }
}
static void solid_lines(Builder *b, bool part, int air) {
  const Mesh *m = &b->seen->mesh;
  int at = 0;
  for (size_t i = 0; i < m->lines.n; i += 14) {
    const int flags = part_flags(m, 1, i, &at);
    if ((flags & MESH_SHADOW_ONLY) || !!(flags & MESH_NO_SHADOW) != part) continue;
    if (air >= 0 && !!(flags & MESH_AIRBORNE) != (air != 0)) continue;
    line_at(b, m->lines.v + i, b->line_pixel);
  }
}

static void burst_quads(Builder *b) {
  for (int k = 0; k < b->seen->burst_count; k++) {
    const Burst *burst = &b->seen->bursts[k];
    const double p[3] = { burst->pos[0], -burst->pos[1], -burst->pos[2] };
    double v[3];
    to_view(b->view, p, v);
    const double depth = v[2];
    if (depth < NEAR) continue;
    const Sprite e = burst->sprite;
    const double bias = -fmin(BURST_PULL, depth - NEAR) - MARK_BIAS * depth;
    for (int row = 0; row < e.h; row++) {
      for (int from = 0; from < e.w;) {
        const int c = e.px[row * e.w + from];
        int to = from + 1;
        while (to < e.w && e.px[row * e.w + to] == c) to++;
        if (c != CLEAR_SPRITE) {
          const double l = from - e.w / 2.0, r = to - e.w / 2.0, t = row - e.h / 2.0, u = t + 1;
          const double at[6][2] = { { l, t }, { r, t }, { r, u }, { l, t }, { r, u }, { l, u } };
          for (int i = 0; i < 6; i++) push(b->s, p, b->table[PALETTE_FROM + c], bias, at[i][0], at[i][1], 0);
        }
        from = to;
      }
    }
  }
}

static int end_of(const Stream *s) { return (int)(s->n / STRIDE); }

void scene_build(Built *out, const ClassicData *data, const Scene *scene, const SceneOptions *options,
    const VisibleLook *look, Stream *stream) {
  memset(out, 0, sizeof *out);
  Visible seen;
  visible_build(&seen, data, scene, look);
  const Mesh *mesh = &seen.mesh;
  out->view = view_of(&scene->eye);
  Builder b = { .seen = &seen, .view = &out->view, .s = stream, .cy = options->rows / 2.0, .line_pixel = options->line_pixel, .water = scene->theatre == 1 ? 11 : 13, .fades = options->looks };
  colour_table(data, scene->theatre, b.table);
  stream->n = 0;

  // Ground dots first, then the ground in its painting order over them.
  // The looks draw the ground dots further out and fade them, but not at 320x200, where they cannot shrink.
  const Body *s = &scene->eye;
  const double near = scene->unlimited ? GRID_REACH * 1.2 : outside_zone(s->x, s->z) ? 0 : GRID_REACH;
  const bool fading = options->clutter_reach && !scene->classic_clutter && options->line_pixel < 1;
  const double reach = !near || scene->no_clutter ? 0 : fading ? 1.5 * options->clutter_reach : near;
  const double *grid = b.table[PALETTE_FROM + (scene->theatre == 1 ? 15 : GRID_COLOUR)]; // white over the Pacific
  for (double x = ceil((s->x - reach) / GRID) * GRID; x < s->x + reach; x += GRID) {
    for (double z = ceil((s->z - reach) / GRID) * GRID; z < s->z + reach; z += GRID) {
      const double p[3] = { x, 0, -z };
      if (options->line_pixel >= 1) { whole_dot(stream, &out->view, b.cy, p, grid); continue; }
      double size = 1, opacity = 1;
      if (fading) {
        const double away = js_hypot2(x - s->x, z - s->z), least = 2 * options->line_pixel;
        opacity = grid_opacity(x, z, away, near / 2, options->clutter_reach);
        if (opacity <= 0) continue;
        size = grid_size(away, near / 2);
        // Under two pixels of the screen it would flicker: it stays that big and gets fainter instead.
        if (size < least) { opacity *= size * size / (least * least); size = least; }
      }
      dot(stream, &out->view, p, grid, size, 0, opacity);
    }
  }
  out->clutter = (Range){ 0, end_of(stream) };
  for (int r = 0; r < mesh->nruns; r++) {
    const Run *run = &mesh->runs[r];
    for (int v = run->first; v < run->first + run->count; v += run->kind == RUN_TRIS ? 3 : run->kind == RUN_LINES ? 2 : 1) {
      if (run->kind == RUN_TRIS) triangle(&b, mesh->ground.v + (size_t)v * 7);
      else if (run->kind == RUN_LINES) line_at(&b, mesh->ground_lines.v + (size_t)v * 7, 0);
      else point_at(&b, mesh->ground_points.v + (size_t)v * 7);
    }
  }
  out->flat = (Range){ 0, end_of(stream) };

  // What throws shadows first (casters), then what does not. Cloud shapes arrive among the solid
  // triangles; they are see-through and drawn last.
  solid_triangles(&b, 0, -1, true, -1); // thrown with the casters, left out of the solid ones
  const int shown = end_of(stream);
  solid_triangles(&b, 0, 0, false, 1);
  solid_lines(&b, false, 1);
  const int grounded = end_of(stream);
  solid_triangles(&b, 0, 0, false, 0);
  solid_lines(&b, false, 0);
  const int casting = end_of(stream);
  solid_triangles(&b, 0, 1, false, -1);
  solid_lines(&b, true, -1);
  for (size_t i = 0; i < mesh->points.n; i += 7) point_at(&b, mesh->points.v + i);
  for (int i = 0; i < seen.dot_count; i++) {
    const Dot *d = &seen.dots[i];
    const double p[3] = { d->pos[0], -d->pos[1], -d->pos[2] };
    dot(stream, &out->view, p, b.table[PALETTE_FROM + d->colour], d->big ? 2 : 1, 0, 1);
  }
  out->solid = (Range){ shown, end_of(stream) - shown };
  out->casters = (Range){ out->flat.count, casting - out->flat.count };
  out->air_casters = (Range){ out->flat.count, grounded - out->flat.count };
  out->ground_casters = (Range){ grounded, casting - grounded };
  // Explosions, one quad for each run of a colour in a row: apart, as they throw no shadows.
  int first = end_of(stream);
  burst_quads(&b);
  out->bursts = (Range){ first, end_of(stream) - first };
  first = end_of(stream);
  for (size_t i = 0; i < mesh->shadows.n; i += 21) triangle(&b, mesh->shadows.v + i);
  solid_triangles(&b, FACE_SHADOW_COLOUR, -1, false, -1);
  out->shadows = (Range){ first, end_of(stream) - first };
  first = end_of(stream);
  solid_triangles(&b, FACE_CLOUD_COLOUR, -1, false, -1);
  out->clouds = (Range){ first, end_of(stream) - first };
  out->puffs = seen.puffs;
  out->puff_count = seen.puff_count;
  seen.puffs = NULL;
  visible_free(&seen);
}

void scene_free(Built *built) {
  free(built->puffs);
  memset(built, 0, sizeof *built);
}

double wall_shade(double x, double z) {
  const double edge = 32768, near = 0.25, far_shade = 0.85, far = 30000;
  const double out = fmax(fmax(fmax(x - edge, -edge - x), z - edge), -edge - z);
  return out <= 0 ? 0 : near + (far_shade - near) * fmin(1, out / far);
}

void sun_direction(const double sun[2], double out[3]) {
  const double b = sun[0] * JS_PI / 180, h = sun[1] * JS_PI / 180;
  out[0] = js_sin(b) * js_cos(h);
  out[1] = js_sin(h);
  out[2] = js_cos(b) * js_cos(h);
}

Fades fades_of(double reach) {
  Fades f = { 0 }; // the ground dots have their own, see grid_opacity
  if (reach) {
    const float edge[3] = { (float)(0.75 * reach), (float)reach, 1 };
    memcpy(f.flat, edge, sizeof edge);
    memcpy(f.objects, edge, sizeof edge);
  } else { // the land itself stays with unlimited distance
    f.objects[0] = FAR_FADE_FROM;
    f.objects[1] = FAR_FADE_TO;
  }
  return f;
}

// Clouds come out of the distance: faded in before the edge of where they are drawn (reach, to a
// cloud's middle), by half the cloud's size, so that none appears with a jump.
void cloud_fade(double reach, double size, float out[3]) {
  const double end = reach - size / 2;
  out[0] = (float)(0.6 * end);
  out[1] = (float)end;
  out[2] = 1;
}
