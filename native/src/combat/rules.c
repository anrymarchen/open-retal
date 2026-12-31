// The original's weapon arithmetic (port of src/combat/rules.js, which is checked against
// recordings of the running game). Tables come from the player's own X.EXE.
#include <stdlib.h>
#include <string.h>

#include "combat.h"

enum { CONE = 0x200, RATE_MAX = 0x0aff, PITCH_SHIFT = 3, BANK_SHIFT = 3, LEAN_SHIFT = 4, SPEED_SHIFT = 16, CANNON_SHIFT = 3, CARRY = 0xffff };

// Where a pattern of bytes (-1: any) first is, plus `skip`: the word there.
static size_t operand(Bytes img, const char *pattern, size_t skip) {
  int bytes[24], n = 0;
  for (const char *p = pattern; *p && n < 24; p += p[2] ? 3 : 2) bytes[n++] = p[0] == '?' ? -1 : (int)strtol(p, NULL, 16);
  for (size_t i = 0; i + (size_t)n <= img.size; i++) {
    int k = 0;
    while (k < n && (bytes[k] < 0 || img.data[i + (size_t)k] == bytes[k])) k++;
    if (k == n) { ort_need(img.size, i + skip, 2, "operand"); return rd16(img.data + i + skip); }
  }
  ort_fail("combat table not found in X.EXE: %s", pattern);
}

static int word_at(Bytes img, size_t at) { ort_need(img.size, at, 2, "combat table"); return rd16(img.data + at); }
static void words(Bytes img, size_t from, int n, int *out, bool sign) {
  for (int i = 0; i < n; i++) { const int v = word_at(img, from + 2 * (size_t)i); out[i] = sign ? s16(v) : v; }
}

void combat_load_tables(CombatTables *t, Bytes exe) {
  ort_need(exe.size, 512, 0, "X.EXE");
  const Bytes img = { exe.data + 512, exe.size - 512 };
  memset(t, 0, sizeof *t);
  const size_t sine = operand(img, "8b 85 ?? ?? f7 e9", 2);
  for (int i = 0; i < 1280; i++) t->sine[i] = (int16_t)s16(word_at(img, sine + 2 * (size_t)i));
  const size_t arctan = operand(img, "bb ?? ?? ba 40 00 3b 07", 1) - ARCTAN_AT;
  for (int i = 0; i < 0x140; i++) t->arctan[i] = (uint16_t)word_at(img, arctan + 2 * (size_t)i);
  words(img, operand(img, "8b 87 ?? ?? 03 06 ?? ?? 89 46 33", 2), 10, t->life, false);
  words(img, operand(img, "8b 9f ?? ?? 0b db 79", 2), 10, t->speed, true);
  const size_t quick = retal_at(img, 0x44a3); // copied in at 448A
  for (int i = 0; i < 23; i++) for (int k = 0; k < 3; k++) t->quick[i][k] = (int16_t)s16(word_at(img, quick + 6 * (size_t)i + 2 * (size_t)k));
  const char *class_at = "8a 87 ?? ?? d1 e3 8b 97";
  const size_t classes = operand(img, class_at, 2);
  ort_need(img.size, classes, 10, "lock classes");
  for (int i = 0; i < 10; i++) t->lock_class[i] = img.data[classes + (size_t)i];
  words(img, operand(img, class_at, 8), 10, t->range, false);
  const size_t eligible = operand(img, "83 fb 69 1a c0 22 87", 7);
  ort_need(img.size, eligible, sizeof t->eligible, "lock types");
  memcpy(t->eligible, img.data + eligible, sizeof t->eligible);
  const size_t at[3] = { operand(img, "b9 08 00 be ?? ??", 4), operand(img, "3d ef 03 74 03 e9 ?? ?? be ?? ??", 9), operand(img, "b9 08 00 be ?? ??", 4) };
  static const int counts[3] = { 5, 7, 8 };
  for (int b = 0; b < 3; b++) {
    t->blasts[b].count = counts[b];
    for (int i = 0; i < counts[b]; i++) for (int k = 0; k < 2; k++) t->blasts[b].at[i][k] = (int16_t)s16(word_at(img, at[b] + 4 * (size_t)i + 2 * (size_t)k));
  }
}

static int mul(int a, int b) { return s16(((int64_t)a * b * 2) >> 16); } // high word of the doubled product
static int sine_of(const CombatTables *t, int a) { return t->sine[(a & 0x7fe) >> 1]; }
static int cosine_of(const CombatTables *t, int a) { return t->sine[256 + ((a & 0x7fe) >> 1)]; }

// Unit vector (Q15) of a projectile's nose: x east, y down, z north. pitch + is nose down.
void combat_forward(const CombatTables *t, int pitch, int heading, int out[3]) {
  out[0] = mul(sine_of(t, heading), cosine_of(t, pitch));
  out[1] = sine_of(t, pitch);
  out[2] = mul(cosine_of(t, heading), cosine_of(t, pitch));
}
// Direction of a cannon round, from the flight model's angles as sine table offsets.
void combat_cannon_direction(const CombatTables *t, int pitch, int heading, int out[3]) {
  out[0] = -mul(sine_of(t, heading), cosine_of(t, pitch));
  out[1] = -sine_of(t, pitch);
  out[2] = mul(cosine_of(t, heading), cosine_of(t, pitch));
}
int combat_cannon_step(int dt) { return ((dt << 8) >> 1) - ((dt << 8) >> CANNON_SHIFT); }

static int octant(const CombatTables *t, int a, int b) { // 0 <= a, b
  if (a == b) return a ? 0x100 : 0;
  const bool swap = a > b;
  const int small = swap ? b : a, big = swap ? a : b;
  const int q = (int)(((int64_t)small * 65536 / big) >> 1);
  int i = ARCTAN_AT, step = 0x40;
  for (;;) {
    const int at = i >> 1; // outside the table: as the JavaScript, not less than
    i += at >= 0 && at < 0x140 && q >= t->arctan[at] ? step : -step;
    const int last = step & 1;
    step >>= 1;
    if (last) break;
  }
  const int v = (i - (ARCTAN_AT - 0x80)) & ~1;
  return swap ? 0x200 - v : v;
}

// Angle of (east, north) in 1/2048 of a circle, by the game's search of its arctangent table.
int combat_atan2(const CombatTables *t, int east, int north) {
  const int a = octant(t, abs(east), abs(north));
  const int half = north < 0 ? 0x400 - a : a;
  return (east < 0 ? 0x800 - half : half) & 0x7ff;
}

// The heading and pitch that point along (dx east, dy down, dz north).
typedef struct { int heading, pitch; } Want;
static Want wanted(const CombatTables *t, int dx, int dy, int dz) {
  return (Want){ combat_atan2(t, dx, dz), combat_atan2(t, dy, abs(dx) > abs(dz) ? abs(dx) : abs(dz)) };
}

// accumulate error * rate into the low word; the high word turns the angle
static void axis(int *angle, int *acc, int error, int gain) {
  const int32_t product = (int32_t)((int64_t)s16((int64_t)error << 5) * gain);
  const int low = (product & 0xffff) + *acc;
  *acc = low & 0xffff;
  *angle = (*angle + (((product >> 16) * 2) & 0xffff) + 1 + (low >> 16)) & 0x7fe;
}

// Turns n towards the wanted angles: pitch directly, heading by banking. Missiles and aircraft
// share it; they differ in how fast the bank turns them (lean_shift).
static void turn(const CombatTables *t, Mover *n, Want want, int dt, int lean_shift, const Jink *jink) {
  const int eh = (want.heading - n->heading) & 0x7fe, ep = (want.pitch - n->pitch) & 0x7fe;
  const int rate = (dt << 8) < RATE_MAX ? dt << 8 : RATE_MAX;
  axis(&n->pitch, &n->pa, ep, rate >> PITCH_SHIFT);
  const int lim = n->limit * 2;
  const int rest = 0x7fe - eh;
  int want_bank = rest;
  if (rest >= lim && eh >= lim) {
    want_bank = rest < 0x400 ? lim : (lim ^ 0x7fe);
    if (jink) {
      const int low = jink->random(jink->context), high = jink->random(jink->context);
      combat_jink(n, low, high, jink->level);
    }
  }
  int gain = (rate * 3) >> BANK_SHIFT;
  const int bank_error = s16(want_bank - n->bank);
  if (((bank_error + 0x40) & 0xffff) < 0x80) gain >>= 1;
  axis(&n->bank, &n->ra, bank_error & 0xffff, gain);
  int lean = ~n->bank & 0x07ff;
  if (lean & 0x400) lean |= 0xf800;
  n->ha = (n->ha + ((s16(lean) >> 1) * (1 << lean_shift))) & 0xffff;
  n->heading = (n->ha >> 5) & 0x7fe;
  combat_forward(t, n->pitch, n->heading, n->v);
}

// Moves m one frame on along its nose: speed / 512 units a tick.
static void advance(Mover *m, int dt) {
  const int d = (int)((uint32_t)((int64_t)(dt << 8) * m->speed) >> SPEED_SHIFT);
  m->x = add32(m->x, (int64_t)m->v[0] * d);
  m->y = add32(m->y, (int64_t)m->v[1] * d);
  m->z = add32(m->z, (int64_t)m->v[2] * d);
}

bool combat_missile_step(const CombatTables *t, Mover *m, int start, bool homing, int dt, int tick, const Aim *target, int shift) {
  if (homing && s16(start - tick) < 0 && target) {
    const int dx = s16(target->x + target->lead[0] - word16(m->x)), dy = s16(target->y + target->lead[1] - word16(m->y)),
      dz = s16(target->z + target->lead[2] - word16(m->z));
    const Want want = wanted(t, dx, dy, dz);
    if (!((want.heading - m->heading - CONE) & 0x400)) homing = false; // 90 degrees off: dropped for good
    else turn(t, m, want, dt, shift, NULL);
  }
  advance(m, dt);
  return homing;
}

void combat_steer(const CombatTables *t, Mover *a, int dt, const int point[3], int lean_shift, const Jink *jink) {
  const Want want = wanted(t, s16(point[0] - word16(a->x)), s16(point[1] - word16(a->y)), s16(point[2] - word16(a->z)));
  turn(t, a, want, dt, lean_shift, jink);
  advance(a, dt);
}

bool combat_hard(const CombatTables *t, const Mover *a, const int point[3]) {
  const int eh = (combat_atan2(t, s16(point[0] - word16(a->x)), s16(point[2] - word16(a->z))) - a->heading) & 0x7fe, lim = a->limit * 2;
  return 0x7fe - eh >= lim && eh >= lim;
}

// The hard turn's chance change (3DAF), from a random word: mostly a new bank limit, sometimes a
// new speed. level: 1 in the quick mission.
void combat_jink(Mover *a, int low, int high, int level) {
  if (high >= 0x63) return;
  if (low >= 0x2c) { a->limit = low; return; }
  int v = (low * 257) >> 2;
  v += v >> 1;
  v += level < 3 ? 0x600 : 0x700;
  a->speed = (v + a->speed) >> 1;
}

// The patrol the original gives an aircraft where it appears (35CF): a diamond of 2048 units, two
// of the points 512 higher.
void combat_patrol(int x, int y, int z, int out[4][3]) {
  const int p[4][3] = { { x - 1024, y - 512, z }, { x, y, z + 1024 }, { x + 1024, y - 512, z }, { x, y, z - 1024 } };
  memcpy(out, p, sizeof p);
}
// The original takes the next point when the squared distance is below 2^24 (37AB).
bool combat_reached(const Mover *a, const int p[3]) {
  const int64_t dx = s16(p[0] - word16(a->x)), dy = s16(p[1] - word16(a->y)), dz = s16(p[2] - word16(a->z));
  return dx * dx + dy * dy + dz * dz < 0x1000000;
}

// The swept box test of a projectile against an object, each axis on its own.
static bool axis_crosses(int obj, int h, int cur, int prev) {
  const int a = s16(obj - cur);
  if (a >= 0) return s16(a - h) < 0 || s16(obj - h - prev) < 0;
  return s16(a + h) >= 0 || s16(obj + h - prev) >= 0;
}
bool combat_crosses(const int obj[3], const int half[3], const int cur[3], const int prev[3]) {
  return axis_crosses(obj[1], half[1], cur[1], prev[1]) && axis_crosses(obj[2], half[2], cur[2], prev[2])
    && axis_crosses(obj[0], half[0], cur[0], prev[0]);
}

// Damage to an object with hit points `hp`. original: the game's loop, which scores the shape and
// adds the wreck's strength again until the 16 bit sum carries; else once each.
Strike combat_strike(int hp, int damage, int points, bool has_wreck, int wreck, bool original) {
  int left = s16(hp - damage);
  if (hp < 0) return (Strike){ hp, 0, false };
  if (left > 0) return (Strike){ left, 0, false };
  if (!has_wreck) return (Strike){ left, points, true };
  if (!original) return (Strike){ wreck, points, true };
  int score = 0;
  bool carry = false;
  for (int turns = 0; !carry && turns < 500; turns++) {
    score += points;
    const int rest = left & 0xffff;
    if (wreck < 0) return (Strike){ wreck, score, true };
    carry = wreck + rest > CARRY;
    left = s16(wreck + rest);
  }
  return (Strike){ left, score, true };
}
