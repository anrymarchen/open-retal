#include "load.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "jsmath.h"
#include "text.h"

// A ball round one point becomes a small faceted one, so every picture shows it. The scale from
// size to radius is an estimate from the gaps it fills, not decoded (tools/trial/view.js).
#define BALL_SCALE (1.35 / 256)
enum { BALL_SIDES = 8, BALL_VERTS = 3 * BALL_SIDES + 2, BALL_FACES = 4 * BALL_SIDES };

// The surfaces of every reachable primitive, each once: by position, the first one wins. The landing gear's come last.
static int surfaces(const Model *m, const Face **out, int *gear) {
  int n = 0, body = 0;
  uint16_t (*keys)[MAX_CORNERS + 1] = ort_alloc((size_t)m->nops * sizeof *keys);
  for (int j = 0; j < 2 * m->nops; j++) {
    const int i = j % m->nops;
    if (j == m->nops) body = n;
    if (m->ops[i].face < 0 || m->ops[i].gear != (j >= m->nops)) continue;
    const Face *f = &m->faces[m->ops[i].face];
    uint16_t key[MAX_CORNERS + 1] = { f->n };
    if (f->n > 2) { // the same ring of corners, wherever it starts
      int at = 0;
      for (int k = 1; k < f->n; k++) if (f->v[k] < f->v[at]) at = k;
      for (int k = 0; k < f->n; k++) key[1 + k] = f->v[(at + k) % f->n];
    } else {
      for (int k = 0; k < f->n; k++) key[1 + k] = f->v[k];
      if (f->n == 2 && key[1] > key[2]) { const uint16_t t = key[1]; key[1] = key[2]; key[2] = t; }
    }
    int seen = 0;
    for (int k = 0; k < n && !seen; k++) seen = !memcmp(keys[k], key, sizeof key);
    if (seen) continue;
    memcpy(keys[n], key, sizeof key);
    out[n++] = f;
  }
  *gear = n - body;
  return n;
}

static MeshModel solid_model(const Model *m, const uint8_t face_colours[34][2]) {
  const Face **source = ort_alloc((size_t)m->nops * sizeof *source);
  int gear, balls = 0;
  const int count = surfaces(m, source, &gear);
  for (int i = 0; i < count; i++) balls += source[i]->size != 0;
  double (*verts)[3] = ort_alloc((size_t)(m->nv + balls * BALL_VERTS) * sizeof *verts);
  MeshFace *faces = ort_alloc((size_t)(count + balls * BALL_FACES) * sizeof *faces);
  int nv = m->nv, nf = 0;
  for (int i = 0; i < m->nv; i++) for (int k = 0; k < 3; k++) verts[i][k] = m->verts[i][k];
  for (int s = 0; s < count; s++) {
    const Face *f = source[s];
    int colour = -1;
    if (f->size) for (int c = 33; c >= 0; c--) if (face_colours[c][0] == (f->c & 15) && face_colours[c][1] == (f->c & 15)) colour = c;
    if (colour < 0) { faces[nf++] = (MeshFace){ f->n, f->v, f->c }; continue; }
    const double x = m->verts[f->v[0]][0], y = m->verts[f->v[0]][1], z = m->verts[f->v[0]][2];
    const double r = f->size * BALL_SCALE;
    const int first = nv, N = BALL_SIDES;
    static const double tilts[3] = { -0.25, 0, 0.25 }; // rings, upper first (y is down)
    for (int ring = 0; ring < 3; ring++) for (int i = 0; i < N; i++) {
      const double a = ((double)i / N) * 2 * JS_PI, t = tilts[ring] * JS_PI;
      verts[nv][0] = js_round(x + r * js_cos(t) * js_cos(a));
      verts[nv][1] = js_round(y + r * js_sin(t));
      verts[nv][2] = js_round(z + r * js_cos(t) * js_sin(a));
      nv++;
    }
    const int top = nv, bottom = nv + 1;
    verts[top][0] = x; verts[top][1] = js_round(y - r); verts[top][2] = z;
    verts[bottom][0] = x; verts[bottom][1] = js_round(y + r); verts[bottom][2] = z;
    nv += 2;
    for (int i = 0; i < N; i++) {
#define AT(ring, k) (first + (ring) * N + ((k) % N))
      uint16_t *v = ort_alloc(14 * sizeof *v);
      v[0] = (uint16_t)top; v[1] = (uint16_t)AT(0, i); v[2] = (uint16_t)AT(0, i + 1);
      v[3] = (uint16_t)bottom; v[4] = (uint16_t)AT(2, i + 1); v[5] = (uint16_t)AT(2, i);
      faces[nf++] = (MeshFace){ 3, v, colour };
      faces[nf++] = (MeshFace){ 3, v + 3, colour };
      for (int ring = 0; ring < 2; ring++) {
        uint16_t *q = v + 6 + 4 * ring;
        q[0] = (uint16_t)AT(ring, i); q[1] = (uint16_t)AT(ring + 1, i); q[2] = (uint16_t)AT(ring + 1, i + 1); q[3] = (uint16_t)AT(ring, i + 1);
        faces[nf++] = (MeshFace){ 4, q, colour };
      }
#undef AT
    }
  }
  return (MeshModel){ (const double (*)[3])verts, nv, faces, nf - gear, gear, gear ? nf - gear : 0 }; // no ball is part of a gear
}

// The player's plane with the gear partly or all the way out. The original knows only in and out.
static Object with_gear(ClassicData *data, const Object *plane, int step) {
  Object out = *plane;
  for (int i = 0; i < OBJECT_LEVELS; i++) {
    if (plane->levels[i].model < 0 || !data->models[plane->levels[i].model].gear) continue;
    MeshModel m = data->models[plane->levels[i].model];
    double (*verts)[3] = ort_alloc((size_t)m.nv * sizeof *verts);
    memcpy(verts, m.verts, (size_t)m.nv * sizeof *verts);
    bool *own = ort_alloc((size_t)m.nv * sizeof *own); // y is down: the highest is where it hangs
    double top = INFINITY;
    for (int f = m.nf; f < m.nf + m.gear; f++) for (int k = 0; k < m.faces[f].n; k++) {
      const int v = m.faces[f].v[k];
      own[v] = true;
      if (verts[v][1] < top) top = verts[v][1];
    }
    for (int f = 0; f < m.nf; f++) for (int k = 0; k < m.faces[f].n; k++) own[m.faces[f].v[k]] = false; // the body stays
    for (int v = 0; v < m.nv; v++) if (own[v]) verts[v][1] = top + (verts[v][1] - top) * step / GEAR_STEPS;
    free(own);
    m.verts = (const double (*)[3])verts;
    m.loose = m.nf;
    m.nf += m.gear;
    if (data->model_count >= data->model_cap) ort_fail("more models than room for");
    data->models[data->model_count] = m;
    out.levels[i].model = data->model_count++;
  }
  return out;
}

static Object object(ClassicData *data, const RawObject *o) {
  Object out = { o->code, o->points, o->strength, o->wreck, { o->size[0], o->size[1], o->size[2] }, { { 0 } } };
  for (int i = 0; i < OBJECT_LEVELS; i++) {
    const RawLevel *l = &o->levels[i];
    if (!l->model || !l->model->nf) { out.levels[i] = (Level){ l->distance, -1, l->model ? 0 : l->dot }; continue; }
    if (data->model_count >= data->model_cap) ort_fail("more models than room for");
    data->models[data->model_count] = solid_model(l->model, data->face_colours);
    out.levels[i] = (Level){ l->distance, data->model_count++, 0 };
  }
  return out;
}

static Objects objects(ClassicData *data, const RawObject *from, int count) {
  Objects out = { ort_alloc((size_t)count * sizeof *out.items), count };
  for (int i = 0; i < count; i++) out.items[i] = object(data, &from[i]);
  return out;
}

// ---- Our own shadows ------------------------------------------------------
// Each shape comes twice: upright in the air, only to throw a shadow where the look has a sun low
// enough for that, and flat on the ground in the shadow shade where it has not. They are drawn
// larger than life, to be seen. The plane's flat one is the original's.
enum { SHAPE_POINTS = 32, SHAPE_OUTLINES = 6 };
typedef struct { int n; double p[10][2]; } Outline; // [across, along]

static int shape(ClassicData *data, const Outline *outlines, int count, int ground, int upright, int colour) {
  double (*verts)[3] = ort_alloc(SHAPE_POINTS * sizeof *verts);
  MeshFace *faces = ort_alloc(SHAPE_POINTS * sizeof *faces);
  int nv = 0, nf = 0;
  for (int o = 0; o < count; o++) {
    const int first = nv;
    for (int i = 0; i < outlines[o].n; i++, nv++) {
      const double a = outlines[o].p[i][0], b = outlines[o].p[i][1];
      verts[nv][0] = a;
      verts[nv][1] = upright && !ground ? b : 0;
      verts[nv][2] = !upright ? b : ground ? -b : 0;
    }
    for (int i = 1; i + 1 < outlines[o].n; i++) {
      uint16_t *v = ort_alloc(3 * sizeof *v);
      v[0] = (uint16_t)first; v[1] = (uint16_t)(first + i); v[2] = (uint16_t)(first + i + 1);
      faces[nf++] = (MeshFace){ 3, v, colour };
    }
  }
  if (data->model_count >= data->model_cap) ort_fail("more models than room for");
  data->models[data->model_count] = (MeshModel){ (const double (*)[3])verts, nv, faces, nf, 0, 0 };
  return data->model_count++;
}

static Outline limb(double x0, double y0, double x1, double y1, double w) {
  return (Outline){ 4, { { x0 - w, y0 }, { x0 + w, y0 }, { x1 + w, y1 }, { x1 - w, y1 } } };
}

static void own_shadows(ClassicData *data, const Library *player) {
  if (player->count < 2) ort_fail("the player's library has no shadow");
  data->plane_shadow = object(data, &player->objects[1]).levels[OBJECT_LEVELS - 1].model;
  const int body_model = data->plane.levels[OBJECT_LEVELS - 1].model;
  if (data->plane_shadow < 0 || body_model < 0) ort_fail("the player's plane has no model");
  const int shade = data->models[data->plane_shadow].faces[0].c, body = data->models[body_model].faces[0].c;
  Outline canopy = { 10, { { 0 } } };
  for (int i = 0; i < 10; i++) {
    canopy.p[i][0] = 4.5 * js_cos(i * JS_PI / 5);
    canopy.p[i][1] = 4.5 * js_sin(i * JS_PI / 5);
  }
  // A hanging figure, down from the eye: arms up to the straps, head, body, legs apart.
  const Outline figure[SHAPE_OUTLINES] = {
    { 4, { { 0, -0.7 }, { 0.4, -0.3 }, { 0, 0.1 }, { -0.4, -0.3 } } },
    limb(-1.3, -1.2, -0.5, 0.3, 0.26), limb(1.3, -1.2, 0.5, 0.3, 0.26),
    { 4, { { -0.65, 0.1 }, { 0.65, 0.1 }, { 0.4, 1.3 }, { -0.4, 1.3 } } },
    limb(-0.3, 1.2, -0.6, 2.6, 0.3), limb(0.3, 1.2, 0.6, 2.6, 0.3),
  };
  data->canopy_air = shape(data, &canopy, 1, 0, 0, body);
  data->canopy_ground = shape(data, &canopy, 1, 1, 0, shade);
  // The canopy lies flat in the air and on the ground; the figure stands in the air.
  data->pilot_air = shape(data, figure, SHAPE_OUTLINES, 0, 1, body);
  data->pilot_ground = shape(data, figure, SHAPE_OUTLINES, 1, 1, shade);
}

// ---- Art ---------------------------------------------------------------------
static Bytes planar(const Game *game, int archive, int index) {
  const Bytes d = retal_resource(game, archive, index);
  const int rows = (int)(d.size >> 2);
  return (Bytes){ retal_decode_planar(d, 8, rows, 0), 8 * (size_t)rows };
}

// A rectangle of a sheet of pixels.
static Sprite cut(Bytes sheet, size_t stride, size_t from, int w, int h) {
  uint8_t *px = ort_alloc((size_t)w * (size_t)h);
  for (int y = 0; y < h; y++) {
    ort_need(sheet.size, from + (size_t)y * stride, (size_t)w, "picture");
    memcpy(px + y * w, sheet.data + from + (size_t)y * stride, (size_t)w);
  }
  return (Sprite){ w, h, px };
}

// ---- X.EXE -------------------------------------------------------------------
static long search(Bytes img, const uint8_t *bytes, size_t n, size_t from) {
  for (size_t i = from; i + n <= img.size; i++) if (!memcmp(img.data + i, bytes, n)) return (long)i;
  return -1;
}

// The 3x5 font sits in the program, five bytes a glyph with the row twice in
// each byte. Found by the shapes of "01" (digits) and "AB" (letters).
static void find_font(Bytes img, Font *font) {
  static const uint8_t digit_shape[10] = { 0xee, 0xaa, 0xaa, 0xaa, 0xee, 0xcc, 0x44, 0x44, 0x44, 0xee };
  static const uint8_t letter_shape[10] = { 0xee, 0xaa, 0xee, 0xaa, 0xaa, 0xcc, 0xaa, 0xcc, 0xaa, 0xcc };
  const long digits = search(img, digit_shape, 10, 0), letters = search(img, letter_shape, 10, 0);
  if (digits < 0) ort_fail("font digits not found");
  if (letters < 0) ort_fail("font letters not found");
  memset(font, 0, sizeof *font);
  for (int c = 0x20; c < 0x3e; c++) {
    const long from = digits + 5 * (c - 0x30);
    for (int r = 0; r < FONT_ROWS; r++) if (from + r >= 0 && (size_t)(from + r) < img.size) font->rows[c][r] = img.data[from + r] >> 5;
    font->has[c] = 1;
  }
  for (int c = 0; c < 26; c++) {
    ort_need(img.size, (size_t)letters + 5 * (size_t)c, 5, "font");
    for (int r = 0; r < FONT_ROWS; r++) font->rows[65 + c][r] = img.data[letters + 5 * c + r] >> 5;
    font->has[65 + c] = 1;
  }
}

// The weapon names as the HUD and the weapons page write them: two lists in the program, each
// name ending in its last letter plus 128. Found by the second name and the fifth.
static void name_list(Bytes img, const char *fifth, char out[11][16]) {
  static const uint8_t second[6] = { 'A', 'M', 'R', 'A', 'A', 0xcd };
  for (long at = -1; (at = search(img, second, sizeof second, (size_t)(at + 1))) >= 0;) {
    memset(out, 0, 11 * 16);
    int count = 1, length = 0;
    for (long p = at - 5; count <= 11 && p < (long)img.size; p++) {
      const uint8_t c = p < 0 ? 0 : img.data[p];
      if (c >= 32 && count <= 11 && length < 15) out[count - 1][length++] = (char)(c & 127);
      if (c >= 128) { count++; length = 0; }
    }
    if (!strncmp(out[4], fifth, strlen(fifth))) return;
  }
  ort_fail("weapon names (%s) not found", fifth);
}

static void find_names(Bytes img, Names *names) {
  char hud[11][16], panel[11][16];
  name_list(img, "BACK", hud);
  name_list(img, "B-", panel);
  memcpy(names->hud, hud, sizeof names->hud);
  memcpy(names->panel, panel, 9 * sizeof panel[0]);
  memcpy(names->panel[9], panel[10], sizeof panel[0]); // the panel list has FUEL before the cannon
}

// Explosion sizes: offset of the first frame, bytes a frame, half width, half height; and the
// sprites' place in their segment, from the instruction that loads them there.
static size_t operand(Bytes img, const int *pattern, size_t n, size_t skip) {
  for (size_t i = 0; i + n <= img.size; i++) {
    size_t k = 0;
    while (k < n && (pattern[k] < 0 || img.data[i + k] == pattern[k])) k++;
    if (k == n) { ort_need(img.size, i + skip, 2, "operand"); return rd16(img.data + i + skip); }
  }
  ort_fail("explosion table not found in X.EXE");
}

static void load_explosions(ClassicData *data, const Game *game) {
  // The same offset into X.EXE as the combat rules use.
  ort_need(game->exe.size, 512, 0, "X.EXE");
  const Bytes img = { game->exe.data + 512, game->exe.size - 512 };
  const int sizes_at[] = { 0xbe, -1, -1, 0x80, 0xfd, 0x09, 0x72 };
  const size_t sizes = operand(img, sizes_at, 7, 1);
  const int segment_at[] = { 0x8b, 0xf1, 0x8b, 0xd3, 0x8e, 0x06, -1, -1 };
  const size_t segment = operand(img, segment_at, 8, 6);
  const int sheet_code[] = { 0x8e, 0x06, (int)(segment & 0xff), (int)(segment >> 8), 0xba, -1, -1 };
  const long sheet_at = (long)operand(img, sheet_code, 7, 5);
  const Bytes sheet = retal_resource(game, 0, 14);
  for (int i = 0; i < EXPLOSION_SIZES; i++) {
    const size_t at = sizes + 6 * (size_t)i;
    ort_need(img.size, at, 6, "explosion sizes");
    const long offset = (long)rd16(img.data + at) - sheet_at, step = rd16(img.data + at + 2);
    const int w = 2 * img.data[at + 4], h = 2 * img.data[at + 5];
    for (int f = 0; f < EXPLOSION_FRAMES; f++) {
      if (offset + step * f < 0) ort_fail("explosion picture before the sheet");
      data->explosions[i][f] = (Sprite){ w, h, retal_decode_planar(sheet, w, h, (size_t)(offset + step * f)) };
    }
  }
}

// The next surface edge from corner a that no other surface of the body shares; false when there is none.
static bool open_edge(const MeshModel *m, int a, int *face, int *b) {
  for (int f = *face + 1; f < m->nf; f++) {
    const MeshFace *at = &m->faces[f];
    for (int k = 0; at->n > 2 && k < at->n; k++) {
      const int to = at->v[(k + 1) % at->n];
      if (at->v[k] != a) continue;
      bool shared = false;
      for (int g = 0; g < m->nf && !shared; g++) {
        const MeshFace *o = &m->faces[g];
        for (int j = 0; g != f && o->n > 2 && j < o->n; j++) {
          const int x = o->v[j], y = o->v[(j + 1) % o->n];
          if ((x == a && y == to) || (x == to && y == a)) shared = true;
        }
      }
      if (!shared) { *face = f; *b = to; return true; }
    }
  }
  return false;
}

// The F-29's back runs straight to the tail where its sides bend, which leaves a sliver open on either side. Too thin for 320x200, at
// full resolution one sees through it. Closes every hole of three edges, in the colour of the surface at the second: for the F-29 that is its side.
static void close_slivers(ClassicData *data, const Object *plane) {
  const int at = plane->levels[OBJECT_LEVELS - 1].model;
  if (at < 0) return;
  MeshModel *m = &data->models[at];
  MeshFace added[8];
  int n = 0;
  for (int a = 0; a < m->nv; a++) {
    for (int f = -1, b; n < 8 && open_edge(m, a, &f, &b);) {
      for (int g = -1, c; n < 8 && open_edge(m, b, &g, &c);) {
        for (int h = -1, d; n < 8 && open_edge(m, c, &h, &d);) {
          if (d != a || a > b || a > c || f == g || g == h || f == h) continue; // each hole once, from its lowest corner
          uint16_t *v = ort_alloc(3 * sizeof *v);
          v[0] = (uint16_t)a; v[1] = (uint16_t)c; v[2] = (uint16_t)b; // the other way round than its neighbours
          added[n++] = (MeshFace){ 3, v, m->faces[g].c };
        }
      }
    }
  }
  MeshFace *faces = ort_alloc((size_t)(m->nf + n + m->gear) * sizeof *faces);
  memcpy(faces, m->faces, (size_t)m->nf * sizeof *faces);
  memcpy(faces + m->nf, added, (size_t)n * sizeof *faces);
  memcpy(faces + m->nf + n, m->faces + m->nf, (size_t)m->gear * sizeof *faces); // the gear stays last
  m->faces = faces;
  m->nf += n;
}

void classic_choose_plane(ClassicData *data, int plane) {
  data->plane = data->own[plane].plane;
  memcpy(data->plane_gear, data->own[plane].gear, sizeof data->plane_gear);
  data->plane_shadow = data->own[plane].shadow;
}

void load_classic(ClassicData *data, const Game *game) {
  memset(data, 0, sizeof *data);
  world_load(&data->world, game);
  memcpy(data->face_colours, game->face_colours, sizeof data->face_colours);
  const World *w = &data->world;
  const Library player = world_parse_library(retal_resource(game, 1, 8), "RETAL.01 #8");
  const Library wrecks = world_parse_library(retal_resource(game, 1, 11), "RETAL.01 #11");
  if (player.count < 18) ort_fail("the player's library has only %d objects", player.count);
  data->model_cap = OBJECT_LEVELS * (w->scenery.count + w->units.count + wrecks.count + player.count + 4 + 2 * GEAR_STEPS);
  data->models = ort_alloc((size_t)data->model_cap * sizeof *data->models);
  data->scenery = objects(data, w->scenery.objects, w->scenery.count);
  data->cloud = object(data, &player.objects[4]);
  data->wrecks = objects(data, wrecks.objects, wrecks.count);
  // Object 8 + i of the player library is weapon i; 5 and 6 are the chaff and the flare.
  data->weapons = objects(data, player.objects + 8, 10);
  data->decoys = objects(data, player.objects + 5, 2);
  load_explosions(data, game);
  data->plane = object(data, &player.objects[0]); // the player's own, seen falling after ejecting
  for (int i = 0; i < GEAR_STEPS; i++) data->plane_gear[i] = with_gear(data, &data->plane, i + 1);
  own_shadows(data, &player);
  data->units = objects(data, w->units.objects, w->units.count);
  // The quick mission's enemy: the aircraft of the unit library with type code 52h.
  int enemy = -1;
  for (int i = w->units.count - 1; i >= 0; i--) if (w->units.objects[i].code == 0x52) enemy = i;
  if (enemy < 0) ort_fail("no enemy aircraft in the unit library");
  data->aircraft = data->units.items[enemy];
  data->bomber = data->aircraft;
  for (int i = 0; i < w->units.count; i++) if (w->units.objects[i].code == 0x53) data->bomber = data->units.items[i];

  const Object *enemies[2] = { &data->aircraft, &data->bomber };
  for (int i = 0; i < 2; i++) {
    const int model = enemies[i]->levels[OBJECT_LEVELS - 1].model;
    if (model >= 0) breaks_make(&data->breaks[i], &data->models[model]);
  }
  data->scorch = -1;
  for (int i = 0; i < data->wrecks.count && data->scorch < 0; i++) if (data->wrecks.items[i].code == 0xff99) data->scorch = i;
  if (data->scorch >= 0) {
    const int model = data->wrecks.items[data->scorch].levels[OBJECT_LEVELS - 1].model;
    if (model >= 0) data->foam = breaks_foam(&data->models[model]);
  }

  // EF0B: the F-22 is objects 0 and 1, itself and its shadow, the F-29 2 and 3.
  data->own[0].plane = data->plane;
  memcpy(data->own[0].gear, data->plane_gear, sizeof data->plane_gear);
  data->own[0].shadow = data->plane_shadow;
  data->own[1].plane = object(data, &player.objects[2]);
  close_slivers(data, &data->own[1].plane);
  for (int i = 0; i < GEAR_STEPS; i++) data->own[1].gear[i] = with_gear(data, &data->own[1].plane, i + 1);
  data->own[1].shadow = object(data, &player.objects[3]).levels[OBJECT_LEVELS - 1].model;
  if (data->own[1].shadow < 0 || data->own[1].plane.levels[OBJECT_LEVELS - 1].model < 0) ort_fail("the second plane has no model");
  for (int i = 0; i < 2; i++) breaks_plates(&data->breaks[2 + i], &data->models[data->own[i].plane.levels[OBJECT_LEVELS - 1].model]);

  find_names(game->img, &data->names);
  text_load(game->img, &data->text);
  find_font(game->img, &data->font);
  for (int t = 0; t < THEATRE_COUNT; t++) data->palettes[t] = retal_flight_palette(game->img, t);

  const Bytes panel = planar(game, 0, 8), screens = planar(game, 0, 9), effects = planar(game, 0, 14), hud = planar(game, 0, 13);
  data->cockpit = cut(panel, 320, 0, 320, 88);
  data->sides[0] = cut(panel, 320, 0x3700 * 2, 320, 92); // offsets and rows at A7B7 and A803
  data->sides[1] = cut(panel, 320, 0x7080 * 2, 320, 48);
  data->sides[2] = cut(panel, 320, 0x8e80 * 2, 320, 48);
  data->screens = cut(screens, 64, 0, 64, 416);        // pages of the small screens
  // Offsets of the list at B1D6: a byte of the file is two pixels.
  const Bytes frames = planar(game, 0, 11);
  data->warning_frames[0] = cut(frames, 16, 0x2208 * 2, 16, 11);
  data->warning_frames[1] = cut(frames, 16, 0x21b0 * 2, 16, 11);
  data->device_frames[0] = cut(frames, 24, 0x212c * 2, 24, 11);
  data->device_frames[1] = cut(frames, 24, 0x20a8 * 2, 24, 11);
  data->run[0] = cut(frames, 24, 0x2018 * 2, 24, 12);
  data->run[1] = cut(frames, 24, 0x1f88 * 2, 24, 12);
  data->arm[0] = cut(panel, 32, 0xb740 * 2, 32, 12);
  data->arm[1] = cut(panel, 32, 0xb680 * 2, 32, 12);
  data->lamp_letters = retal_resource(game, 0, 12);
  ort_need(data->lamp_letters.size, 0, 0x1c0, "lamps");
  data->eject = cut(panel, 64, 1472 * 64, 64, 10);     // EJECT, shown on the screens when armed
  for (int t = 0; t < THEATRE_COUNT; t++) {
    const Bytes map = planar(game, 1, t);
    uint8_t *px = ort_alloc(144 * 320);
    data->map_bytes[t] = map.size < 144 * 320 ? map.size : 144 * 320;
    memcpy(px, map.data, data->map_bytes[t]);
    data->maps[t] = (Sprite){ 144, 320, px };
  }
  data->corner_left = cut(effects, 8, 696, 8, 9);      // HUD frame pieces
  data->corner_right = cut(effects, 8, 768, 8, 9);
  data->hud_bar = cut(hud, 144, 27488, 144, 8);
  data->arch[0] = cut(hud, 144, 0, 144, 33);           // AA4D
  data->arch[1] = cut(hud, 192, 0x948 * 2, 192, 31);
  data->arch[2] = cut(hud, 240, 0x14e8 * 2, 240, 42);
  data->canopy = cut(hud, 80, 358 * 80, 80, 43);       // the parachute
  // The pilot follows that sheet in memory, so starts the next one (the list at AA2C).
  data->pilot = cut(effects, 24, 0, 24, 29);
}

bool load_classic_checked(ClassicData *data, const Game *game, char *error, size_t error_size) {
  jmp_buf jump;
  if (!ORT_TRY(jump)) {
    ORT_END();
    snprintf(error, error_size, "The game files are another version of the original game, or damaged; this port cannot read them. (%s)", ort_message);
    return false;
  }
  load_classic(data, game);
  ORT_END();
  return true;
}
