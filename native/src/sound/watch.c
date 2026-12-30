#include "watch.h"
#include <math.h>
#include <stdint.h>

// On the ground, and fast enough to be heard touching it (the original's 28h).
enum { GROUND = 20, ROLLING_SPEED = 40 };
// The original warns of a missile between these distances whose heading is within 7Eh of the
// way to the plane, 4096 to the circle (3889, 38C1).
enum { WARNING_NEAR = 1024, WARNING_FAR = 3397, WARNING_CONE = 0x7E };

static int place(int32_t v) { return (int16_t)(uint16_t)((uint32_t)v >> 16); }

static void send(SoundReport report, void *context, SoundKind kind, int x, int y, int z) {
  report(context, &(SoundEvent){ .kind = kind, .x = x, .y = y, .z = z });
}

// How far off the plane a missile's heading is, 4096 to the circle; -1 when none warns.
static int warning_of(const CombatState *s, int x, int y, int z) {
  int best = -1;
  double nearest = (double)WARNING_FAR * WARNING_FAR;
  for (int i = 0; i < s->incoming_count; i++) {
    const Incoming *m = &s->incoming[i];
    const int at_y = -place(m->m.y);
    const double east = x - place(m->m.x), up = y - at_y, north = z - place(m->m.z);
    const double far = east * east + up * up + north * north;
    if (far >= nearest || far < (double)WARNING_NEAR * WARNING_NEAR || at_y <= 128) continue;
    const double went_east = place(m->m.x) - (int16_t)m->prev[0], went_north = place(m->m.z) - (int16_t)m->prev[2];
    if (went_east == 0 && went_north == 0) continue;
    double off = fabs(atan2(east, north) - atan2(went_east, went_north)) * 2048 / 3.14159265358979323846;
    if (off > 2048) off = 4096 - off;
    if (off >= WARNING_CONE) continue;
    nearest = far;
    best = (int)off;
  }
  return best;
}

void sound_watch(SoundWatch *w, const CombatState *s, const FlightState *f, const CombatControls *controls,
                 bool chute, SoundView view, SoundReport report, void *context, SoundFrame *frame) {
  const int x = (int16_t)(uint16_t)f->x, y = (int)f->alt, z = (int16_t)(uint16_t)f->z;
  if (w->started && !chute) { // nothing of the cockpit once the pilot is out
    if (s->gun_ready != w->gun_ready) send(report, context, SOUND_CANNON, x, y, z);
    if (s->missile_count > w->missiles) send(report, context, SOUND_MISSILE, x, y, z);
    if (s->decoy_id != w->decoy_id && (controls->chaff || controls->flare)) send(report, context, SOUND_DECOY, x, y, z);
    // The switches click, each when it works (9F92-A090); the next weapon has a sound of its own (9FCB).
    if (((f->devices ^ w->devices) & 0x0202) || ((f->modes ^ w->modes) & 2) || ((f->pilot ^ w->pilot) & 2)
        || (f->auto_ & ~w->auto_ & 2) || s->ecm != w->ecm || s->stealth != w->stealth || controls->radar || controls->search)
      send(report, context, SOUND_VIEW, x, y, z);
    if (s->weapon != w->weapon) send(report, context, SOUND_SELECT, x, y, z);
    if (s->target >= 0 && s->target != w->target) send(report, context, SOUND_LOCK, x, y, z);
    if (w->ground_alt > GROUND && f->alt <= GROUND && f->speed >= ROLLING_SPEED && !f->ending)
      send(report, context, SOUND_ROLLING, x, y, z);
  }
  if (w->started) {
    for (int i = 0; i < BLAST_SLOTS; i++) {
      const Blast *b = &s->explosions[i], *old = &w->blasts[i];
      if (!b->set || b->silent || (old->set && old->expiry == b->expiry && old->x == b->x && old->y == b->y && old->z == b->z)) continue;
      send(report, context, b->kind == BLAST_HIT ? SOUND_EXPLOSION : b->kind == BLAST_CANNON ? SOUND_CANNON_HIT : SOUND_BLAST,
           place(b->x), -place(b->y), place(b->z));
    }
    if (chute && !w->chute) send(report, context, SOUND_EJECT, x, y, z);
    if (f->ending && !w->ending)
      send(report, context, !chute && f->reason == REASON_NUKED ? SOUND_NUKED : !chute && f->reason != REASON_NONE ? SOUND_CRASH : SOUND_LANDED, x, y, z);
  }
  w->started = true;
  w->devices = (int)f->devices;
  w->modes = (int)f->modes;
  w->pilot = (int)f->pilot;
  w->auto_ = (int)f->auto_;
  w->ecm = s->ecm;
  w->stealth = s->stealth;
  w->weapon = s->weapon;
  w->chute = chute;
  w->ending = (int)f->ending;
  w->ground_alt = (int)f->alt;
  w->gun_ready = s->gun_ready;
  w->missiles = s->missile_count;
  w->decoy_id = s->decoy_id;
  w->target = s->target;
  for (int i = 0; i < BLAST_SLOTS; i++) w->blasts[i] = s->explosions[i];
  *frame = (SoundFrame){
    .view = f->ending ? HEARD_COCKPIT : chute ? HEARD_FAR : view,
    // A dead engine is heard running down: the throttle falls by itself (50BB), and at 0 it is silent.
    .engine = !chute && !f->ending, .throttle = (int)f->throttle, .load = (int)f->g,
    // The alarm is for fatal damage only (42F9); lesser hits have no sound of their own.
    .alarm = (s->damage & DAMAGE_FATAL) && !chute && !f->ending,
    .x = x, .y = y, .z = z, .warning = chute || f->ending ? -1 : warning_of(s, x, y, z),
  };
}
