#include "retal.h"

#include <stdlib.h>
#include <string.h>

enum { MAX_FILE = 16 << 20 };

Bytes retal_load_image(Bytes exe) {
  if (exe.size < 32 || exe.data[0] != 'M' || exe.data[1] != 'Z') ort_fail("X.EXE: not an MZ program");
  const size_t header = (size_t)rd16(exe.data + 8) * 16;
  ort_need(exe.size, header, 1, "X.EXE header");
  return (Bytes){ exe.data + header, exe.size - header };
}

// The position of a byte pattern, -1 meaning any byte.
static size_t find(Bytes img, const int *pattern, size_t n, const char *what) {
  for (size_t i = 0; i + n <= img.size; i++) {
    size_t k = 0;
    while (k < n && (pattern[k] < 0 || img.data[i + k] == pattern[k])) k++;
    if (k == n) return i;
  }
  ort_fail("X.EXE: %s not found", what);
}
#define FIND(img, what, ...) find(img, (const int[]){ __VA_ARGS__ }, sizeof((const int[]){ __VA_ARGS__ }) / sizeof(int), what)

// The first address of each stretch that moved as one, and by how much.
size_t retal_at(Bytes img, size_t at) {
  static const uint8_t loader[] = { 0xbf, 0x7a, 0x6a, 0x8b, 0xf7, 0x03, 0xf0, 0xb9 };
  static const struct { uint16_t from; int16_t moved; } MARCH_1991[] = {
    { 0x4600, -195 }, { 0x49b2, -252 }, { 0x4ec0, -251 }, { 0x5bc9, -248 }, { 0x6969, -202 }, { 0x71e5, 18 }, { 0x7477, -202 }, { 0x7482, -846 }, { 0x7569, -202 }, { 0x7f1c, -206 },
    { 0x96de, -275 }, { 0xa298, -274 }, { 0xb461, -295 }, { 0xb485, -297 }, { 0xd7c6, -291 }, { 0xd7d3, -290 }, { 0xd7e0, -292 },
    { 0xf28b, -322 }, { 0xf500, -341 }, { 0xf7c0, -345 }, { 0xf7f0, -346 }, { 0xf8fe, -363 } };
  if (img.size < 0x6a38 + sizeof loader || memcmp(img.data + 0x6a38, loader, sizeof loader)) return at;
  int moved = 0;
  for (size_t i = 0; i < sizeof MARCH_1991 / sizeof MARCH_1991[0] && MARCH_1991[i].from <= at; i++) moved = MARCH_1991[i].moved;
  return (size_t)((long)at + moved);
}

// The directory is a run of 4-byte entries (24-bit offset, type) that starts
// at offset 0 and ends with a sentinel equal to the archive's size.
int retal_find_directory(Bytes img, size_t file_size, Entry **entries) {
  const uint8_t *d = img.data;
  for (size_t end = 4; end + 4 <= img.size; end++) {
    if (rd24(d + end) != file_size) continue;
    size_t at = end;
    while (at >= 4 && rd24(d + at - 4) < rd24(d + at)) at -= 4;
    if (rd24(d + at) != 0 || end - at < 8) continue;
    const int count = (int)((end - at + 3) / 4);
    *entries = ort_alloc((size_t)count * sizeof **entries);
    for (int i = 0; i < count; i++) {
      const size_t p = at + 4 * (size_t)i;
      ort_need(img.size, p, 8, "directory");
      (*entries)[i] = (Entry){ rd24(d + p), d[p + 3], (int32_t)rd24(d + p + 4) - (int32_t)rd24(d + p) };
    }
    return count;
  }
  ort_fail("no directory in X.EXE ends at file size %zu", file_size);
}

// RLE, escape 0x26: 26 00 = literal 26; 26 n v = (n&7F)+2 times v;
// 26 n with bit 7 set = that many copies of the last run value.
Bytes retal_decompress(const uint8_t *src, size_t size, size_t limit) {
  size_t cap = 4096, n = 0;
  uint8_t *out = ort_alloc(cap), last = 0;
  for (size_t i = 0; i < size;) {
    uint8_t value = src[i++];
    size_t count = 1;
    if (value == 0x26) {
      if (i >= size) ort_fail("RLE: data ends after escape byte");
      const uint8_t k = src[i++];
      if (k != 0) {
        count = (size_t)(k & 0x7f) + 2;
        if (!(k & 0x80)) {
          if (i >= size) ort_fail("RLE: data ends before run value");
          last = src[i++];
        }
        value = last;
      }
    }
    if (n + count > limit) ort_fail("RLE: output exceeds %zu bytes", limit);
    if (n + count > cap) {
      while (n + count > cap) cap *= 2;
      uint8_t *bigger = realloc(out, cap);
      if (!bigger) ort_fail("out of memory");
      out = bigger;
    }
    memset(out + n, value, count);
    n += count;
  }
  return (Bytes){ out, n };
}

uint8_t *retal_decode_planar(Bytes data, int width, int height, size_t offset) {
  if (width % 8 || width <= 0 || height <= 0) ort_fail("image: bad size %dx%d", width, height);
  ort_need(data.size, offset, (size_t)(width / 2) * (size_t)height, "image");
  const size_t total = (size_t)width * (size_t)height;
  uint8_t *px = ort_alloc(total);
  for (size_t i = 0; i < total; i++) {
    const size_t group = offset + (i >> 3) * 4;
    const int bit = 7 - (int)(i & 7);
    for (int plane = 0; plane < 4; plane++) px[i] |= (uint8_t)(((data.data[group + (size_t)plane] >> bit) & 1) << plane);
  }
  return px;
}

// Palettes: 64 bytes each (16 x RGB, then 16 EGA numbers), numbered from 1.
static size_t palette_table(Bytes img) {
  const size_t code = FIND(img, "palette loader", 0xbf, -1, -1, 0x8b, 0xf7, 0x03, 0xf0, 0xb9, 0x20, 0x00);
  return rd16(img.data + code + 1);
}

Palette retal_palette(Bytes img, int n) {
  const size_t at = palette_table(img) + 64 * (size_t)n;
  ort_need(img.size, at, 64, "palette");
  Palette p;
  memcpy(p.rgb, img.data + at, sizeof p.rgb);
  return p;
}

// The flight palette is a base palette plus 3 colours per theatre.
Palette retal_flight_palette(Bytes img, int theatre) {
  const size_t at = FIND(img, "flight palette code",
    0xb0, 0x14, 0xf6, 0x26, -1, -1, 0xbe, -1, -1, 0x03, 0xf0, 0xbd, -1, -1, 0xb9, -1, 0x00, 0xba);
  ort_need(img.size, at, 20, "flight palette code");
  const size_t colours = (size_t)rd16(img.data + at + 7) + 20 * (size_t)theatre;
  const size_t slots = rd16(img.data + at + 12);
  const int count = img.data[at + 15];
  const long from = (long)rd16(img.data + at + 18) - (long)palette_table(img);
  if (from % 64 || from / 64 < 1 || from / 64 > 16) ort_fail("flight palette: bad base palette");
  Palette out = retal_palette(img, (int)(from / 64));
  for (int k = 0; k < count; k++) {
    ort_need(img.size, colours + 4 * (size_t)k, 4, "theatre colour");
    ort_need(img.size, slots + (size_t)k, 1, "theatre slot");
    const uint8_t slot = img.data[slots + (size_t)k];
    if (slot < 16) memcpy(out.rgb[slot], img.data + colours + 4 * (size_t)k, 3);
  }
  return out;
}

// Face colour byte -> pair of palette indices (a two-colour dither).
static void find_face_colours(Bytes img, uint8_t out[34][2]) {
  static const uint8_t expect[10] = { 0x0d, 0x0d, 0x09, 0x09, 0x0b, 0x0b, 0x08, 0x08, 0x03, 0x03 };
  const size_t code = FIND(img, "face colour code", 0x52, 0x56, 0x53, 0xbf, -1, -1, 0x8e, 0x06);
  const size_t at = 0x10000 + (size_t)rd16(img.data + code + 4); // table is in the second 64 KiB
  ort_need(img.size, at, 68, "face colour table");
  if (memcmp(img.data + at + 2, expect, sizeof expect)) ort_fail("face colour table: unexpected contents");
  memcpy(out, img.data + at, 68);
}

// ---- 3D models -------------------------------------------------------------
// count-1, vertices (3 x int16), primitives ... 00. Vertex references are
// words holding vertex number * 6.
//
// A primitive list is a small program, drawn in order (painter's algorithm):
// 14 = branch on whether a triangle faces the viewer (offset relative to the
// offset word), 08 = jump (likewise), 00 = end. 0C, always followed by an 08, calls
// that part while the landing gear is down (SS:0C32, which the G key flips) and goes on behind it.
typedef struct { uint8_t marker, size, corners, ref, colour; } Fixed;
static const Fixed FIXED[] = { { 0x04, 8, 3, 2, 1 }, { 0x24, 8, 3, 2, 1 }, { 0x28, 10, 4, 2, 1 }, { 0x1c, 6, 2, 2, 1 }, { 0x20, 6, 1, 2, 1 } };

static int reference(Bytes data, size_t at, int nv, size_t q) {
  const int r = rd16(data.data + at);
  if (r % 6 || r / 6 >= nv) ort_fail("bad vertex reference %d at %zu", r, q);
  return r / 6;
}

static int by_position(const void *a, const void *b) { return ((const Op *)a)->at - ((const Op *)b)->at; }

Model *retal_parse_model(Bytes data, size_t start, bool allow_empty) {
  ort_need(data.size, start, 1, "model");
  Model *m = ort_alloc(sizeof *m);
  m->nv = data.data[start] + 1;
  m->offset = (int)start;
  m->entry = (int)start + 1 + 6 * m->nv;
  ort_need(data.size, start + 1, 6 * (size_t)m->nv + 1, "model vertices");
  m->verts = ort_alloc((size_t)m->nv * sizeof *m->verts);
  for (int i = 0; i < m->nv; i++) for (int c = 0; c < 3; c++) m->verts[i][c] = rds16(data.data + start + 1 + 6 * (size_t)i + 2 * (size_t)c);

  // Every position is visited once; jumps only go to later or checked places.
  const size_t room = data.size + 1;
  uint8_t *seen = ort_alloc(room);
  size_t *todo = ort_alloc(2 * room * sizeof *todo + sizeof *todo);
  Op *ops = ort_alloc(room * sizeof *ops);
  Face *faces = ort_alloc(room * sizeof *faces);
  size_t ntodo = 0, end = (size_t)m->entry;
  todo[ntodo++] = (size_t)m->entry;
  while (ntodo) {
    const size_t q = todo[--ntodo];
    ort_need(data.size, q, 1, "primitive");
    if (seen[q]) continue;
    seen[q] = 1;
    const uint8_t marker = data.data[q];
    size_t size = 1;
    Op op = { (int)q, -1, -1, -1, { -1, -1, -1 }, -1, false };
    if (marker == 0x00) {
    } else if (marker == 0x08) { // jump, relative to its offset word
      ort_need(data.size, q, 3, "jump");
      size = 3;
      const int step = rd16(data.data + q + 1);
      if (!step) ort_fail("jump to itself at %zu", q);
      op.next = (int)q + 1 + step;
    } else if (marker == 0x0c) { // the landing gear
      ort_need(data.size, q, 7, "branch");
      if (data.data[q + 4] != 0x08) ort_fail("unknown branch form at %zu", q);
      size = 7;
      op.next = (int)q + 7;
      op.also = (int)q + 4;
    } else if (marker == 0x14) {
      ort_need(data.size, q, 9, "facing test");
      size = 9;
      for (int i = 0; i < 3; i++) op.test[i] = (int16_t)reference(data, q + 1 + 2 * (size_t)i, m->nv, q);
      op.next = (int)q + 9;
      op.branch = (int)q + 7 + rd16(data.data + q + 7);
    } else {
      size_t len = 0, corners = 0, ref = 0, colour = 0;
      for (size_t i = 0; i < sizeof FIXED / sizeof FIXED[0]; i++) if (FIXED[i].marker == marker) {
        len = FIXED[i].size; corners = FIXED[i].corners; ref = FIXED[i].ref; colour = FIXED[i].colour;
      }
      if (marker == 0x2c) {
        ort_need(data.size, q, 3, "polygon");
        const size_t n = data.data[q + 1];
        if (n < 3 || n > MAX_CORNERS) ort_fail("polygon with %zu corners at %zu", n, q);
        len = 3 + 2 * n; corners = n; ref = 3; colour = 2;
      }
      if (!len) ort_fail("unknown primitive 0x%x at %zu", marker, q);
      ort_need(data.size, q, len, "primitive");
      size = len;
      Face *face = &faces[m->nf];
      face->c = data.data[q + colour];
      face->n = (uint8_t)corners;
      for (size_t i = 0; i < corners; i++) face->v[i] = (uint16_t)reference(data, q + ref + 2 * i, m->nv, q);
      if (marker == 0x20) face->size = rd16(data.data + q + 4);
      op.face = m->nf++;
      op.next = (int)(q + len);
    }
    ops[m->nops++] = op;
    if (q + size > end) end = q + size;
    if (op.next >= 0) todo[ntodo++] = (size_t)op.next;
    if (op.also >= 0) todo[ntodo++] = (size_t)op.also;
    if (op.branch >= 0) todo[ntodo++] = (size_t)op.branch;
  }
  if (!m->nf && !allow_empty) ort_fail("model at %zu has no faces", start);
  m->end = (int)end;
  qsort(ops, (size_t)m->nops, sizeof *ops, by_position);
  // The gear's part runs straight on from where its calls lead to its end.
  for (int i = 0; i < m->nops; i++) if (ops[i].also >= 0) {
    const Op *jump = bsearch(&(Op){ .at = ops[i].also }, ops, (size_t)m->nops, sizeof *ops, by_position);
    const Op *o = jump ? bsearch(&(Op){ .at = jump->next }, ops, (size_t)m->nops, sizeof *ops, by_position) : NULL;
    while (o && !o->gear) {
      ops[o - ops].gear = true;
      o = o->next >= 0 ? bsearch(&(Op){ .at = o->next }, ops, (size_t)m->nops, sizeof *ops, by_position) : NULL;
    }
  }
  // Keep only what is used.
  m->ops = ort_alloc((size_t)m->nops * sizeof *ops);
  memcpy(m->ops, ops, (size_t)m->nops * sizeof *ops);
  m->faces = ort_alloc((size_t)m->nf * sizeof *faces);
  memcpy(m->faces, faces, (size_t)m->nf * sizeof *faces);
  free(ops); free(faces); free(seen); free(todo);
  return m;
}

// Both releases of the data hold the same entries in the same order; one in each file differs in
// length. The last entry, unpacked, tells whether the lengths fit the file.
typedef struct { int archive, count; uint16_t packed[19]; size_t last; } Layout;
static const Layout LAYOUTS[] = {
  { 0, 16, { 7138, 21268, 18598, 3214, 25461, 19423, 18373, 30530, 31240, 8222, 10177, 8205, 2748, 14483, 13039, 7198 }, 7957 },
  { 0, 16, { 7138, 21268, 18598, 3214, 25461, 19423, 18373, 30530, 31240, 8222, 10177, 8205, 2748, 14483, 13039, 7081 }, 7839 },
  { 1, 19, { 17452, 22541, 23622, 23428, 30862, 27243, 22163, 27106, 13207, 40092, 20793, 13051, 3711, 2382, 4653, 5559, 21353, 18894, 21214 }, 21760 },
  { 1, 19, { 17452, 22541, 23622, 23428, 30862, 27243, 22163, 27106, 13207, 40092, 20793, 13051, 3711, 2382, 4499, 5559, 21353, 18894, 21214 }, 21760 },
};

// How long retal_decompress's output would be, or -1.
static long unpacked_size(const uint8_t *src, size_t size) {
  long n = 0;
  for (size_t i = 0; i < size;) {
    long count = 1;
    if (src[i++] == 0x26) {
      if (i >= size) return -1;
      const uint8_t k = src[i++];
      if (k) {
        count = (k & 0x7f) + 2;
        if (!(k & 0x80) && i++ >= size) return -1;
      }
    }
    n += count;
  }
  return n;
}

int retal_known_directory(int archive, Bytes file, Entry **entries) {
  for (size_t l = 0; l < sizeof LAYOUTS / sizeof LAYOUTS[0]; l++) {
    const Layout *k = &LAYOUTS[l];
    if (k->archive != archive) continue;
    size_t last = 0;
    for (int i = 0; i < k->count - 1; i++) last += k->packed[i];
    const size_t length = k->packed[k->count - 1];
    if (last + length > file.size || unpacked_size(file.data + last, length) != (long)k->last) continue;
    *entries = ort_alloc((size_t)k->count * sizeof **entries);
    uint32_t at = 0;
    for (int i = 0; i < k->count; at += k->packed[i++]) (*entries)[i] = (Entry){ at, 0, k->packed[i] };
    return k->count;
  }
  return 0;
}

static Bytes read_game_file(const char *path, const char *name) {
  Bytes b;
  if (!ort_read_file(path, MAX_FILE, &b)) ort_fail("%s cannot be read", name);
  return b;
}

void retal_open(Game *game, const char *exe_path, const char *path00, const char *path01) {
  game->exe = read_game_file(exe_path, "X.EXE");
  game->img = retal_load_image(game->exe);
  for (int a = 0; a < 2; a++) {
    Archive *ar = &game->archive[a];
    ar->bytes = read_game_file(a ? path01 : path00, a ? "RETAL.01" : "RETAL.00");
    ar->count = retal_known_directory(a, ar->bytes, &ar->entries);
    if (!ar->count) ar->count = retal_find_directory(game->img, ar->bytes.size, &ar->entries);
  }
  find_face_colours(game->img, game->face_colours);
  retal_flight_palette(game->img, 0); // fails early on another version
}

Bytes retal_resource(const Game *game, int a, int i) {
  if (a < 0 || a > 1 || i < 0 || i >= game->archive[a].count) ort_fail("no resource (%d,%d)", a, i);
  const Archive *ar = &game->archive[a];
  const Entry *e = &ar->entries[i];
  if (e->packed < 0) ort_fail("resource (%d,%d): bad size", a, i);
  ort_need(ar->bytes.size, e->offset, (size_t)e->packed, "resource");
  return retal_decompress(ar->bytes.data + e->offset, (size_t)e->packed, 1 << 20);
}
