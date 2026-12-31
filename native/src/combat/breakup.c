// Planes that break (docs/combat.md, "Planes that break"; owner, 2026-12-31): what a hit takes off one that the advanced model
// flies, and the pieces, which fall, bounce, slide and stay. They are only to be seen: they hit nothing and score nothing.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "combat.h"

// ---- What to tune ---------------------------------------------------------------------------------
// Chances out of 100.
static const int BLOWN[3] = { 10, 45, 80 };  // a missile blows it up in the air: its first hit, the second, the third and later
enum {
  MISSILE_WING = 65,    // a missile that does not takes a wing off, else half the tail
  MISSILE_MORE = 35,    // and then something more
  CANNON_WING = 7,      // each hit of the cannon: a wing (it is down then), or half the tail (it flies on, badly)
  CANNON_TAIL = 14,
  LAST_WING = 45, LAST_TAIL = 30, // the cannon's last hit
};
static const double
  FALLS = 155,          // units a second a second, as the planes
  AIR_BIG = 0.7, AIR_SMALL = 1.1, // how fast the air stops a wing and a plate: the share of its speed a second
  BLAST_THROWS = 260,   // units a second: how hard an explosion in the air throws the pieces apart, at most
  KEEPS = 0.75,         // on the ground: how much of the plane's speed the fastest pieces keep; they scatter the way it flew
  JUMPS = 330, ASIDE = 190, // units a second: up and to the sides there, at most
  BOUNCE = 0.35, SLIDE = 0.62, // of its speed that a piece keeps up and along when it touches the ground
  CHIP = 5, CHIPS_FLY = 130, // units from its middle to its end, at most; units a second, away from the plane
  RESTS = 45;           // units a second: slower than this it stays

// Whether a point of the map is water: by the colour of what lies flat on top there, as the picture paints it (the largest
// first), else of the ground itself.
static bool wet_at(const Combat *c, const CombatState *s, double east, double north) {
  const ClassicData *data = &c->m->data;
  const Placement3 *theatre = &data->world.theatres[s->theatre];
  const Palette *p = &data->palettes[s->theatre];
  const double x = east - 32768, z = north - 32768;
  int colours[2] = { 11, 11 };
  double least = INFINITY;
  for (int i = 0; i < theatre->scenery.count; i++) {
    const Placed *r = &theatre->scenery.records[i];
    const int n = data->scenery.items[r->type].levels[OBJECT_LEVELS - 1].model;
    if (n < 0 || abs(r->pos[1]) > 1) continue;
    const MeshModel *m = &data->models[n];
    double area = 0;
    int on = -1;
    for (int k = 0; k < m->nf; k++) {
      const MeshFace *f = &m->faces[k];
      bool flat = f->n > 2 && f->c < 32, inside = false;
      for (int e = 0; flat && e < f->n; e++) flat = fabs(m->verts[f->v[e]][1] + r->pos[1]) <= 1;
      if (!flat) continue;
      double twice = 0;
      for (int e = 0, q = f->n - 1; e < f->n; q = e++) {
        const double ax = m->verts[f->v[e]][0] + r->pos[0] - x, az = m->verts[f->v[e]][2] + r->pos[2] - z;
        const double bx = m->verts[f->v[q]][0] + r->pos[0] - x, bz = m->verts[f->v[q]][2] + r->pos[2] - z;
        twice += ax * bz - az * bx;
        if ((az > 0) != (bz > 0) && ax - az * (bx - ax) / (bz - az) > 0) inside = !inside;
      }
      area += fabs(twice) / 2;
      if (inside) on = f->c;
    }
    if (on < 0 || area > least) continue;
    least = area;
    for (int k = 0; k < 2; k++) colours[k] = data->face_colours[on][k] & 15;
  }
  int red = 0, blue = 0;
  for (int k = 0; k < 2; k++) { red += p->rgb[colours[k]][0]; blue += p->rgb[colours[k]][2]; }
  return blue - red > 80;
}

static double chance(CombatState *s) { // 0 to 1; a row of its own, so that the fight's random numbers stay what they are
  s->chips = (int)(((int64_t)s->chips * 75 + 74) % 65537);
  return s->chips / 65537.0;
}
static double around(CombatState *s) { return chance(s) * 2 - 1; }

// Where the plane's right, down and nose point: east, up, north.
static void frame_of_plane(const FlightState *f, double out[3][3]) {
  double nose[3], top[3];
  flight_axes(f, nose, top);
  for (int i = 0; i < 3; i++) {
    out[0][i] = top[(i + 1) % 3] * nose[(i + 2) % 3] - top[(i + 2) % 3] * nose[(i + 1) % 3];
    out[1][i] = -top[i];
    out[2][i] = nose[i];
  }
}

// What comes apart, as it is at that moment: which plane (data.breaks), its place, its way (a second) and how it lies.
typedef struct { int kind, lost; double at[3], v[3], frame[3][3]; } Whole;

static Whole whole_of(CombatState *s, const Aircraft *a) {
  Whole w = { .kind = a->bomber, .lost = a->lost, .at = { a->m.x / 65536.0, -a->m.y / 65536.0, a->m.z / 65536.0 } };
  if (a->flown) {
    for (int i = 0; i < 3; i++) w.v[i] = (double)a->flight.air.path[i] * 100;
    frame_of_plane(&a->flight, w.frame);
  } else { // one that moves by the original's rules: its record says how it lies and goes
    const FlightState f = { .pitch = (0x7fe - a->m.pitch) << 5 & 0xffff, .heading = (0x7fe - a->m.heading) << 5 & 0xffff, .bank = a->m.bank << 5 & 0xffff };
    for (int i = 0; i < 3; i++) w.v[i] = (i == 1 ? -1 : 1) * a->m.v[i] / 32768.0 * a->m.speed * 100 / 512;
    frame_of_plane(&f, w.frame);
  }
  if (!s->chips) s->chips = 1 + s->clock % 60000;
  return w;
}

static Piece *throw_part(const Combat *c, CombatState *s, const Whole *w, int part) {
  const Breaks *b = &c->m->data.breaks[w->kind];
  const double (*frame)[3] = w->frame;
  if (part >= b->parts) return NULL;
  Piece *p = &s->pieces[s->next_piece];
  s->next_piece = (s->next_piece + 1) % MAX_PIECES;
  *p = (Piece){ .set = true, .kind = w->kind, .part = part };
  for (int i = 0; i < 3; i++) {
    p->at[i] = w->at[i];
    for (int k = 0; k < 3; k++) {
      p->at[i] += b->centre[part][k] * frame[k][i];
      p->rows[k][i] = b->lies[part][k][0] * frame[0][i] + b->lies[part][k][1] * frame[1][i] + b->lies[part][k][2] * frame[2][i];
    }
    p->v[i] = w->v[i];
  }
  double l = 0;
  for (int i = 0; i < 3; i++) { p->axis[i] = around(s); l += p->axis[i] * p->axis[i]; }
  l = sqrt(l);
  if (l < 0.01) { p->axis[0] = l = 1; p->axis[1] = p->axis[2] = 0; }
  for (int i = 0; i < 3; i++) p->axis[i] /= l;
  p->rate = part < BREAK_BIG ? 4 + 5 * chance(s) : 6 + 14 * chance(s);
  return p;
}

// One of the two wings or halves of the tail that is still there; which: 0 the wings, 2 the tail.
static bool tear(const Combat *c, CombatState *s, Aircraft *a, int which) {
  int part = which + (chance(s) < 0.5);
  if (a->lost >> part & 1) part ^= 1;
  if (a->lost >> part & 1) return false;
  const Whole w = whole_of(s, a);
  a->lost |= 1 << part;
  Piece *p = throw_part(c, s, &w, part);
  for (int i = 0; p && i < 3; i++) p->v[i] += w.frame[0][i] * (part & 1 ? 90 : -90) - w.frame[1][i] * 70; // out and up from the plane
  for (int k = 0; k < 4; k++) { // and a few plates of the body with it
    p = throw_part(c, s, &w, BREAK_BIG + (int)(chance(s) * (BREAK_PARTS - BREAK_BIG)));
    for (int i = 0; p && i < 3; i++) p->v[i] = p->v[i] * 0.9 + around(s) * 120;
  }
  return true;
}

// Each of the cannon's hits knocks a few small bits off the skin. They only fly: they are gone when they are down, or soon.
static void chip(const Combat *c, CombatState *s, const Aircraft *a) {
  const Whole w = whole_of(s, a);
  for (int left = 2 + (chance(s) < 0.5), tries = 0; left > 0 && tries < 40; tries++) {
    if (s->pieces[s->next_piece].set) { s->next_piece = (s->next_piece + 1) % MAX_PIECES; continue; } // none of the big ones makes room for them
    Piece *p = throw_part(c, s, &w, BREAK_BIG + (int)(chance(s) * (c->m->data.breaks[w.kind].parts - BREAK_BIG)));
    if (!p) return;
    p->chip = true;
    p->gone_at = s->clock + 100 + (int)(100 * chance(s));
    const double size = fmin(1, CHIP * (0.5 + 0.5 * chance(s)) / fmax(c->m->data.breaks[w.kind].size[p->part], 0.1));
    for (int i = 0; i < 3; i++) {
      p->v[i] = p->v[i] * 0.85 + around(s) * CHIPS_FLY;
      for (int k = 0; k < 3; k++) p->rows[k][i] *= size;
    }
    left--;
  }
}

Broken breakup_hit(const Combat *c, CombatState *s, Aircraft *a, bool missile, bool down) {
  if (!s->chips) s->chips = 1 + s->clock % 60000;
  if (missile) {
    const int nth = a->hits < 2 ? a->hits : 2;
    a->hits++;
    if (chance(s) * 100 < BLOWN[nth]) { breakup_blown(c, s, a); return BREAK_BLOWN; }
    if (!down) tear(c, s, a, 2); // a strong one flies on
    else {
      const int first = chance(s) * 100 < MISSILE_WING ? 0 : 2;
      if (!tear(c, s, a, first)) tear(c, s, a, 2 - first);
      if (chance(s) * 100 < MISSILE_MORE && !tear(c, s, a, 2 - first)) tear(c, s, a, first);
    }
  } else {
    chip(c, s, a);
    const double draw = chance(s) * 100;
    const int wing = down ? LAST_WING : CANNON_WING, tail = down ? LAST_TAIL : CANNON_TAIL;
    if (!(a->falling && draw > 30)) { // it is hit again and again as it falls: not each time
      if (draw < wing) tear(c, s, a, 0);
      else if (draw < wing + tail) tear(c, s, a, 2);
    }
  }
  return down || a->lost & (LOST_LEFT | LOST_RIGHT) ? BREAK_DOWN : BREAK_NONE;
}

void breakup_blown(const Combat *c, CombatState *s, const Aircraft *a) {
  const Whole w = whole_of(s, a);
  for (int part = 0; part < c->m->data.breaks[w.kind].parts; part++) {
    if (part < BREAK_BIG && (w.lost >> part & 1)) continue;
    Piece *p = throw_part(c, s, &w, part);
    const double hard = BLAST_THROWS * (part < BREAK_BIG ? 0.5 : 0.3 + 0.7 * chance(s));
    for (int i = 0; i < 3; i++) p->v[i] = p->v[i] * 0.8 + around(s) * hard;
  }
}

static Scar crash(const Combat *c, CombatState *s, const Whole *w) {
  const int x = (int)w->at[0] & 0xffff, z = (int)w->at[2] & 0xffff;
  for (int part = 0; part < c->m->data.breaks[w->kind].parts; part++) {
    if (part < BREAK_BIG && (w->lost >> part & 1)) continue;
    Piece *p = throw_part(c, s, w, part);
    const double big = part < BREAK_BIG ? 0.6 : 1, keeps = KEEPS * (0.1 + 0.9 * chance(s)) * big, east = p->v[0], north = p->v[2];
    const double side = around(s) * ASIDE * big, fast = fmax(hypot(east, north), 1);
    p->v[0] = east * keeps + north / fast * side;
    p->v[2] = north * keeps - east / fast * side;
    p->v[1] = JUMPS * big * (0.15 + 0.85 * chance(s));
    p->at[1] = fmax(p->at[1], 2);
  }
  return (Scar){ true, wet_at(c, s, x, z), x, z, s->clock };
}
void breakup_crashed(const Combat *c, CombatState *s, Aircraft *a) {
  const Whole w = whole_of(s, a);
  a->scar = crash(c, s, &w);
}
void breakup_player(const Combat *c, CombatState *s, const FlightState *f, const double v[3]) {
  Whole w = { .kind = f->plane == PLANE_F29 ? 3 : 2, .at = { f->x, f->alt + f->altFrac / 65536.0, f->z }, .v = { v[0], v[1], v[2] } };
  frame_of_plane(f, w.frame);
  if (!s->chips) s->chips = 1 + s->clock % 60000;
  s->scar = crash(c, s, &w);
}

// Turns a piece round its axis.
static void spin(Piece *p, double by) {
  const double k = cos(by), n = sin(by), *a = p->axis;
  for (int r = 0; r < 3; r++) {
    double *v = p->rows[r];
    const double on = (v[0] * a[0] + v[1] * a[1] + v[2] * a[2]) * (1 - k);
    const double x = a[1] * v[2] - a[2] * v[1], y = a[2] * v[0] - a[0] * v[2], z = a[0] * v[1] - a[1] * v[0];
    v[0] = v[0] * k + x * n + a[0] * on; v[1] = v[1] * k + y * n + a[1] * on; v[2] = v[2] * k + z * n + a[2] * on;
  }
}

// It stays: flat on the ground, or leaning a little on what lies under it.
static void settle_down(const Combat *c, CombatState *s, Piece *p) {
  const double heading = atan2(p->rows[2][0], p->rows[2][2]), leans = chance(s) < 0.4 ? 0.15 + 0.4 * chance(s) : 0;
  const double e = sin(heading), n = cos(heading), k = cos(leans), l = sin(leans);
  const double rows[3][3] = { { n, 0, -e }, { e * l, -k, n * l }, { e * k, l, n * k } };
  memcpy(p->rows, rows, sizeof rows);
  p->at[1] = c->m->data.breaks[p->kind].size[p->part] * l;
  p->v[0] = p->v[1] = p->v[2] = p->rate = 0;
  p->still = true;
}

void breakup_fly(const Combat *c, CombatState *s, int dt) {
  for (int k = 0; k < MAX_PIECES; k++) {
    Piece *p = &s->pieces[k];
    if (p->set && p->gone_at && s->clock >= p->gone_at) p->set = false;
    if (!p->set || p->still) continue;
    for (int tick = 0; tick < dt && !p->still; tick++) {
      const double t = 0.01, slows = exp(-(p->part < BREAK_BIG ? AIR_BIG : AIR_SMALL) * t);
      p->v[1] -= FALLS * t;
      for (int i = 0; i < 3; i++) { p->v[i] *= slows; p->at[i] += p->v[i] * t; }
      spin(p, p->rate * t);
      if (p->at[1] > 0) continue;
      if (p->chip) { p->set = false; break; }
      p->at[1] = 0;
      if (wet_at(c, s, p->at[0], p->at[2])) { // it stays where it fell in, and sinks
        settle_down(c, s, p);
        p->gone_at = s->clock + (int)(SINKING * (0.6 + 0.4 * chance(s)));
        continue;
      }
      p->v[1] = -p->v[1] * BOUNCE;
      p->v[0] *= SLIDE; p->v[2] *= SLIDE;
      p->rate *= 0.7;
      if (hypot(hypot(p->v[0], p->v[2]), p->v[1]) < RESTS) settle_down(c, s, p);
    }
  }
}
