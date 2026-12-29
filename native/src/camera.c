// The camera of the middle display's third page (X.EXE: B5F8-B72B).
#include <math.h>

#include "combat/combat.h"
#include "jsmath.h"
#include "picture.h"

enum { NOISE_AFTER = 50 }; // ticks of static once the missile is gone (B64B)

// The original's: on the missile fired last, looking the way it flies.
static CameraState on_missile(const Scene *scene, Scene *look) {
  const CombatState *fight = scene->combat ? scene->combat->s : NULL;
  if (!fight) return CAMERA_LOST;
  if (!fight->missile_count) return fight->tracked && fight->clock - fight->tracked < NOISE_AFTER ? CAMERA_NOISE : CAMERA_LOST;
  const Mover *m = &fight->missiles[fight->missile_count - 1].m;
  const double degrees = 360.0 / 2048;
  look->eye = (Body){ m->x / 65536.0, m->z / 65536.0, -m->y / 65536.0, m->heading * degrees, -m->pitch * degrees, -m->bank * degrees };
  look->rides = fight->missile_count;
  return CAMERA_ON;
}

// Ours, parked (owner, 2026-12-29; perhaps an option later): the target seen close up from the
// plane's side. Only --target-camera shows it.
static CameraState on_target(const Scene *scene, Scene *look) {
  enum { AWAY = 250 };
  const CombatView *combat = scene->combat;
  if (!combat || !combat->target.set) return CAMERA_LOST;
  const double dx = combat->target.x - scene->eye.x, dz = combat->target.z - scene->eye.z;
  const double up = -combat->target.y - scene->eye.altitude, flat = sqrt(dx * dx + dz * dz);
  const double length = sqrt(flat * flat + up * up), back = length > AWAY ? 1 - AWAY / length : 0;
  look->eye.x += dx * back;
  look->eye.z += dz * back;
  look->eye.altitude += up * back;
  look->eye.heading = atan2(dx, dz) * 180 / JS_PI;
  look->eye.pitch = atan2(up, flat) * 180 / JS_PI;
  look->eye.bank = 0;
  return CAMERA_ON;
}

CameraState camera_scene(const Scene *scene, Scene *look) {
  *look = *scene;
  look->external = true; // the player's plane can be in the picture
  look->plane = scene->eye;
  return scene->target_camera ? on_target(scene, look) : on_missile(scene, look);
}

bool camera_shown(const Scene *scene, Scene *look) {
  return scene->page[1] == 2 && !scene->external && !scene->bare && !scene->ejected && !scene->eject_armed
    && !(scene->combat && (scene->combat->broken & DISPLAY_WEAPONS)) && camera_scene(scene, look) == CAMERA_ON;
}
