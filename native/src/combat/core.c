// Weapons, projectiles, decoys, explosions, the lock, damaged scenery and the enemy aircraft
// (port of src/combat/core.js, docs/combat.md).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../jsmath.h"
#include "../picture.h"
#include "combat.h"

enum { CANNON_GAP = 18, CANNON_LIFE = 110, DECOY_LIFE = 256, BLAST_LIFE = 63, GUIDE_AFTER = 5 };
static const int RANGES[4] = { 20, 10, 5, 2 };
// The lock's box in view space, which is half the world's size.
static const int BOX[2] = { 120, 40 };
// The original's tick bits that mark a frame as the one in 128 ticks (FC8E bit 7).
enum { BEAT = 128, ATTACK_BEAT = 64, AIRCRAFT = 23, AIRCRAFT_SPEED = 4000, CLEAR = 6000, START_Z = -2533, SPLASH_TIME = 200, CHECK_BEAT = 0x1000 };
// Half the picture's width and height at depth 1 (160/256, 56/256).
static const double SEEN_X = 0.625, SEEN_Y = 0.21875;

// The types air weapons lock on (9732): the two aircraft and the cruise missile.
static bool air_code(int code) { return code == 0x52 || code == 0x53 || code == 0x96; }

// ---- setting up -----------------------------------------------------------------------------
void combat_init(Combat *c, const CombatTables *t, const Mission *m, bool original_scoring, bool counting) {
  const ClassicData *d = &m->data;
  memset(c, 0, sizeof *c);
  c->t = t;
  c->m = m;
  c->original_scoring = original_scoring;
  c->counting = counting;
  c->first_wreck = d->scenery.count;
  c->shape_count = d->scenery.count + d->wrecks.count + (m->aircraft ? 2 : 0);
  c->air_shape = m->aircraft ? c->shape_count - 2 : -1;
  c->bomber_shape = m->aircraft ? c->shape_count - 1 : -1;
  c->shapes = malloc((size_t)(c->shape_count ? c->shape_count : 1) * sizeof *c->shapes);
  if (!c->shapes) ort_fail("out of memory");
  for (int i = 0; i < d->scenery.count; i++) c->shapes[i] = &d->scenery.items[i];
  for (int i = 0; i < d->wrecks.count; i++) c->shapes[c->first_wreck + i] = &d->wrecks.items[i];
  if (m->aircraft) { c->shapes[c->air_shape] = &d->aircraft; c->shapes[c->bomber_shape] = &d->bomber; }
  c->object_count = d->world.theatres[m->theatre].scenery.count;
  if (c->object_count > MAX_OBJECTS) ort_fail("too many objects in a theatre");
}
void combat_free(Combat *c) { free((void *)c->shapes); memset(c, 0, sizeof *c); }

static const Placed *placed_at(const Combat *c, int i) { return &c->m->data.world.theatres[c->m->theatre].scenery.records[i]; }
// An object's place as the game has it: half a map off the files'.
static void placed_xyz(const Combat *c, int i, int *x, int *y, int *z) {
  const Placed *r = placed_at(c, i);
  *x = (r->pos[0] + 32768) & 0xffff;
  *y = r->pos[1] & 0xffff;
  *z = (r->pos[2] + 32768) & 0xffff;
}

// A wreck word with bit 15 set names the replacement shape by its code. -1: none.
static int replacement(const Combat *c, int shape) {
  const int w = c->shapes[shape]->wreck;
  if (!(w & 0x8000)) return -1;
  int found = -1;
  for (int i = 0; i < c->m->data.wrecks.count; i++) if (c->m->data.wrecks.items[i].code == w) found = c->first_wreck + i; // the last wins
  return found;
}

// The first patrol point's x. The original writes a list link over it (3C6F on 35FB): the address of the last
// decoy of the aircraft before, in memory given out in the order of the files: the theatre's scenery from 10A8h, 33h
// each, then the units; an aircraft takes 61h, 5Ch for each missile and 35h for each of four decoys. The recorded quick
// mission's 8F7Ch is this rule's for its last aircraft. The first has no link before it.
static int far_corner(const Combat *c, int k, int missiles) {
  if (!k) return 0;
  const Mission *m = c->m;
  const int fixed = m->units_from >= 0 ? m->units_from : c->object_count, own = 0x61 + 0x5c * missiles;
  return s16(0x10a8 + 0x33 * fixed + (m->placed ? m->before[k - 1] : 0) + (k - 1) * (own + 4 * 0x35) + own + 3 * 0x35);
}

// Where the aircraft appear: a mission's where its group puts them, the quick mission's where the program has
// them (44A3), the same in every theatre. All start level and heading north (45DD clears the record).
static void squadron(const Combat *c, CombatState *s) {
  const Mission *m = c->m;
  int64_t n = m->scatter;
  const int from_x = m->from ? m->from_x : 0, from_z = m->from ? m->from_z : START_Z;
#define NEXT(span) (n = (n * 75) % 65537, (int)(n * (span) / 65537))
  s->aircraft_count = m->placed ? m->plane_count : m->scatter && m->scatter_count > 0 ? m->scatter_count : AIRCRAFT;
  if (s->aircraft_count > MAX_AIRCRAFT) s->aircraft_count = MAX_AIRCRAFT;
  for (int k = 0; k < s->aircraft_count; k++) {
    const int far = far_corner(c, k, AIRCRAFT_MISSILES); // far off for most, so they fly long legs
    int at[3];
    for (int i = 0; i < 3; i++) at[i] = m->placed ? m->planes[k][i] : c->t->quick[k % AIRCRAFT][i];
    int x = s16(at[0] + 32768), y = s16(at[1]), z = s16(at[2] + 32768), heading = 0;
    if (!m->placed && m->scatter) { // ours, a choice in the launcher; none starts close to the plane
      do {
        x = NEXT(60000) - 30000;
        if (abs(s16(far - x)) < 8192) x = s16(x + 16384);
        z = NEXT(60000) - 30000;
      } while (abs(s16(x - from_x)) < CLEAR && abs(s16(z - from_z)) < CLEAR);
      y = -600 - NEXT(700);
      heading = NEXT(1024) * 2;
    }
    Aircraft *a = &s->aircraft[k];
    a->m = (Mover){ (int32_t)((uint32_t)x << 16), (int32_t)((uint32_t)y << 16), (int32_t)((uint32_t)z << 16),
      0, heading, 0, 0, (heading << 5) & 0xffff, 0, { 0 }, AIRCRAFT_SPEED, 0xff };
    combat_patrol(x, y, z, a->route);
    a->route[0][0] = far;
    a->left = AIRCRAFT_MISSILES;
    a->drops = 10;
    a->bomber = m->placed && m->bombers[k];
    a->hp = c->shapes[a->bomber ? c->bomber_shape : c->air_shape]->strength;
  }
#undef NEXT
}

void combat_start(const Combat *c, CombatState *s) {
  memset(s, 0, sizeof *s);
  s->theatre = c->m->theatre;
  s->level = 1;
  s->weapon = WEAPON_CANNON;
  for (int i = 0; i < 9; i++) s->stores[i] = LOAD_STORES;
  s->cannon = LOAD_CANNON;
  s->chaff = LOAD_CHAFF;
  s->flare = LOAD_FLARE;
  s->side = 1;
  s->target = -1;
  s->fire_at = 0x600;
  s->seed = 1;
  if (c->m->aircraft) squadron(c, s);
}

void combat_arm(Combat *c, CombatState *s, const CombatTables *t, const Mission *m, int rank, const int stores[9]) {
  const bool counting = rank > 0 && stores;
  combat_init(c, t, m, false, counting);
  combat_start(c, s);
  if (counting) memcpy(s->stores, stores, sizeof s->stores);
}

void combat_level(const Combat *c, CombatState *s, int level) {
  static const int MISSILES[5] = { 1, 2, 3, 4, 4 }; // 361F
  s->level = level < 0 ? 0 : level > 4 ? 4 : level;
  s->far_theatre = s->theatre >= 2;
  for (int i = 0; i < s->aircraft_count; i++) {
    s->aircraft[i].left = MISSILES[s->level];
    s->aircraft[i].route[0][0] = far_corner(c, i, MISSILES[s->level]);
  }
}

// ---- the things of the theatre --------------------------------------------------------------
static Changed state_of(const Combat *c, const CombatState *s, int i) {
  if (s->scenery[i].set) return s->scenery[i];
  const int shape = placed_at(c, i)->type;
  return (Changed){ false, false, false, shape, c->shapes[shape]->strength, 0 };
}

Thing combat_object(const Combat *c, const CombatState *s, int i) {
  Thing o = { 0 };
  if (i < c->object_count) {
    placed_xyz(c, i, &o.x, &o.y, &o.z);
    if (s->moved[i].set) {
      o.x = (int)(int64_t)js_round(s->moved[i].v.x) & 0xffff;
      o.z = (int)(int64_t)js_round(s->moved[i].v.z) & 0xffff;
      o.y = (int)(int64_t)js_round(s->moved[i].v.y) & 0xffff;
    }
    const Changed state = state_of(c, s, i);
    const int was = placed_at(c, i)->type;
    if (state.has_y) o.y = state.y;
    o.code = c->shapes[was]->code;
    o.shape = state.shape;
    o.gone = state.removed;
    o.wreck = state.shape != was;
    return o;
  }
  const Aircraft *a = &s->aircraft[i - c->object_count];
  o.x = word16(a->m.x); o.y = word16(a->m.y); o.z = word16(a->m.z);
  o.shape = a->bomber ? c->bomber_shape : c->air_shape;
  o.code = c->shapes[o.shape]->code;
  o.gone = a->gone || a->falling;
  o.falling = a->falling && !a->gone;
  o.moving = true;
  memcpy(o.v, a->m.v, sizeof o.v);
  return o;
}

static void explode(CombatState *s, int32_t x, int32_t y, int32_t z, int kind);

// Shells burst around a tank, or around the plane (48C8). Returns the random word of the place.
static int burst(CombatState *s, int32_t x, int32_t y, int32_t z) {
  const int a = combat_random(s), b = combat_random(s);
  explode(s, add32(x, (int64_t)(int8_t)b * 65536), y, add32(z, (int64_t)(int8_t)a * 65536), BLAST_CANNON);
  return b << 8 | a;
}
// Two sides' tanks meet (4850, 485A): the more of the others are left, the likelier it is lost. The
// far side's also shoot at a plane that is near and neither very low nor very high.
static void fight(const Combat *c, CombatState *s, int i, int against, const Plane3 *player) {
  const Thing o = combat_object(c, s, i);
  int left = 0;
  for (int k = c->m->units_from; k < c->object_count; k++) {
    const Thing other = combat_object(c, s, k);
    left += other.code == against && !other.gone && !other.wreck;
  }
  if (against == TANK_TOO) {
    left /= 2;
    const int64_t dx = s16(word16(player->x) - o.x), dy = s16(word16(player->y) - s16(o.y)), dz = s16(word16(player->z) - o.z);
    const int height = -s16(word16(player->y));
    if ((dx * dx + dy * dy + dz * dz) >> 16 <= 0x17e && height >= 75 && height <= 5000 && !player->outside
        && combat_random(s) < (-height >> 8 & 0xff)) {
      const int at = burst(s, player->x, player->y, player->z), bits = (at | at >> 8) & 0xff;
      if (bits < 0x64) s->damage |= at & 0xff00; // the amber lamps only
    }
  }
  if (!left) return;
  burst(s, (int32_t)((uint32_t)o.x << 16), (int32_t)((uint32_t)s16(o.y) << 16), (int32_t)((uint32_t)o.z << 16));
  if (combat_random(s) < left) combat_wreck(c, s, i);
}

// Vehicles drive until they are hit.
static void drive(const Combat *c, CombatState *s, int dt, const Plane3 *player) {
  for (int k = 0; k < c->m->moving_count; k++) {
    const Moving *u = &c->m->moving[k];
    const int i = u->object;
    const Changed now = state_of(c, s, i);
    if (now.removed || now.shape != placed_at(c, i)->type) continue;
    Moved *m = &s->moved[i];
    if (!m->set) {
      int x, y, z;
      placed_xyz(c, i, &x, &y, &z);
      m->set = true;
      m->shape = -1;
      m->v = vehicle_start(x, z);
      m->v.y = m->v.from_y = s16(y);
    }
    // At most a few times: a route has few fights one after another.
    for (int again = 0; again < 4; again++) {
      const int against = vehicle_advance(&m->v, u->route->ops, u->route->count, dt);
      if (!against) break;
      if (against == STRUCK) { s->nuked = true; break; }
      fight(c, s, i, against, player);
      if (s->scenery[i].set && (s->scenery[i].removed || s->scenery[i].shape != placed_at(c, i)->type)) break;
    }
    if (u->turns) m->shape = u->faces[m->v.face];
  }
}

static bool beat(const CombatState *s, int dt, int every) { return s->clock / every != (s->clock - dt) / every; }

static void explode(CombatState *s, int32_t x, int32_t y, int32_t z, int kind) {
  s->explosions[s->next] = (Blast){ true, x, y, z, kind, s->clock + BLAST_LIFE, false };
  s->next = (s->next + 1) % BLAST_SLOTS;
}
static void explode_hit(CombatState *s, int32_t x, int32_t y, int32_t z) { explode(s, x, y, z, BLAST_HIT); }
// The burning plane's own are only seen: 42CC jumps past the sound (4370 to 4153, not 41D1).
static void explode_burn(CombatState *s, int32_t x, int32_t y, int32_t z) {
  const int slot = s->next;
  explode(s, x, y, z, BLAST_HIT);
  s->explosions[slot].silent = true;
}
// Where a projectile of this weapon struck.
static void impact(const Combat *c, CombatState *s, int32_t x, int32_t y, int32_t z, int weapon, int kind) {
  if (weapon < 6 || weapon > 8) { explode(s, x, y, z, kind); return; }
  for (int i = 0; i < c->t->blasts[weapon - 6].count; i++) {
    explode(s, add32(x, (int64_t)c->t->blasts[weapon - 6].at[i][0] * 65536), y,
      add32(z, (int64_t)c->t->blasts[weapon - 6].at[i][1] * 65536), BLAST_HIT);
  }
}

static void add_decoy(CombatState *s, bool flare, int32_t x, int32_t y, int32_t z) {
  if (s->decoy_count >= MAX_DECOYS) { // the oldest goes
    memmove(s->decoys, s->decoys + 1, (size_t)(--s->decoy_count) * sizeof *s->decoys);
  }
  s->decoys[s->decoy_count++] = (Decoy){ ++s->decoy_id, flare, x, y, z, s->clock + DECOY_LIFE };
}

// Once fired at, an aircraft drops chaff and flares by turns (36BC): one time in four each 128
// ticks, ten in all. Its chaff draws off a missile aimed at it; its flare only shows.
static void drop_decoy(const Combat *c, CombatState *s, Aircraft *a, int j) {
  if (!s->level || (combat_random(s) & 7) > s->level) return;
  const bool chaff = !a->dropped;
  add_decoy(s, !chaff, a->m.x, a->m.y, a->m.z);
  if (chaff) {
    const int target = c->object_count + j;
    for (int i = 0; i < s->missile_count; i++) {
      Missile *m = &s->missiles[i];
      if (m->target != target) continue;
      m->lure = s->decoy_id;
      m->aim[0] = a->m.x; m->aim[1] = a->m.y; m->aim[2] = a->m.z;
      break;
    }
  }
  a->dropped = chaff;
  a->hunted = a->drops > 1;
  a->drops = a->drops > 1 ? a->drops - 1 : 10;
}

static int draw_random(void *context) { return combat_random(context); }

static void fly(const Combat *c, CombatState *s, int dt, const Plane3 *player) {
  const Jink jink = { draw_random, s, s->level };
  const Jink *hard = beat(s, dt, BEAT) ? &jink : NULL;
  for (int j = 0; j < s->aircraft_count; j++) {
    Aircraft *a = &s->aircraft[j];
    if (a->gone) continue;
    const bool ours = c->pilots != PILOTS_ORIGINAL;
    if (!ours) a->flown = false;
    if (a->falling) {
      if (ours) planes_fly(c, s, j, player, dt);
      else combat_steer(c->t, &a->m, dt, a->fall, 4, NULL);
      if (a->m.y < 0) continue;
      explode(s, a->m.x, 0, a->m.z, BLAST_HIT);
      if (c->breaks) breakup_crashed(c, s, a);
      s->kills++;
      s->splash = s->clock + SPLASH_TIME;
      a->gone = true;
      continue;
    }
    if (a->hunted && beat(s, dt, BEAT)) drop_decoy(c, s, a, j);
    if (ours) { planes_fly(c, s, j, player, dt); continue; }
    if (!threat_attack(c->t, s, a, player, dt, beat(s, dt, ATTACK_BEAT), hard)) continue;
    const int leg = combat_reached(&a->m, a->route[a->leg]) ? (a->leg + 1) % 4 : a->leg;
    a->leg = leg;
    combat_steer(c->t, &a->m, dt, a->route[leg], 0, hard);
  }
}

// A shot-down aircraft dives for the ground ahead of it (3708).
static void fell(Aircraft *a) {
  const int ahead[2] = { word16(a->m.x), word16(a->m.z) };
  const int64_t vx = (int64_t)a->m.v[0] * a->m.speed * 2, vz = (int64_t)a->m.v[2] * a->m.speed * 2;
  a->hp = 0;
  a->falling = true;
  a->fall[0] = s16(ahead[0] + ((int32_t)(uint32_t)vx >> 16));
  a->fall[1] = 2;
  a->fall[2] = s16(ahead[1] + ((int32_t)(uint32_t)vz >> 16));
}

// A hit with the planes' damage on: pieces come off, and it may be blown up at once (breakup.c).
static void hit_breaking(const Combat *c, CombatState *s, int i, int weapon) {
  Aircraft *a = &s->aircraft[i - c->object_count];
  const int points = (a->bomber ? c->m->data.bomber : c->m->data.aircraft).points;
  const bool was = a->falling;
  bool down = was;
  if (!was) {
    const Strike hit = combat_strike(a->hp, c->m->data.weapons.items[weapon].strength, points, false, 0, false);
    down = hit.destroyed;
    a->hp = hit.hp;
  }
  const Broken broken = breakup_hit(c, s, a, weapon != WEAPON_CANNON, down);
  if (broken == BREAK_NONE) return;
  if (!was) { s->score += points; fell(a); } // he is counted once
  if (!a->flown && s->target == i) s->target = -1;
  if (broken != BREAK_BLOWN) return; // the lock stays on it as it falls
  explode(s, a->m.x, a->m.y, a->m.z, BLAST_HIT);
  s->kills++;
  s->splash = s->clock + SPLASH_TIME;
  a->gone = true;
}

static bool loaded(const CombatState *s, int w) { return w == WEAPON_CANNON ? s->cannon > 0 : s->stores[w] > 0; }

// The plane as the game's object record has it: position in 16.16 (y down), and the angles as
// sine table offsets.
static int offset_of(int a) { return ((a >> 6) & 0x3ff) * 2; }
static Plane3 plane_of(const FlightState *f) {
  return (Plane3){
    (int32_t)(((uint32_t)f->x << 16) | (uint32_t)f->xLo), (int32_t)(0u - (uint32_t)(f->alt * 65536 + f->altFrac)),
    (int32_t)(((uint32_t)f->z << 16) | (uint32_t)f->zLo),
    offset_of(f->pitch), offset_of(f->heading),
    ~offset_of(f->pitch) & 0x7fe, ~offset_of(f->heading) & 0x7fe, offset_of(f->bank), { 0 }, 0, false };
}
// Position with its overflow byte.
static int whole(int ext, int v) { return (int8_t)(uint8_t)ext * 65536 + (v & 0xffff); }

// Projectile positions wrap at 16 bits, the map does not: true if this one, taken near the
// plane, is off the map (and must not hit the far side).
static bool off_map(int32_t x, int32_t z, const FlightState *f) {
  return outside_zone(whole(f->xExt, f->x) + s16(word16(x) - f->x), whole(f->zExt, f->z) + s16(word16(z) - f->z));
}

// A projectile is tested only against objects whose centre is this close to it on X and on Z
// (tree search 3257, called at 97EB with cx=400h), so a wider object hides nothing beyond it.
#define HIT_REACH 0x400

// The first object the projectile's path crosses, or -1.
static int struck(const Combat *c, const CombatState *s, int32_t x, int32_t y, int32_t z, const int prev[3], int weapon) {
  const int cur[3] = { word16(x), word16(y), word16(z) };
  const int total = c->object_count + s->aircraft_count;
  for (int i = 0; i < total; i++) {
    const Thing o = combat_object(c, s, i);
    if (o.gone && !o.falling) continue;
    if (abs(s16(o.x - cur[0])) > HIT_REACH || abs(s16(o.z - cur[2])) > HIT_REACH) continue;
    const int *size = c->shapes[o.shape]->size;
    if (size[1] == 0 && (o.code != 0x2a || weapon != WEAPON_MRASM)) continue; // 986D: of flat things only runways, and only by MRASM
    const int h[3] = { weapon == WEAPON_CANNON ? size[0] : size[0] - (size[0] >> 5),
      weapon == WEAPON_CANNON ? size[1] : size[1] - (size[1] >> 5), weapon == WEAPON_CANNON ? size[2] : size[2] - (size[2] >> 5) };
    const int at[3] = { o.x, o.y, o.z };
    if (combat_crosses(at, h, cur, prev)) return i;
  }
  return -1;
}

// A wreck stands on its lowest point, or lies flat on the ground. The original (9987) puts it
// half its height up, or at 0 when nothing is below its middle; that leaves one wreck shape
// floating, so the model's lowest point is used instead.
static int settle(const Combat *c, int shape) {
  const Object *o = c->shapes[shape];
  if (!o->size[1]) return 0;
  int model = -1;
  for (int i = 0; i < OBJECT_LEVELS; i++) if (o->levels[i].model >= 0) model = o->levels[i].model;
  double low = o->size[1];
  if (model >= 0 && c->m->data.models) {
    const MeshModel *m = &c->m->data.models[model];
    low = 0;
    for (int i = 0; i < m->nv; i++) if (m->verts[i][1] > low) low = m->verts[i][1];
  }
  return (int)-low & 0xffff;
}

// Lost to the other side: it counts as destroyed, but nobody scores.
void combat_wreck(const Combat *c, CombatState *s, int i) {
  const Thing at = combat_object(c, s, i);
  Changed o = state_of(c, s, i);
  const int wreck = replacement(c, o.shape);
  explode(s, (int32_t)((uint32_t)at.x << 16), (int32_t)((uint32_t)s16(at.y) << 16), (int32_t)((uint32_t)at.z << 16), BLAST_HIT);
  o.set = true;
  o.hp = 0;
  if (wreck < 0) o.removed = true;
  else { o.shape = wreck; o.hp = c->shapes[wreck]->strength; o.has_y = true; o.y = settle(c, wreck); }
  s->scenery[i] = o;
  if (s->target == i) s->target = -1;
}

static void damage_object(const Combat *c, CombatState *s, int i, int weapon) {
  const int damage = c->m->data.weapons.items[weapon].strength;
  if (i >= c->object_count) {
    Aircraft *a = &s->aircraft[i - c->object_count];
    if (c->breaks) { hit_breaking(c, s, i, weapon); return; }
    if (a->falling) return; // the hit shows, but he is counted once
    const Strike hit = combat_strike(a->hp, damage, (a->bomber ? c->m->data.bomber : c->m->data.aircraft).points, false, 0, false);
    s->score += hit.score;
    if (hit.destroyed) {
      fell(a);
      if (s->target == i && !a->flown) s->target = -1; // of ours it stays in the lock as it falls
    } else a->hp = hit.hp;
    return;
  }
  Changed o = state_of(c, s, i);
  const int wreck = replacement(c, o.shape);
  const Strike hit = combat_strike(o.hp, damage, c->shapes[o.shape]->points, wreck >= 0, wreck >= 0 ? c->shapes[wreck]->strength : 0, c->original_scoring);
  s->score += hit.score;
  o.set = true;
  o.hp = hit.hp;
  if (hit.destroyed) {
    if (wreck < 0) o.removed = true;
    else { o.shape = wreck; o.has_y = true; o.y = settle(c, wreck); }
  }
  s->scenery[i] = o;
  if (hit.destroyed && s->target == i) s->target = -1;
}

static void move(const Combat *c, CombatState *s, int dt, const Plane3 *player) {
  fly(c, s, dt, player);
  const int step = combat_cannon_step(dt);
  for (int i = 0; i < ROUND_SLOTS; i++) {
    Round *r = &s->rounds[i];
    if (!r->set) continue;
    if (s->clock - r->expiry > 0) { r->set = false; continue; }
    r->moved = true;
    r->prev[0] = word16(r->x); r->prev[1] = word16(r->y); r->prev[2] = word16(r->z);
    r->x = add32(r->x, (int64_t)r->v[0] * step);
    r->y = add32(r->y, (int64_t)r->v[1] * step);
    r->z = add32(r->z, (int64_t)r->v[2] * step);
    if (r->y >= 0) { explode(s, r->x, 0, r->z, BLAST_CANNON); r->set = false; }
  }
  int kept = 0;
  for (int i = 0; i < s->missile_count; i++) {
    Missile n = s->missiles[i];
    if (n.grounded || s->clock - n.expiry > 0) continue;
    // 3CC1: it comes down one step after it has gone below the ground, so that its way can cross a runway, which is flat.
    if (n.m.y >= 65536) {
      n.m.y = 0;
      n.grounded = true;
      impact(c, s, n.m.x, n.m.y, n.m.z, n.weapon, BLAST_HIT);
      s->missiles[kept++] = n;
      continue;
    }
    Aim target = { 0 };
    bool has = false;
    const Decoy *lure = NULL;
    if (n.lure) { // drawn off: after the decoy, then the spot where it was last
      for (int k = 0; k < s->decoy_count; k++) if (s->decoys[k].id == n.lure) { lure = &s->decoys[k]; break; }
      target = lure ? (Aim){ word16(lure->x), word16(lure->y), word16(lure->z), { 0 } }
        : (Aim){ word16(n.aim[0]), word16(n.aim[1]), word16(n.aim[2]), { 0 } };
      has = true;
    } else if (n.target >= 0) {
      const Thing o = combat_object(c, s, n.target);
      // An aircraft is led by the high bytes of its nose vector.
      if (!o.gone || o.falling) {
        target = (Aim){ o.x, o.y, o.z, { 0 } };
        if (o.moving) for (int k = 0; k < 3; k++) target.lead[k] = o.v[k] >> 8;
        has = true;
      }
    }
    n.prev[0] = word16(n.m.x); n.prev[1] = word16(n.m.y); n.prev[2] = word16(n.m.z);
    const bool homing = combat_missile_step(c->t, &n.m, n.start, n.target >= 0, dt, s->clock, has ? &target : NULL, 4);
    if (!homing) n.target = -1;
    if (lure) { n.aim[0] = lure->x; n.aim[1] = lure->y; n.aim[2] = lure->z; }
    s->missiles[kept++] = n;
  }
  s->missile_count = kept;
  kept = 0;
  for (int i = 0; i < s->decoy_count; i++) {
    Decoy d = s->decoys[i];
    d.y = add32(d.y, (int64_t)dt * 65536);
    if (d.y < 0 && s->clock - d.expiry <= 0) s->decoys[kept++] = d;
  }
  s->decoy_count = kept;
  for (int i = 0; i < BLAST_SLOTS; i++) if (s->explosions[i].set && s->clock >= s->explosions[i].expiry) s->explosions[i].set = false;
}

// Whether the straight line from a to b passes through the box of half sizes h around 0.
static bool passes(const int a[3], const int b[3], const int h[3]) {
  double from = 0, to = 1;
  for (int i = 0; i < 3; i++) {
    const double d = b[i] - a[i];
    if (!d) { if (abs(a[i]) > h[i]) return false; continue; }
    const double one = (-h[i] - a[i]) / d, two = (h[i] - a[i]) / d;
    from = fmax(from, fmin(one, two));
    to = fmin(to, fmax(one, two));
  }
  return from <= to;
}

// Flying into an object (97EE): the projectiles' sweep, the box a quarter narrower. An aircraft
// moves as well, so for it the way of one plane past the other is followed, with its whole box:
// two fast planes would otherwise step over each other. was: the aircraft's places before.
// The original takes the player's plane for a point, and nothing happens to the other one. With the planes'
// damage on it is met by the plane's wings too, also as it falls, and is broken by it (owner, 2026-12-31).
enum { RAMMED_AGAIN = 200 }; // ticks
static void collide(const Combat *c, CombatState *s, const FlightState *f, int (*was)[3]) {
  const Plane3 p = plane_of(f);
  const int cur[3] = { word16(p.x), word16(p.y), word16(p.z) };
  int prev[3];
  memcpy(prev, s->has_last ? s->last : cur, sizeof prev);
  memcpy(s->last, cur, sizeof s->last);
  s->has_last = true;
  if (off_map(p.x, p.z, f)) return;
  const int total = c->object_count + s->aircraft_count;
  for (int i = 0; i < total && !s->crashed; i++) {
    const Thing o = combat_object(c, s, i);
    Aircraft *breaks = c->breaks && i >= c->object_count ? &s->aircraft[i - c->object_count] : NULL;
    if (o.gone && !(breaks && o.falling)) continue;
    if (breaks && s->clock < breaks->rammed) continue;
    const int *size = c->shapes[o.shape]->size;
    if (size[1] == 0) continue;
    const int at[3] = { o.x, o.y, o.z };
    if (i >= c->object_count) {
      const int *before = was[i - c->object_count];
      int a[3], b[3], room[3];
      for (int k = 0; k < 3; k++) room[k] = size[k] + (breaks ? c->shapes[c->air_shape]->size[k] / 2 : 0); // the player's is as large as a fighter
      for (int k = 0; k < 3; k++) { a[k] = s16(prev[k] - before[k]); b[k] = s16(cur[k] - at[k]); }
      if (passes(a, b, room)) {
        explode(s, p.x, p.y, p.z, BLAST_HIT);
        threat_rammed(s);
        if (breaks) {
          breaks->rammed = s->clock + RAMMED_AGAIN;
          breaks->hp = 1;
          if (breaks->hits < 2) breaks->hits = 2; // it mostly blows up, as on its third missile
          damage_object(c, s, i, 0);
        }
      }
      continue;
    }
    const int h[3] = { size[0] - (size[0] >> 2), size[1], size[2] - (size[2] >> 2) };
    s->crashed = combat_crosses(at, h, cur, prev);
  }
}

static void hits(const Combat *c, CombatState *s, const FlightState *f) {
  for (int k = 0; k < ROUND_SLOTS; k++) {
    Round *r = &s->rounds[k];
    if (!r->set || off_map(r->x, r->z, f)) continue;
    const int i = struck(c, s, r->x, r->y, r->z, r->prev, WEAPON_CANNON);
    if (i < 0) continue;
    explode(s, r->x, r->y, r->z, BLAST_CANNON);
    damage_object(c, s, i, WEAPON_CANNON);
    r->set = false;
  }
  int kept = 0;
  const int count = s->missile_count;
  for (int k = 0; k < count; k++) {
    const Missile m = s->missiles[k];
    const int i = off_map(m.m.x, m.m.z, f) ? -1 : struck(c, s, m.m.x, m.m.y, m.m.z, m.prev, m.weapon);
    if (i < 0) { s->missiles[kept++] = m; continue; }
    impact(c, s, m.m.x, m.m.y, m.m.z, m.weapon, BLAST_HIT);
    damage_object(c, s, i, m.weapon);
  }
  s->missile_count = kept;
}

// An object in the plane's view space: right, up and ahead in whole units.
static void seen(const FlightState *f, const Thing *o, double out[3]) {
  const double turn = 2 * JS_PI / 65536;
  const double h = -s16(f->heading) * turn, p = s16(f->pitch) * turn, b = -s16(f->bank) * turn; // compass, nose up, right wing down
  const double d[3] = { s16(o->x) - s16(f->x), -s16(o->y) - (f->alt + f->altFrac / 65536.0), s16(o->z) - s16(f->z) };
  const double ahead[3] = { js_sin(h) * js_cos(p), js_sin(p), js_cos(h) * js_cos(p) };
  const double right[3] = { js_cos(h), 0, -js_sin(h) }, up[3] = { -js_sin(h) * js_sin(p), js_cos(p), -js_cos(h) * js_sin(p) };
  const double x = right[0] * d[0] + right[1] * d[1] + right[2] * d[2], y = up[0] * d[0] + up[1] * d[1] + up[2] * d[2];
  const double co = js_cos(b), sn = js_sin(b);
  out[0] = x * co - y * sn;
  out[1] = y * co + x * sn;
  out[2] = ahead[0] * d[0] + ahead[1] * d[1] + ahead[2] * d[2];
}
// Is it being drawn: inside the range square and in the picture (by its largest half size).
static bool drawn(const Combat *c, const CombatState *s, const FlightState *f, int i, double v[3]) {
  const Thing o = combat_object(c, s, i);
  // Not the copy of an object wrapped across the edge of the map.
  if (abs(s16(o.x) - s16(f->x)) > 32767 || abs(s16(o.z) - s16(f->z)) > 32767) return false;
  // A plane flown by the advanced model stays in the lock until it blows up or comes down (owner, 2026-12-31); T lets go of it.
  const Aircraft *a = i >= c->object_count ? &s->aircraft[i - c->object_count] : NULL;
  if ((o.gone && !(a && a->flown && a->falling && !a->gone)) || outside_zone(whole(f->xExt, f->x), whole(f->zExt, f->z))) return false;
  const int reach = RANGE + f->alt;
  const int dx = abs(s16(o.x) - s16(f->x)), dz = abs(s16(o.z) - s16(f->z));
  if ((dx > dz ? dx : dz) > reach) return false;
  seen(f, &o, v);
  const int *size = c->shapes[o.shape]->size;
  int r = size[0] > size[1] ? size[0] : size[1];
  if (size[2] > r) r = size[2];
  return !(v[2] <= 0 || fabs(v[0]) - r > v[2] * SEEN_X || fabs(v[1]) - r > v[2] * SEEN_Y);
}
static double half_of(double v) { return floor(v / 2); }
static int candidate(const Combat *c, const CombatState *s, const FlightState *f) {
  const int kind = c->t->lock_class[s->weapon];
  if (kind != 0 && kind != 1) return -1;
  const int box = BOX[kind], far = c->t->range[s->weapon] + (c->t->range[s->weapon] >> 1);
  int found = -1;
  const int total = c->object_count + s->aircraft_count;
  for (int i = 0; i < total; i++) {
    const Thing o = combat_object(c, s, i);
    if (o.gone || o.wreck) continue; // destroyed objects are not picked again
    if (kind == 1 ? i >= c->object_count || o.code >= 0x69 || !c->t->eligible[o.code] : !air_code(o.code)) continue;
    double v[3];
    if (drawn(c, s, f, i, v) && half_of(v[0]) >= -box && half_of(v[0]) < box && half_of(v[1]) >= -box && half_of(v[1]) < box
        && half_of(v[2]) < far) found = i; // the last one wins
  }
  return found;
}
static void lock(const Combat *c, CombatState *s, const FlightState *f) {
  double v[3];
  if (s->target < 0 || !drawn(c, s, f, s->target, v)) s->target = candidate(c, s, f);
  const bool now = s->target >= 0 && drawn(c, s, f, s->target, v);
  const double depth = now ? half_of(v[2]) : 0;
  s->near = now && depth < 400;
  s->launch_ready = now && depth >= 400 && depth <= c->t->range[s->weapon] && s->missile_count < MISSILE_SLOTS;
}

static void fire(const Combat *c, CombatState *s, const FlightState *f) {
  const Plane3 p = plane_of(f);
  const int w = s->weapon;
  if (!loaded(s, w)) return;
  // Damage to the weapon system (3A41): the launch finds it cannot and goes back to the cannon.
  if (w != WEAPON_CANNON && (s->damage & DAMAGE_CANNON_ONLY)) { s->weapon = WEAPON_CANNON; s->target = -1; return; }
  if (w == WEAPON_CANNON) {
    int slot = 0;
    while (slot < ROUND_SLOTS && s->rounds[slot].set) slot++;
    if (slot == ROUND_SLOTS || s->clock < s->gun_ready) return;
    s->gun_ready = s->clock + CANNON_GAP;
    Round *r = &s->rounds[slot];
    *r = (Round){ true, p.x, p.y, p.z, { 0 }, { word16(p.x), word16(p.y), word16(p.z) }, s->clock + CANNON_LIFE, false };
    combat_cannon_direction(c->t, p.flight_pitch, p.flight_heading, r->v);
    if (c->counting) s->cannon--;
    return;
  }
  if (s->missile_count >= MISSILE_SLOTS) return;
  const bool rear = c->t->speed[w] < 0;
  const int pitch = rear ? p.pitch ^ 0x7fe : p.pitch, heading = rear ? p.heading ^ 0x400 : p.heading, bank = p.bank;
  Missile m = { .m = { p.x, p.y, p.z, pitch, heading, bank, 0, (heading << 5) & 0xffff, 0, { 0 }, abs(c->t->speed[w]), 0xff },
    .weapon = w, .target = rear ? -1 : s->target, .expiry = s->clock + c->t->life[w], .start = s->clock + GUIDE_AFTER };
  combat_forward(c->t, pitch, heading, m.m.v);
  if (w < 6) { // carried under the wings: to one side, then the other
    const double turn = JS_PI / 1024, h = heading * turn, q = pitch * turn, b = bank * turn;
    const double level[3] = { js_cos(h), 0, -js_sin(h) }, up[3] = { js_sin(h) * js_sin(q), -js_cos(q), js_cos(h) * js_sin(q) };
    int64_t side[3];
    for (int k = 0; k < 3; k++) side[k] = (int64_t)js_round((level[k] * js_cos(b) + up[k] * js_sin(b)) * 32767) * 84 * s->side;
    m.m.x = add32(m.m.x, side[0]);
    m.m.y = add32(m.m.y, side[1]);
    m.m.z = add32(m.m.z, side[2]);
    s->side = -s->side;
  }
  m.prev[0] = word16(m.m.x); m.prev[1] = word16(m.m.y); m.prev[2] = word16(m.m.z);
  s->missiles[s->missile_count++] = m;
  // A missile sent at an aircraft warns it (3AF5).
  const int j = m.target < 0 ? -1 : m.target - c->object_count;
  if (j >= 0 && j < s->aircraft_count) s->aircraft[j].hunted = true;
  if (c->counting) s->stores[w]--;
}

static void decoy(CombatState *s, const FlightState *f, bool flare) {
  int *left = flare ? &s->flare : &s->chaff;
  if (!*left) return;
  const Plane3 p = plane_of(f);
  (*left)--;
  add_decoy(s, flare, p.x, p.y, p.z);
  threat_decoyed(s, &s->decoys[s->decoy_count - 1]);
}

static void keys(const Combat *c, CombatState *s, const FlightState *f, const CombatControls *controls) {
  if (controls->next) {
    int w = s->weapon;
    do { w = w >= WEAPON_CANNON ? 0 : w + 1; } while (!loaded(s, w) && w != s->weapon);
    s->weapon = w;
    s->target = -1;
    s->near = s->launch_ready = false;
  }
  if (controls->fire) fire(c, s, f);
  if (controls->chaff) decoy(s, f, false);
  if (controls->flare) decoy(s, f, true);
  if (controls->search) { s->target = -1; lock(c, s, f); }
  if (controls->radar) s->range = (s->range + 1) % 4;
}

// A mission's ground units as they are now. A wreck is no unit any more: the original moves what is
// destroyed to a list of its own (9940), which neither the radar nor the launchers' code reads.
static int ground_units(const Combat *c, const CombatState *s, Unit *out) {
  if (c->m->units_from < 0) return 0;
  int n = 0;
  for (int i = c->m->units_from; i < c->object_count && n < MAX_UNITS; i++) {
    const Thing o = combat_object(c, s, i);
    int x, y, z;
    placed_xyz(c, i, &x, &y, &z); // the height it was placed at, not a wreck's
    out[n++] = (Unit){ c->shapes[placed_at(c, i)->type]->code, o.x, y, o.z, i, o.gone || o.wreck };
  }
  return n;
}

// The radar reads five of the original's lists (315C). A mission's units go to a list by their type (4EE7), and
// these types to others (2F22, 2F26, 2F2A): the train's cars, some of the vehicles and ships, and the launchers.
static bool off_radar(int code) { return (code >= 0x5a && code <= 0x5f) || code == 0x45 || code == 0x46 || code == 0x55 || code == 0x64; }

void combat_advance(const Combat *c, CombatState *s, const FlightState *flight, const CombatControls *controls, int ticks) {
  static const CombatControls none = { 0 };
  const int dt = ticks < 1 ? 1 : ticks > 25 ? 25 : ticks;
  s->clock += dt;
  // The plane as the enemy sees it.
  Plane3 plane = plane_of(flight);
  combat_forward(c->t, plane.pitch, plane.heading, plane.v);
  plane.speed = flight->speed;
  plane.outside = outside_zone(whole(flight->xExt, flight->x), whole(flight->zExt, flight->z));
  int was[MAX_AIRCRAFT][3];
  for (int j = 0; j < s->aircraft_count; j++) {
    was[j][0] = word16(s->aircraft[j].m.x); was[j][1] = word16(s->aircraft[j].m.y); was[j][2] = word16(s->aircraft[j].m.z);
  }
  drive(c, s, dt, &plane);
  breakup_fly(c, s, dt);
  move(c, s, dt, &plane);
  // Nothing can be hit from outside the war zone.
  if (!plane.outside) hits(c, s, flight);
  collide(c, s, flight, was);
  threat_fly(c->t, s, &plane, dt, explode_hit);
  threat_burn(s, &plane, explode_burn);
  s->repaired = beat(s, dt, CHECK_BEAT) && threat_repaired(s);
  Unit ground[MAX_UNITS];
  const int units = ground_units(c, s, ground);
  s->threat = !plane.outside && threat_threatened(s, &plane, ground, units);
  // Ground launchers: the quick mission has none.
  if (c->m->units_from >= 0 && !plane.outside) {
    const Unit *left = beat(s, dt, BEAT) ? threat_launch(c->t, s, &plane, ground, units) : NULL;
    if (left) {
      Changed o = state_of(c, s, left->i);
      o.set = true;
      o.removed = true;
      s->scenery[left->i] = o;
      if (s->target == left->i) s->target = -1;
    }
  }
  lock(c, s, flight);
  keys(c, s, flight, controls ? controls : &none);
  if (s->missile_count) s->tracked = s->clock;
  if (plane.outside) s->target = -1; // nothing to lock from outside the war zone
}

void combat_hurt(const CombatState *s, FlightState *flight, int ticks) {
  if (s->crashed || s->nuked) { flight->ending = 1; flight->reason = s->crashed ? REASON_OBJECT : REASON_NUKED; return; }
  const int fire = DAMAGE_FUEL_LEAK | DAMAGE_FATAL;
  if (s->damage & DAMAGE_ENGINE) flight->engine |= 8;
  if (s->damage & fire) flight->fuel = flight->fuel - 8 * ticks > 0 ? flight->fuel - 8 * ticks : 0; // 42ED: from the fuel's high word
}

// ---- what is drawn ------------------------------------------------------------------------------
void combat_view(const Combat *c, const CombatState *s, CombatView *out) {
  memset(out, 0, sizeof *out);
  out->s = s;
  out->clock = s->clock;
  out->weapon = s->weapon;
  out->score = s->score;
  out->kills = s->kills;
  out->damage = s->damage;
  out->broken = s->broken;
  out->fire_lamps = s->fire_lamps;
  out->crashed = s->crashed;
  out->threat = s->threat;
  out->ecm = s->ecm;
  out->stealth = s->stealth;
  out->lok = s->clock < s->lock_until;
  out->lch = s->clock < s->launch_until;
  out->hud_dead = s->gutted;
  const Texts *text = &c->m->data.text;
  const Warning w = s->clock < s->warn ? s->warning : WARN_NONE;
  const char *said = w == WARN_EJECT ? text->eject : w == WARN_INFRARED ? text->infrared : w == WARN_RADAR ? text->radar
    : w == WARN_CLOSING ? text->closing : w == WARN_STRUCTURE ? text->structure : w == WARN_REPAIRED ? text->diagnostics : s->clock < s->splash && s->clock >= s->warn ? text->splash : NULL;
  out->message = said && said[0] ? said : NULL;
  out->message_yields = w == WARN_STRUCTURE || w == WARN_REPAIRED;
  const int kind = c->t->lock_class[s->weapon];
  const int count = s->weapon == WEAPON_CANNON ? s->cannon * 10 : s->stores[s->weapon];
  out->sight = s->weapon == WEAPON_CANNON ? SIGHT_GUN : kind == 0 ? SIGHT_AIR : SIGHT_CROSS;
  snprintf(out->count, sizeof out->count, "%0*d", s->weapon == WEAPON_CANNON ? 4 : 2, count);
  if (s->target >= 0 && !(s->damage & DAMAGE_NO_TARGET_INFO)) {
    const Thing o = combat_object(c, s, s->target);
    out->target = (HudTarget){ true, s16(o.x), o.y > 32767 ? o.y - 65536 : o.y, s16(o.z) };
  }
  out->ready = s->launch_ready;
  out->near = s->near;
  out->arm = s->launch_ready;
  out->cannon = s->cannon * 10;
  out->chaff = s->chaff;
  out->flare = s->flare;
  out->range = RANGES[s->range];
  // The radar: the aircraft, what the launchers have fired (2F58), then a mission's ground units.
  for (int j = 0; j < s->aircraft_count; j++) {
    const Aircraft *a = &s->aircraft[j];
    if (!a->gone) out->contacts[out->contact_count++] = (Contact){ a->m.x, a->m.y, a->m.z };
  }
  for (int i = 0; i < s->incoming_count; i++) if (s->incoming[i].seeker == SEEKER_NONE) {
    out->contacts[out->contact_count++] = (Contact){ s->incoming[i].m.x, s->incoming[i].m.y, s->incoming[i].m.z };
  }
  Unit ground[MAX_UNITS];
  const int units = ground_units(c, s, ground);
  for (int i = 0; i < units; i++) if (!ground[i].gone && !off_radar(ground[i].code)) {
    out->contacts[out->contact_count++] = (Contact){ s16(ground[i].x) * 65536, s16(ground[i].y) * 65536, s16(ground[i].z) * 65536 };
  }
}
