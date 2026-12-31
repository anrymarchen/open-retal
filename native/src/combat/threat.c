// The enemy (port of src/combat/threat.js): ground launchers, attacking aircraft, their missiles,
// what a hit breaks and how decoys draw a missile off (docs/combat.md).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "combat.h"

enum { LAUNCHER = 0x64, FIRST_LAUNCH = 2000, LOW = 75 };
enum { HIT_BOX = 40, MISSILE = 9 }; // its own entry in the life and speed tables
enum { WARN_TIME = 200, BURN_TIME = 0x600 };
// An attack (377D, 3823): the headings and speeds it flies.
enum { TOO_NEAR = 4, NOT_BEFORE = 200, IR_FROM = 0x10, IR_SPAN = 0x52, CHASE = 0xa0, SLOWEST = 0xc00, FASTEST = 0x1500 };
enum { NOSE_ON = 0x48 };             // 13 degrees; with HAULING it fires as often as the original (docs/combat.md)
static const double HAULING = 0.25;  // radians between its nose and its way

// How near an aircraft must be to attack (the high word of the squared distance, 3780-37A7).
// Stealth brings it in; the jammer can be heard from far off, stealth or not.
static int near_of(const CombatState *s) {
  int near = 0x200 + ((s->level * 0x20 + (s->far_theatre ? 0x78 : 0)) & 0xff);
  if (!s->ecm) near += -0x1da + (s->stealth ? 0 : 0x9e);
  return near;
}

int combat_random(CombatState *s) { s->seed = (int)(((int64_t)s->seed * 25173 + 13849) % 65536); return s->seed >> 8; }

static void warn(CombatState *s, Warning w) { s->warning = w; s->warn = s->clock + WARN_TIME; }

// The cockpit's three displays: a damaged plane can lose one (4380), 3 chances in 8.
static void break_display(CombatState *s) {
  const int r = combat_random(s);
  if (r < 0x60) s->broken |= r < 0x20 ? DISPLAY_MAP : r < 0x40 ? DISPLAY_WEAPONS : DISPLAY_RADAR;
}

static void hit(CombatState *s) {
  const int a = combat_random(s), b = combat_random(s);
  // The low byte puts systems out, the high byte only marks them hit (F1F4-F21E): the first hit
  // puts out few, every hit marks several, so a damaged plane always shows warnings.
  if (s->damage) break_display(s); // F219
  s->damage |= (s->damage ? a : a & b & 0x7e) | (b << 8);
}
// The first hit breaks little and never fatally (F206); any later one may set any bit.
void threat_damaged(CombatState *s) {
  const int before = s->damage;
  hit(s);
  // What the damage says on the panel.
  const int fresh = s->damage & ~before;
  if (fresh & DAMAGE_FATAL) warn(s, WARN_EJECT);
  else if (fresh & DAMAGE_FUEL_LEAK) warn(s, WARN_STRUCTURE);
}

// F1EE-F21E: an aircraft in the way ends nothing; it damages like a hit on a damaged plane.
void threat_rammed(CombatState *s) {
  if (!s->damage) s->damage = 0x100;
  threat_damaged(s);
}

// F1A9-F1C1: what was only hit, not put out, works again.
bool threat_repaired(CombatState *s) {
  const int out = s->damage & 0xff, marked = s->damage >> 8;
  if ((out & marked) == marked) return false;
  s->damage = out | (out & marked) << 8;
  s->warning = WARN_REPAIRED;
  s->warn = s->clock + 250;
  return true;
}

// A fire (42CC): with a fuel leak or a fatal hit, explosions on the plane at random intervals,
// half as far apart with both. A leak that has burnt BURN_TIME after the first damage puts every
// system out, the HUD too, and from then on each explosion may take another display.
void threat_burn(CombatState *s, const Plane3 *plane, Explode explode) {
  if (!(s->damage & 0xff)) { s->fire_at = s->clock + BURN_TIME; s->blast_at = s->clock; return; }
  const int fire = s->damage & (DAMAGE_FUEL_LEAK | DAMAGE_FATAL);
  if (!fire || s->clock < s->blast_at) return;
  if ((fire & DAMAGE_FUEL_LEAK) && s->clock >= s->fire_at) {
    s->damage |= 0xff;
    s->gutted = true;
    s->fire_lamps = 3;
    break_display(s);
  }
  // The FIRE lamps come on one or both (4343), and EJECT, or the damage message, stays up.
  if (!s->fire_lamps) s->fire_lamps = combat_random(s) & 3;
  warn(s, fire & DAMAGE_FATAL ? WARN_EJECT : WARN_STRUCTURE);
  const int wait = (combat_random(s) & 0x38) + 10;
  s->blast_at = s->clock + (fire == (DAMAGE_FUEL_LEAK | DAMAGE_FATAL) ? wait : wait * 2);
  explode(s, plane->x, plane->y, plane->z);
}

static void missile(const CombatTables *t, CombatState *s, int32_t x, int32_t y, int32_t z, int pitch, int heading, int bank, int seeker) {
  if (s->incoming_count < MAX_INCOMING) {
    Incoming *m = &s->incoming[s->incoming_count++];
    memset(m, 0, sizeof *m);
    m->m = (Mover){ x, y, z, pitch, heading, bank, 0, (heading << 5) & 0xffff, 0, { 0 }, abs(t->speed[MISSILE]), s->ecm ? 0x7f : 0xff };
    combat_forward(t, pitch, heading, m->m.v);
    m->homing = true;
    m->expiry = s->clock + t->life[MISSILE];
    m->start = s->clock + (s->ecm ? 0x14 : 0); // under ECM slower to home, a launcher's too (3B1D)
    s->launch_until = s->clock + 0x50;         // 3B22
    m->seeker = seeker;
  }
  warn(s, seeker == SEEKER_INFRARED ? WARN_INFRARED : WARN_RADAR);
}

static int clamp_speed(int target) { return target < SLOWEST ? SLOWEST : target > FASTEST ? FASTEST : target; }
static int towards(int speed, int target, int dt) { const int v = clamp_speed(target); return v < speed ? v + 4 * dt : v - 4 * dt; }

void threat_steer(const CombatTables *t, Aircraft *a, int dt, const int point[3], const Jink *jink) {
  if (!a->flown) { combat_steer(t, &a->m, dt, point, 0, jink); return; }
  memcpy(a->goal, point, sizeof a->goal);
  if (jink && combat_hard(t, &a->m, point)) {
    const int low = jink->random(jink->context), high = jink->random(jink->context);
    combat_jink(&a->m, low, high, jink->level);
  }
}

// The original looks only at the heading. A plane with weight sweeps its nose past the target on the way elsewhere, so it
// also has to have it at the right height, and its wings must not be hauling it round.
static bool settled(const CombatTables *t, const Aircraft *a, const int off[3]) {
  const int up = (combat_atan2(t, off[1], (int)sqrt((double)off[0] * off[0] + (double)off[2] * off[2])) - a->m.pitch + 1024) & 0x7ff;
  return abs(up - 1024) <= NOSE_ON && fabs((double)a->flight.air.lead) < HAULING;
}

bool threat_attack(const CombatTables *t, CombatState *s, Aircraft *a, const Plane3 *player, int dt, bool beat, const Jink *jink) {
  const int at[3] = { word16(player->x), word16(player->y), word16(player->z) };
  const int off[3] = { s16(at[0] - word16(a->m.x)), s16(at[1] - word16(a->m.y)), s16(at[2] - word16(a->m.z)) };
  const int d = (int)(((int64_t)off[0] * off[0] + (int64_t)off[1] * off[1] + (int64_t)off[2] * off[2]) / 65536);
  if (!a->attacking) {
    if (d >= near_of(s) || d < TOO_NEAR || s->clock < NOT_BEFORE || !beat) return true;
    a->attacking = true;
    a->firing = false;
    warn(s, WARN_CLOSING);
  }
#define PATROL() (a->attacking = false, a->firing = false, true)
  if (a->firing) {
    if (a->left > 0) {
      missile(t, s, a->m.x, a->m.y, a->m.z, a->m.pitch, a->m.heading, a->m.bank, a->infrared ? SEEKER_INFRARED : SEEKER_RADAR);
      a->left--;
    }
    return PATROL();
  }
  if (d == 0) return PATROL();
  const int span = (d - IR_FROM) & 0xffff;
  const int error = abs((combat_atan2(t, off[0], off[2]) & 0x7ff) - a->m.heading);
  Aircraft n = *a;
  threat_steer(t, &n, dt, at, jink);
  n.infrared = span < IR_SPAN;
  if (span >= CHASE || player->outside) {
    if (s16(word16(n.m.y)) < -256) { n.m.speed = towards(n.m.speed, 0x6300, dt); *a = n; return false; }
    *a = n;
    return PATROL();
  }
  if (error >= 0x7e) { n.m.speed = towards(n.m.speed, 0x6300, dt); *a = n; return false; }
  // Flown by the advanced model it keeps off the ground itself, so it is the plane being down there that ends it.
  if (s16(n.flown ? at[1] : word16(n.m.y)) >= -128) { *a = n; return PATROL(); }
  if (error >= 0x54) { *a = n; return false; }
  s->lock_until = s->clock + 0x32; // its nose is on the plane (38E1)
  n.m.speed = towards(n.m.speed, player->speed + 0x10, dt);
  n.firing = error <= 1 && (!n.flown || settled(t, a, off));
  *a = n;
  return false;
#undef PATROL
}

// A launcher fires from farther the higher the level (3FAC).
static const Unit *launcher(const Unit *units, int count, int px, int pz, int level) {
  const int reach = (level + 1) * 1024;
  for (int i = 0; i < count; i++) {
    const Unit *u = &units[i];
    if (u->code == LAUNCHER && !u->gone && abs(s16(u->x - px)) <= reach && abs(s16(u->z - pz)) <= reach) return u;
  }
  return NULL;
}

// The THREAT lamp. The original's own rule is not found yet: here it is a missile on its way, or
// an aircraft or SAM launcher near enough to attack.
bool threat_threatened(const CombatState *s, const Plane3 *plane, const Unit *units, int count) {
  if (s->incoming_count) return true;
  const int px = word16(plane->x), py = word16(plane->y), pz = word16(plane->z);
  for (int i = 0; i < s->aircraft_count; i++) {
    const Aircraft *a = &s->aircraft[i];
    if (a->gone || a->falling) continue;
    const int64_t dx = s16(px - word16(a->m.x)), dy = s16(py - word16(a->m.y)), dz = s16(pz - word16(a->m.z));
    if ((double)(dx * dx + dy * dy + dz * dz) / 65536 < near_of(s)) return true;
  }
  return launcher(units, count, px, pz, s->level) != NULL;
}

// At most one launch a frame: the launcher itself leaves the ground as the missile.
const Unit *threat_launch(const CombatTables *t, CombatState *s, const Plane3 *plane, const Unit *units, int count) {
  if (s->clock < FIRST_LAUNCH || -(plane->y >> 16) <= LOW) return NULL;
  const int px = word16(plane->x), py = word16(plane->y), pz = word16(plane->z);
  const Unit *unit = launcher(units, count, px, pz, s->level);
  if (!unit) return NULL;
  const int dx = s16(px - unit->x), dy = s16(py - unit->y), dz = s16(pz - unit->z);
  const int heading = combat_atan2(t, dx, dz) & 0x7fe;
  const int pitch = combat_atan2(t, dy, abs(dx) > abs(dz) ? abs(dx) : abs(dz)) & 0x7fe;
  missile(t, s, (int32_t)((uint32_t)unit->x << 16), (int32_t)((uint32_t)s16(unit->y) << 16), (int32_t)((uint32_t)unit->z << 16), pitch, heading, 0, SEEKER_NONE);
  return unit;
}

void threat_fly(const CombatTables *t, CombatState *s, const Plane3 *plane, int dt, Explode explode) {
  int kept = 0;
  const int count = s->incoming_count;
  for (int i = 0; i < count; i++) {
    Incoming n = s->incoming[i];
    if (s->clock - n.expiry > 0) continue;
    // A missile drawn off follows its decoy, and then the spot where the decoy was last.
    const Decoy *d = NULL;
    if (n.decoy) for (int k = 0; k < s->decoy_count; k++) if (s->decoys[k].id == n.decoy) { d = &s->decoys[k]; break; }
    Aim target = { 0 };
    if (!n.decoy) {
      target = (Aim){ word16(plane->x), word16(plane->y), word16(plane->z), { plane->v[0] >> 8, plane->v[1] >> 8, plane->v[2] >> 8 } };
    } else if (d) target = (Aim){ word16(d->x), word16(d->y), word16(d->z), { 0 } };
    else target = (Aim){ word16(n.aim[0]), word16(n.aim[1]), word16(n.aim[2]), { 0 } };
    n.prev[0] = word16(n.m.x); n.prev[1] = word16(n.m.y); n.prev[2] = word16(n.m.z);
    n.homing = combat_missile_step(t, &n.m, n.start, n.homing, dt, s->clock, &target, s->ecm ? 3 : 4);
    if (d) { n.aim[0] = d->x; n.aim[1] = d->y; n.aim[2] = d->z; }
    // Outside the war zone the plane cannot be hit (F1C6).
    const int at[3] = { word16(plane->x), word16(plane->y), word16(plane->z) }, box[3] = { HIT_BOX, HIT_BOX, HIT_BOX };
    const int now[3] = { word16(n.m.x), word16(n.m.y), word16(n.m.z) };
    if (!plane->outside && combat_crosses(at, box, now, n.prev)) {
      explode(s, plane->x, plane->y, plane->z);
      threat_damaged(s);
      continue;
    }
    if (n.m.y < 0) { s->incoming[kept++] = n; continue; }
    explode(s, n.m.x, 0, n.m.z);
  }
  s->incoming_count = kept;
}

// A new decoy draws off the first missile still after the plane that it can fool: chaff a radar
// missile, a flare an infrared one, either a launcher's.
void threat_decoyed(CombatState *s, const Decoy *decoy) {
  for (int i = 0; i < s->incoming_count; i++) {
    Incoming *m = &s->incoming[i];
    if (m->decoy || !m->homing) continue;
    if (m->seeker != SEEKER_NONE && (m->seeker == SEEKER_INFRARED) != decoy->flare) continue;
    m->decoy = decoy->id;
    m->aim[0] = decoy->x; m->aim[1] = decoy->y; m->aim[2] = decoy->z;
    return;
  }
}
