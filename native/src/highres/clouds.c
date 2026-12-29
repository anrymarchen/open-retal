// Soft clouds: the outline picture and the sheets of src/highres/soft.js. The page lets the
// browser's canvas fill the outline and blur it; here the same is worked out: the covered part of
// every pixel, then a Gaussian blur of the same width.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "highres.h"

enum { SIDE = OUTLINE_SIZE, SUB = 8 }; // SUB: samples a pixel, each way
static const double PAD = 1.35;        // the sheet reaches past the outline, for the soft edge
static const double BLUR = 13;         // the canvas filter's blur(13px): its standard deviation

typedef struct { double x, y; } Point;

// Marks the samples inside a polygon (nonzero winding).
static void fill(uint8_t *mask, const Point *p, int n) {
  for (int row = 0; row < SIDE * SUB; row++) {
    const double y = (row + 0.5) / SUB;
    double at[32];
    int dir[32], count = 0;
    for (int i = 0; i < n && count < 32; i++) {
      const Point a = p[i], b = p[(i + 1) % n];
      if ((a.y <= y) == (b.y <= y)) continue;
      at[count] = a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y);
      dir[count++] = b.y > a.y ? 1 : -1;
    }
    for (int i = 1; i < count; i++) {
      const double x = at[i];
      const int d = dir[i];
      int k = i;
      for (; k > 0 && at[k - 1] > x; k--) { at[k] = at[k - 1]; dir[k] = dir[k - 1]; }
      at[k] = x;
      dir[k] = d;
    }
    int winding = 0;
    for (int i = 0; i + 1 < count; i++) {
      winding += dir[i];
      if (!winding) continue;
      const int from = (int)fmax(0, ceil(at[i] * SUB - 0.5)), to = (int)fmin(SIDE * SUB, ceil(at[i + 1] * SUB - 0.5));
      if (to > from) memset(mask + (size_t)row * SIDE * SUB + from, 1, (size_t)(to - from));
    }
  }
}

void cloud_outline(const MeshModel *model, uint8_t *rgba, double half[2]) {
  double most[2] = { 0, 0 };
  for (int i = 0; i < model->nv; i++) {
    most[0] = fmax(most[0], fabs(model->verts[i][0]));
    most[1] = fmax(most[1], fabs(model->verts[i][2]));
  }
  half[0] = most[0] * PAD;
  half[1] = most[1] * PAD;

  uint8_t *mask = calloc((size_t)SIDE * SUB, (size_t)SIDE * SUB);
  float *cover = calloc(SIDE * SIDE, sizeof *cover), *blurred = calloc(SIDE * SIDE, sizeof *blurred);
  if (!mask || !cover || !blurred) ort_fail("out of memory");
  for (int f = 0; f < model->nf; f++) {
    const MeshFace *face = &model->faces[f];
    if (face->n < 3 || face->n > 16) continue;
    Point p[16];
    double turn = 0;
    for (int i = 0; i < face->n; i++) {
      const double *v = model->verts[face->v[i]];
      p[i] = (Point){ 128 + 128 * v[0] / half[0], 128 + 128 * v[2] / half[1] };
    }
    for (int i = 0; i < face->n; i++) {
      const Point a = p[i], b = p[(i + 1) % face->n];
      turn += a.x * b.y - b.x * a.y;
    }
    // The same way round for every face, so that faces seen twice do not undo each other.
    if (turn < 0) for (int i = 0; i < face->n / 2; i++) {
      const Point t = p[i];
      p[i] = p[face->n - 1 - i];
      p[face->n - 1 - i] = t;
    }
    fill(mask, p, face->n);
  }
  for (size_t y = 0; y < (size_t)SIDE * SUB; y++)
    for (size_t x = 0; x < (size_t)SIDE * SUB; x++) cover[(y / SUB) * SIDE + x / SUB] += (float)mask[y * SIDE * SUB + x] / (float)(SUB * SUB);

  const int reach = (int)ceil(3 * BLUR);
  float kernel[128], sum = 0;
  for (int i = -reach; i <= reach; i++) sum += kernel[i + reach] = (float)exp(-i * i / (2 * BLUR * BLUR));
  for (int i = 0; i <= 2 * reach; i++) kernel[i] /= sum;
  // Across, then down. Outside the canvas the shape is empty.
  for (int y = 0; y < SIDE; y++)
    for (int x = 0; x < SIDE; x++) {
      float v = 0;
      for (int i = -reach; i <= reach; i++) if (x + i >= 0 && x + i < SIDE) v += kernel[i + reach] * cover[y * SIDE + x + i];
      blurred[y * SIDE + x] = v;
    }
  for (int y = 0; y < SIDE; y++)
    for (int x = 0; x < SIDE; x++) {
      float v = 0;
      for (int i = -reach; i <= reach; i++) if (y + i >= 0 && y + i < SIDE) v += kernel[i + reach] * blurred[(y + i) * SIDE + x];
      const uint8_t g = (uint8_t)(fminf(1, v) * 255 + 0.5f);
      uint8_t *o = rgba + 4 * (y * SIDE + x);
      o[0] = o[1] = o[2] = g;
      o[3] = 255;
    }
  free(mask);
  free(cover);
  free(blurred);
}

void cloud_sheets(const double (*places)[4], int count, const double half[2], float *out) {
  static const int CORNERS[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
  for (int i = 0; i < count; i++) {
    const double *p = places[i];
    const double seed = fmod(p[3], 20000);
    for (int c = 0; c < 6; c++, out += 6) {
      const int u = CORNERS[c][0], v = CORNERS[c][1];
      out[0] = (float)(p[0] + (2 * u - 1) * half[0]);
      out[1] = (float)p[1];
      out[2] = (float)(p[2] + (2 * v - 1) * half[1]);
      out[3] = (float)u;
      out[4] = (float)v;
      out[5] = (float)seed;
    }
  }
}
