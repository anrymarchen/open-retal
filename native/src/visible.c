// The objects to draw this frame: visible() of src/classic/world.js, without combat and missions.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "combat/combat.h"
#include "jsmath.h"
#include "visible.h"

// Clouds reach a little farther than the reach, up to a limit.
enum { CLOUD_EXTRA = 4096, CLOUD_MAX = 16383 };
static const double DETAIL = 4;

void view_basis(const Body *s, double m[3][3]) {
  const double r = JS_PI / 180, h = s->heading * r, p = s->pitch * r, b = s->bank * r;
  const double f[3] = { js_sin(h) * js_cos(p), js_sin(p), js_cos(h) * js_cos(p) };
  const double right[3] = { js_cos(h), 0, -js_sin(h) };
  const double up[3] = { -js_sin(h) * js_sin(p), js_cos(p), -js_cos(h) * js_sin(p) };
  const double c = js_cos(b), sn = js_sin(b);
  for (int i = 0; i < 3; i++) {
    m[0][i] = right[i] * c - up[i] * sn;
    m[1][i] = up[i] * c + right[i] * sn;
    m[2][i] = f[i];
  }
}

double view_nearest(double v, double at) { return at + fmod(fmod(v + 32768 - at + 32768, 65536) + 65536, 65536) - 32768; }

// The rows of a projectile's frame: its right, down and nose in (east, down, north), from angles
// in 1/2048 of a circle (pitch + nose down, bank + left wing down).
static void frame_of(double pitch, double heading, double bank, double out[3][3]) {
  const double turn = JS_PI / 1024, p = pitch * turn, h = heading * turn, b = bank * turn;
  const double nose[3] = { js_sin(h) * js_cos(p), js_sin(p), js_cos(h) * js_cos(p) };
  const double level[3] = { js_cos(h), 0, -js_sin(h) }, up[3] = { js_sin(h) * js_sin(p), -js_cos(p), js_cos(h) * js_sin(p) };
  for (int i = 0; i < 3; i++) {
    out[0][i] = level[i] * js_cos(b) + up[i] * js_sin(b);
    out[1][i] = level[i] * js_sin(b) - up[i] * js_cos(b);
    out[2][i] = nose[i];
  }
}

// Which form of an object is drawn at a depth. Beyond the first distance a small dot, beyond the
// second a bigger one; then each level is used beyond its own distance, and the last one for
// everything nearer.
static int level_for(const Object *object, double distance, bool unlimited) {
  if (unlimited) for (int i = OBJECT_LEVELS - 1; i >= 0; i--) if (object->levels[i].model >= 0) return i;
  for (int i = 0; i < OBJECT_LEVELS; i++) if (distance > object->levels[i].distance) return i;
  return OBJECT_LEVELS - 1;
}

enum { TURNED_MAX = 4 + ROUND_SLOTS + MISSILE_SLOTS + MAX_AIRCRAFT + MAX_INCOMING + MAX_PIECES };
// Pieces of planes farther away than so many times their size are too small to see; and the fire of a falling plane.
static const double PIECE_SEEN = 260;
// The fire of a plane that goes down: puffs along the way it came, smaller than an explosion so that the plane shows.
enum { FIRE_BEATS = 40, FIRE_PUFFS = 4 };
static const double FIRE_SMALLER = 4, FIRE_FAR = 1200, FIRE_APART = 0.09; // seconds of flight between two of them

typedef struct {
  const ClassicData *data;
  const Scene *scene;
  double forward[3];
  MeshRecord *records;
  int count;
  Visible *out;
  MeshModel turned[TURNED_MAX];
  double (*turned_verts[TURNED_MAX])[3];
  int turned_count;
} Picking;

// A model turned the way it flies.
static const MeshModel *turn_model(Picking *k, const MeshModel *m, double rows[3][3]) {
  if (!rows || k->turned_count >= TURNED_MAX) return m;
  const int at = k->turned_count++;
  double (*v)[3] = ort_alloc((size_t)m->nv * sizeof *v);
  for (int i = 0; i < m->nv; i++) {
    const double *p = m->verts[i];
    for (int j = 0; j < 3; j++) v[i][j] = rows[0][j] * p[0] + rows[1][j] * p[1] + rows[2][j] * p[2];
  }
  k->turned_verts[at] = v;
  k->turned[at] = *m;
  k->turned[at].verts = (const double (*)[3])v;
  return &k->turned[at];
}

// Adds what is seen of an object to records; true when a model was added.
static bool pick_standing(Picking *k, const Object *object, double rows[3][3], const double *pos, double reach, bool across, bool stand) {
  const Body *s = &k->scene->eye;
  const double x = view_nearest(pos[0], across ? s->x : 0), z = view_nearest(pos[2], across ? s->z : 0), dx = x - s->x, dz = z - s->z;
  if (fmax(fabs(dx), fabs(dz)) > reach) return false;
  // The game compares the depth along the view, not the distance.
  const double depth = dx * k->forward[0] + (-pos[1] - s->altitude) * k->forward[1] + dz * k->forward[2];
  const int level = level_for(object, depth / DETAIL, k->scene->unlimited);
  const Level *l = &object->levels[level];
  if (l->model < 0) {
    if (l->dot) k->out->dots[k->out->dot_count++] = (Dot){ { x, pos[1], z }, l->dot & 15, level != 0 };
    return false;
  }
  // A ruin stands on the ground in each of its forms, which differ in height.
  double y = pos[1];
  if (stand) {
    const MeshModel *m = &k->data->models[l->model];
    double low = 0;
    for (int i = 0; i < m->nv; i++) if (m->verts[i][1] > low) low = m->verts[i][1];
    y = -low;
  }
  k->records[k->count++] = (MeshRecord){ turn_model(k, &k->data->models[l->model], rows), { x, y, z }, 0, 0, false, 0 };
  return true;
}
static bool pick(Picking *k, const Object *object, double rows[3][3], const double *pos, double reach, bool across) {
  return pick_standing(k, object, rows, pos, reach, across, false);
}

// A piece of a plane.
static void pick_piece(Picking *k, const Piece *p, double reach) {
  const Breaks *b = &k->data->breaks[p->bomber];
  const Body *s = &k->scene->eye;
  if (p->part >= b->parts || k->turned_count >= TURNED_MAX) return;
  const double x = view_nearest(p->at[0] - 32768, 0), z = view_nearest(p->at[2] - 32768, 0), dx = x - s->x, dz = z - s->z, dy = p->at[1] - s->altitude;
  if (fmax(fabs(dx), fabs(dz)) > reach || dx * dx + dy * dy + dz * dz > pow(PIECE_SEEN * b->size[p->part], 2)) return;
  if (dx * k->forward[0] + dy * k->forward[1] + dz * k->forward[2] < -100) return; // behind
  double rows[3][3];
  for (int i = 0; i < 3; i++) { rows[i][0] = p->rows[i][0]; rows[i][1] = -p->rows[i][1]; rows[i][2] = p->rows[i][2]; } // height down
  k->records[k->count++] = (MeshRecord){ turn_model(k, &b->part[p->part], rows), { x, -p->at[1], z }, 0, MESH_NO_SHADOW, false,
    p->gone_at ? fmin(fmax(1 - (p->gone_at - k->scene->combat->clock) / (0.6 * SINKING), 0), 1) : 0 };
}

// One of our own shadows: a single model, in the air (to throw) or flat on the ground.
static void cast(Picking *k, int model, double x, double z, double height, double rows[3][3], bool thrown, double reach) {
  Object one = { 0 };
  for (int i = 0; i < OBJECT_LEVELS; i++) one.levels[i] = (Level){ 0, model, 0 };
  const double pos[3] = { x - 32768, -height, z - 32768 };
  if (pick(k, &one, rows, pos, reach, false) && thrown) k->records[k->count - 1].flags |= MESH_SHADOW_ONLY;
}

// On the runway the plane is at 20 and its wheels end 9 above the ground. The original lays the
// shadow just under them (34AE). An enhanced look sets the plane down instead: a shadow in the
// air would show there. The higher the plane, the less it is moved, from 60 on not at all.
#define SHADOW_HEIGHT 8
static double settled(const Body *plane, const VisibleLook *look) {
  if (!look || !look->own_shadows) return plane->altitude;
  return plane->altitude - 9 * fmax(0, fmin(1, (60 - plane->altitude) / 40));
}

// Which of the sprite sizes and frames shows an explosion at this depth along the view; false
// when it is too near or too far to be drawn. The game compares half the depth.
static bool burst_size(double depth, int kind, int remaining, int *size, int *frame) {
  double c = floor(depth / 2);
  if (c < 0x20) return false;
  if (kind == 1) c *= 2;
  if (kind == 3) c *= 8;
  if (c >= 0x2000) return false;
  int n = (int)c;
  *size = 0;
  if (n >= 0x900) { *size = 4; n >>= 2; }
  if (n >= 0x480) { *size += 2; n >>= 1; }
  if (n >= 0x300) *size += 1;
  *frame = remaining > 50 ? 0 : (50 - remaining) / 10 + 1 < 5 ? (50 - remaining) / 10 + 1 : 5;
  return true;
}

// An explosion at a place (pose units, height down), kept if it is to be seen.
static void burst_at(Visible *out, const ClassicData *data, const Body *s, const double m[3][3], double px, double py, double pz,
    int kind, int remaining, double range, double smaller) {
  const double x = view_nearest(px, s->x), z = view_nearest(pz, s->z), dx = x - s->x, dz = z - s->z;
  if (fmax(fabs(dx), fabs(dz)) > range) return;
  const double depth = dx * m[2][0] + (-py - s->altitude) * m[2][1] + dz * m[2][2];
  int size, frame;
  if (!burst_size(depth * smaller, kind, remaining, &size, &frame)) return;
  int at = out->burst_count++; // farthest first, equals in the order they came
  for (; at > 0 && out->bursts[at - 1].depth < depth; at--) out->bursts[at] = out->bursts[at - 1];
  out->bursts[at] = (Burst){ { x, py, z }, depth, data->explosions[size][frame] };
}

// Objects whose shadow looks wrong and is left out: the submarine, the SAM site and a mission's
// ground launchers.
// The desert's four rocks carry a shadow of their own, a face painted flat on the ground. The
// enhanced pictures throw real shadows instead (owner, 2026-12-29).
static bool painted_shadow(int code) { return code == 0 || code == 1 || code == 2 || code == 0x69; }
static bool no_shadow(int code) { return code == 16 || code == 63 || code == 100; }

void visible_build(Visible *out, const ClassicData *data, const Scene *scene, const VisibleLook *look) {
  memset(out, 0, sizeof *out);
  const Body *s = &scene->eye;
  double m[3][3];
  view_basis(s, m);
  const Placement3 *theatre = &data->world.theatres[scene->theatre];
  const CombatView *combat = scene->combat;
  const CombatState *fight = combat ? combat->s : NULL;
  const int most = theatre->scenery.count + theatre->cloud_count + TURNED_MAX + MAX_DECOYS + 8;
  out->dots = ort_alloc((size_t)most * sizeof *out->dots);
  out->puffs = ort_alloc((size_t)most * sizeof *out->puffs);
  out->bursts = ort_alloc((BLAST_SLOTS + 1 + MAX_AIRCRAFT * FIRE_PUFFS) * sizeof *out->bursts);
  static Picking k; // too big for the stack
  k = (Picking){ .data = data, .scene = scene, .forward = { m[2][0], m[2][1], m[2][2] },
    .records = ort_alloc((size_t)most * sizeof(MeshRecord)), .out = out };
  const double range = scene->unlimited ? (double)INFINITY : RANGE + s->altitude;
  // The map does not wrap: nothing on the ground is seen across its edge, only clouds. From
  // outside the war zone the original draws no land at all; unlimited distance does.
  const bool outside = outside_zone(s->x, s->z), hidden = !scene->unlimited && outside;
  // The enemy is not seen from outside the war zone. While a look fades it out or back in it is
  // drawn apart, in a pass of its own (ghosts).
  const bool ghosts = scene->ghosts, no_enemy = !ghosts && (outside || scene->enemy_fade > 0);
  if (!hidden && !ghosts) for (int i = 0; i < theatre->scenery.count; i++) {
    const Placed *r = &theatre->scenery.records[i];
    const Changed *changed = fight && fight->scenery[i].set ? &fight->scenery[i] : NULL;
    if (changed && changed->removed) continue;
    // A vehicle looks the way it is going until it is wrecked.
    const Moved *moved = fight && fight->moved[i].set ? &fight->moved[i] : NULL;
    const int own = moved && moved->shape >= 0 ? moved->shape : r->type;
    const int shape = changed && changed->shape != r->type ? changed->shape : own;
    double pos[3] = { r->pos[0], r->pos[1], r->pos[2] };
    if (moved) {
      pos[0] = (int16_t)(uint16_t)(int64_t)(js_round(moved->v.x) - 32768);
      pos[2] = (int16_t)(uint16_t)(int64_t)(js_round(moved->v.z) - 32768);
      pos[1] = moved->v.y;
    }
    if (changed && changed->has_y) pos[1] = (int16_t)(uint16_t)changed->y;
    const bool wreck = shape >= data->scenery.count;
    const Object *object = wreck ? &data->wrecks.items[shape - data->scenery.count] : &data->scenery.items[shape];
    if (!pick_standing(&k, object, NULL, pos, range, false, wreck)) continue; // a wreck is moved down to the ground
    k.records[k.count - 1].no_base = look && look->own_shadows && !wreck && painted_shadow(object->code);
    if (shape != own) k.records[k.count - 1].wreck = 1;
    else if (no_shadow(data->scenery.items[r->type].code)) k.records[k.count - 1].flags |= MESH_NO_SHADOW;
  }

  // Where planes came down: the black patches that tanks leave, and the pieces that lie there.
  if (!hidden && !ghosts && fight) {
    for (int i = 0; i < fight->aircraft_count && data->scorch >= 0; i++) {
      const Aircraft *p = &fight->aircraft[i];
      if (!p->scar) continue;
      const double pos[3] = { p->scar_x - 32768, 0, p->scar_z - 32768 };
      if (!p->wet) {
        if (pick(&k, &data->wrecks.items[data->scorch], NULL, pos, range, false)) k.records[k.count - 1].wreck = 1;
        continue;
      }
      // In water: foam, which spreads and fades.
      const double age = (combat->clock - p->scar_at) / (double)FOAMING, wide = 0.5 + 1.2 * sqrt(fmax(age, 0));
      const double x = view_nearest(pos[0], 0), z = view_nearest(pos[2], 0);
      if (age >= 1 || !data->foam.nf || k.turned_count >= TURNED_MAX || fmax(fabs(x - s->x), fabs(z - s->z)) > range) continue;
      double rows[3][3] = { { wide, 0, 0 }, { 0, 1, 0 }, { 0, 0, wide } };
      k.records[k.count++] = (MeshRecord){ turn_model(&k, &data->foam, rows), { x, 0, z }, 0, 0, false, fmax(age, 0) };
    }
    for (int i = 0; i < MAX_PIECES; i++) if (fight->pieces[i].set && fight->pieces[i].still) pick_piece(&k, &fight->pieces[i], range);
  }
  const int grounded = k.count;
  const Body *a = &scene->abandoned;
  const Body *own_plane = scene->external ? &scene->plane : s; // else the eye is in it
  // The original has the plane's shadow in the views from outside (348C); the others are ours.
  const bool ours = (look && look->own_shadows) || scene->plane_shadows;
  if (ours || (scene->external && !scene->ejected)) {
    // Where the look throws shadows real shapes in the air throw them, and are not themselves
    // drawn; elsewhere flat ones lie straight below.
    const bool thrown = look && look->throws;
    double level[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    if (scene->ejected) { // the pilot hangs a little way ahead of the eye, the canopy above
      const double h = s->heading * JS_PI / 180, x = s->x + 13 * js_sin(h), z = s->z + 13 * js_cos(h);
      // The figure faces the sun, so that its whole outline is thrown.
      const double east = thrown ? look->sun_fall[0] : 0, north = thrown ? look->sun_fall[1] : 1;
      const double run = js_hypot2(east, north), e = east / run, n = north / run;
      double facing[3][3] = { { n, 0, -e }, { 0, 1, 0 }, { e, 0, n } };
      cast(&k, thrown ? data->canopy_air : data->canopy_ground, x, z, thrown ? s->altitude + 4.5 : 0, level, thrown, range);
      cast(&k, thrown ? data->pilot_air : data->pilot_ground, x, z, thrown ? s->altitude + 0.8 : 0, facing, thrown, range);
    } else if (!(scene->external && thrown)) { // seen from outside, the plane itself throws it
      const Body *p = own_plane;
      double rows[3][3];
      frame_of(thrown ? -(p->pitch * 2048 / 360) : 0, p->heading * 2048 / 360, thrown ? -(p->bank * 2048 / 360) : 0, rows);
      cast(&k, thrown ? data->plane.levels[OBJECT_LEVELS - 1].model : data->plane_shadow, p->x, p->z,
        thrown ? settled(p, look) : look && look->own_shadows ? 0 : SHADOW_HEIGHT, rows, thrown, range);
    }
    // (A thrown-shadow look shades the falling plane as it does any other.)
    if (ours && scene->has_abandoned && !thrown) {
      double rows[3][3];
      frame_of(0, a->heading * 2048 / 360, 0, rows);
      cast(&k, data->plane_shadow, a->x, a->z, 0, rows, thrown, range);
    }
    // Asked for, the enemy's planes too have one where they throw none of their own.
    for (int i = 0; fight && scene->plane_shadows && !thrown && !no_enemy && i < fight->aircraft_count; i++) {
      const Aircraft *p = &fight->aircraft[i];
      if (p->gone) continue;
      double rows[3][3];
      frame_of(0, p->m.heading, 0, rows);
      cast(&k, data->own[0].shadow, p->m.x / 65536.0, p->m.z / 65536.0, 0, rows, false, range);
    }
  }
  // The player's own plane, seen by the free camera.
  if (scene->external) {
    double rows[3][3];
    frame_of(-own_plane->pitch * 2048 / 360, own_plane->heading * 2048 / 360, -(own_plane->bank * 2048 / 360), rows);
    const double pos[3] = { own_plane->x - 32768, -settled(own_plane, look), own_plane->z - 32768 };
    pick(&k, scene->gear_out ? &data->plane_gear[scene->gear_out - 1] : &data->plane, rows, pos, range, false);
  }
  // The plane left behind, nose first: pose values, degrees. (A pose banks right wing down,
  // frame_of left wing down, hence the minus here and above.)
  if (scene->has_abandoned) {
    double rows[3][3];
    frame_of(-a->pitch * 2048 / 360, a->heading * 2048 / 360, -(a->bank * 2048 / 360), rows);
    const double pos[3] = { a->x - 32768, -a->altitude, a->z - 32768 };
    pick(&k, &data->plane, rows, pos, range, false);
  }
  if (fight) {
    // Positions in the air are the game's own, 16.16: half a map off the files'.
#define PLACE(p) { (p).x / 65536.0 - 32768, (p).y / 65536.0, (p).z / 65536.0 - 32768 }
    double rows[3][3];
    if (!ghosts) {
      for (int i = 0; i < ROUND_SLOTS; i++) {
        const Round *r = &fight->rounds[i];
        if (!r->set || !r->moved) continue;
        const double pos[3] = PLACE(*r);
        pick(&k, &data->weapons.items[WEAPON_CANNON], NULL, pos, range, true);
      }
      for (int i = 0; i < fight->missile_count; i++) {
        const Missile *mm = &fight->missiles[i];
        if (scene->rides == i + 1) continue;
        const double pos[3] = PLACE(mm->m);
        frame_of(mm->m.pitch, mm->m.heading, mm->m.bank, rows);
        pick(&k, &data->weapons.items[mm->weapon], rows, pos, range, true);
      }
    }
    if (!no_enemy) {
      for (int i = 0; i < fight->aircraft_count; i++) {
        const Aircraft *p = &fight->aircraft[i];
        if (p->gone) continue;
        const double pos[3] = PLACE(p->m);
        frame_of(p->m.pitch, p->m.heading, p->m.bank, rows);
        const Object *whole = p->bomber ? &data->bomber : &data->aircraft;
        if (pick(&k, whole, rows, pos, range, false) && p->lost && data->breaks[p->bomber].parts) {
          free(k.turned_verts[--k.turned_count]); // the broken one in its place
          k.records[k.count - 1].model = turn_model(&k, &data->breaks[p->bomber].body[p->lost], rows);
        }
        if (p->flown && p->falling && p->burning) {
          const double away = hypot(hypot(view_nearest(pos[0], s->x) - s->x, view_nearest(pos[2], s->z) - s->z), -pos[1] - s->altitude);
          for (int n = 0; n < FIRE_PUFFS; n++) {
            const double back = (n + 0.6) * FIRE_APART * 100; // ticks
            burst_at(out, data, s, (const double (*)[3])m, pos[0] - p->flight.air.path[0] * back, pos[1] + p->flight.air.path[1] * back,
              pos[2] - p->flight.air.path[2] * back, 1, 60 - (combat->clock + i * 7 + n * 11) % FIRE_BEATS, range, away < FIRE_FAR ? FIRE_SMALLER : 1);
          }
        }
      }
      for (int i = 0; i < MAX_PIECES; i++) if (fight->pieces[i].set && !fight->pieces[i].still) pick_piece(&k, &fight->pieces[i], range);
      for (int i = 0; i < fight->incoming_count; i++) {
        const Incoming *in = &fight->incoming[i];
        const double pos[3] = PLACE(in->m);
        frame_of(in->m.pitch, in->m.heading, in->m.bank, rows);
        if (pick(&k, &data->weapons.items[in->seeker == SEEKER_INFRARED ? 3 : 1], rows, pos, range, false)) k.records[k.count - 1].flags |= MESH_NO_SHADOW;
      }
    }
    if (!ghosts) for (int i = 0; i < fight->decoy_count; i++) {
      const Decoy *d = &fight->decoys[i];
      const double pos[3] = PLACE(*d);
      if (look && d->flare) continue; // an enhanced picture draws its light instead (gl/glow.h)
      // The flare's ball is too small to show beside its three lines, which are always a pixel
      // wide: a big dot stands in for it.
      if (pick(&k, &data->decoys.items[d->flare ? 1 : 0], NULL, pos, range, true) && d->flare) {
        const double *at = k.records[k.count - 1].pos;
        out->dots[out->dot_count++] = (Dot){ { at[0], at[1], at[2] }, 15, true };
      }
    }
    if (!ghosts) for (int i = 0; i < BLAST_SLOTS; i++) {
      const Blast *e = &fight->explosions[i];
      if (!e->set) continue;
      const double pos[3] = PLACE(*e);
      burst_at(out, data, s, (const double (*)[3])m, pos[0], pos[1], pos[2], e->kind, e->expiry - combat->clock, range, 1);
    }
  }
  for (int i = 0; !ghosts && !no_enemy && fight && i < fight->aircraft_count; i++) { // and where the enemy's did
    const Aircraft *p = &fight->aircraft[i];
    const int since = combat->clock - p->scar_at;
    if (p->scar && since < (p->wet ? 64 : BURNING)) burst_at(out, data, s, (const double (*)[3])m, p->scar_x - 32768, 0, p->scar_z - 32768, 0, 63 - since % 64, range, 1);
  }
  // The explosion where the plane left behind came down, as one more of the fight's own.
  const int age = (combat ? combat->clock : scene->clock) - scene->wreck_clock;
  if (!ghosts && scene->has_wreck && age >= 0 && age < BURNING) {
    burst_at(out, data, s, (const double (*)[3])m, scene->wreck_x - 32768, 0, scene->wreck_z - 32768, 0, 63 - age % 64, range, 1);
  }
  for (int i = grounded; i < k.count; i++) k.records[i].flags |= MESH_AIRBORNE;

  // Clouds drift southwest with the wind.
  for (int i = 0; !ghosts && i < theatre->cloud_count; i++) {
    const double pos[3] = { theatre->clouds[i][0] - scene->wind_west, theatre->clouds[i][1], theatre->clouds[i][2] - scene->wind_south };
    if (!pick(&k, &data->cloud, NULL, pos, scene->unlimited ? (double)INFINITY : fmin(range + CLOUD_EXTRA, CLOUD_MAX), true)) continue;
    const double *at = k.records[k.count - 1].pos;
    double *puff = out->puffs[out->puff_count++];
    puff[0] = at[0]; puff[1] = at[1]; puff[2] = at[2];
    puff[3] = fmod(fmod(js_round(at[0] + scene->wind_west), 65536) + 65536, 65536) * 7
      + fmod(fmod(js_round(at[2] + scene->wind_south), 65536) + 65536, 65536) * 13;
  }
  // Colour numbers in place of colours.
  double numbers[50][3] = { { 0 } };
  for (int i = 0; i < 50; i++) numbers[i][0] = i * 255;
  mesh_build(&out->mesh, k.records, k.count, (const double (*)[3])numbers);

  for (int i = 0; i < k.turned_count; i++) free(k.turned_verts[i]);
  free(k.records);
}

void visible_free(Visible *v) {
  mesh_free(&v->mesh);
  free(v->dots);
  free(v->puffs);
  free(v->bursts);
  memset(v, 0, sizeof *v);
}
