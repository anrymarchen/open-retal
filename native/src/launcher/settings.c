#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "settings.h"

enum { PHASES = 8 }; // the longest wars, the Middle East's and Europe's, and their end

// Name in the file, default, largest value. The defaults of the looks are the pictures' presets
// (highres/shared.h); cloud shadows 1 is "as the look has it" (none in the sunset ride).
typedef struct { const char *name; int def, max; } Key;
#define ADVANCED(p, shadows, ground) \
  { p "resolution", 1, 1 }, { p "distance", 1, 1 }, { p "shadows", shadows, 1 }, { p "shallows", 1, 1 }, { p "ground", ground, 1 }, \
  { p "clouds", 1, 1 }, { p "cloud-shadows", 1, 1 }, { p "edges", 0, 1 }, { p "ground-dots", 2, 2 }, { p "gear", 1, 1 }
#define VOLUME(name) { "volume." name, 100, VOLUME_MAX }
static const Key KEYS[SET_COUNT] = {
  { "look", LOOK_PLUS, LOOK_GROUPS - 1 }, { "scenery", 0, 3 }, { "fullscreen", 0, 1 }, { "original.resolution", 0, 1 },
  { "original.plane-shadows", 0, 1 }, { "original.clutter", 1, 1 }, { "original.gear", 0, 1 }, ADVANCED("enhanced.", 0, 0), ADVANCED("plus.", 1, 1),
  { "original-flight", 0, 1 }, { "turn", 0, 3 }, { "music", DEVICE_ADLIB, DEVICE_CM32L }, { "engine", 0, 1 },
  { "replacement-sounds", 0, 1 }, { "god", 0, 1 }, { "ammo", 0, 1 }, { "advanced-flight", 1, 1 }, { "device", 0, 1 },
  { "effects", EFFECTS_BLASTER, EFFECTS_SPEAKER }, { "advanced-sounds", 1, 1 }, VOLUME("all"), VOLUME("effects"), VOLUME("music"), VOLUME("replaced"),
  VOLUME("wind"), VOLUME("engine-outside"), VOLUME("engine"), VOLUME("warning"), VOLUME("explosion-far"), VOLUME("explosion-middle"), VOLUME("explosion"), VOLUME("beep"), VOLUME("view"), VOLUME("lock"), VOLUME("cannon"), VOLUME("decoy"), VOLUME("missile"), VOLUME("rolling"), VOLUME("damage"), VOLUME("crash"), VOLUME("eject"), VOLUME("landed"),
  { "unlock-missions", 0, 1 }, { "zulu-random", 0, 1 }, { "zulu-enemies", 22, 63 }, { "zulu-ammo", 1, 1 }, { "hints", 0, 1 }, { "phase", 0, PHASES - 1 }, { "finale", 0, 2 },
  { "plane-damage", 1, 1 }, { "original.vanilla", 1, 1 }, { "zulu-ground", 0, 1 }, { "crash-black", 1, 1 }, { "original.distance", 0, 1 }, { "enhanced.water", 1, 1 },
  { "joystick.throttle", 2, 6 }, { "joystick.inverted", 0, 1 },
  { "joystick.sensitivity", 2, 4 }, { "joystick.hat-held", 1, 1 }, { "view-change-sound", 1, 1 },
};

const struct SoundName SOUND_NAMES[SOUNDS] = {
  { 1, "Wind" }, { 2, "Engine outside" }, { 3, "Engine" }, { 4, "Warning tone" }, { 11, "Explosion, far" }, { 12, "Explosion, middle" }, { 13, "Explosion, near" }, { 15, "Beep" }, { 16, "View change" }, { 18, "Lock" }, { 19, "Cannon" }, { 20, "Decoy" }, { 21, "Missile" }, { 26, "Rolling" }, { 27, "Damage" }, { 28, "Crash" }, { 29, "Eject" }, { 30, "Landed" } };

bool settings_is_extra(int key) { return key == SET_GOD || key == SET_AMMO || key == SET_UNLOCK; }

int settings_original(int key) {
  switch (key) {
    case SET_ORIGINAL_FULL: case SET_PLANE_SHADOWS: case SET_ORIGINAL_GEAR: case SET_ORIGINAL_FAR: return 0;
    case SET_MODEL: case SET_DAMAGE: case SET_SCATTER: case SET_HINTS: case SET_REPLACE_EFFECTS: case SET_ENGINE: case SET_TURN: case SET_VIEW_SOUND: return 0;
    case SET_ORIGINAL_CLUTTER: case SET_ORIGINAL_FLIGHT: case SET_BLACK: return 1;
    default: return -1;
  }
}

int settings_value(const Settings *s, int key) {
  const bool vanilla = s->value[SET_LOOK] == LOOK_ORIGINAL && s->value[SET_VANILLA] && settings_original(key) >= 0;
  return vanilla ? settings_original(key) : s->value[key];
}

void settings_defaults(Settings *s) { for (int i = 0; i < SET_COUNT; i++) s->value[i] = KEYS[i].def; }

static void reset(Settings *s, int from, int count) { for (int i = from; i < from + count; i++) s->value[i] = KEYS[i].def; }

void settings_reset_look(Settings *s, LookGroup look) {
  if (look == LOOK_ORIGINAL) { reset(s, SET_ORIGINAL_FULL, 1); reset(s, SET_PLANE_SHADOWS, 3); reset(s, SET_VANILLA, 1); reset(s, SET_ORIGINAL_FAR, 1); }
  else if (look == LOOK_ENHANCED) { reset(s, SET_ENHANCED, ADV_COUNT); reset(s, SET_ENHANCED_WATER, 1); }
  else { reset(s, SET_PLUS, ADV_COUNT); reset(s, SET_SCENERY, 1); }
}

size_t settings_save(const Settings *s, char *text, size_t room) {
  size_t n = 0;
  for (int i = 0; i < SET_COUNT && n < room; i++) n += (size_t)snprintf(text + n, room - n, "%s %d\n", KEYS[i].name, s->value[i]);
  return n < room ? n : room - 1;
}

void settings_restore(Settings *s, const char *text) {
  settings_defaults(s);
  while (text && *text) {
    char name[32];
    int value;
    if (sscanf(text, "%31s %d", name, &value) == 2)
      for (int i = 0; i < SET_COUNT; i++) if (!strcmp(name, KEYS[i].name) && value >= 0 && value <= KEYS[i].max && !settings_is_extra(i)) s->value[i] = value;
    text += strcspn(text, "\n");
    if (*text) text++;
  }
}

bool settings_set(Settings *s, const char *name, const char *value) {
  char *end;
  const long v = strtol(value, &end, 10);
  if (end == value || *end) return false;
  for (int i = 0; i < SET_COUNT; i++) if (!strcmp(name, KEYS[i].name)) {
    if (v < 0 || v > KEYS[i].max) return false;
    s->value[i] = (int)v;
    return true;
  }
  return false;
}

size_t settings_names(char *text, size_t room) {
  size_t n = 0;
  for (int i = 0; i < SET_COUNT && n < room; i++) n += (size_t)snprintf(text + n, room - n, "  %-26s 0 to %d, normally %d\n", KEYS[i].name, KEYS[i].max, KEYS[i].def);
  return n < room ? n : room - 1;
}

// PICTURE_IDS: original, clear, evening (sunset ride), rich (misty morning), rich2 (clear skies), random.
int settings_picture(const Settings *s) {
  static const int scenery[4] = { 5, 3, 2, 4 };
  if (s->value[SET_LOOK] == LOOK_ORIGINAL) return 0;
  return s->value[SET_LOOK] == LOOK_ENHANCED ? 1 : scenery[s->value[SET_SCENERY]];
}

LookSettings settings_look(const Settings *s, int picture) {
  static const int turns[4] = { 40, 20, 12, 0 };
  LookSettings out = { .cloud_shadows = -1, .water = 1, .turn = turns[s->value[SET_TURN]] };
  if (!picture) {
    // Asked for this picture, whichever look the settings name: Tab changes only the picture.
#define OWN(key) (s->value[SET_VANILLA] ? settings_original(key) : s->value[key])
    out.full = OWN(SET_ORIGINAL_FULL);
    out.unlimited = OWN(SET_ORIGINAL_FAR);
    out.plane_shadows = OWN(SET_PLANE_SHADOWS);
    out.clutter = OWN(SET_ORIGINAL_CLUTTER);
    out.gear = OWN(SET_ORIGINAL_GEAR);
#undef OWN
    return out;
  }
  const int *a = &s->value[picture == 1 ? SET_ENHANCED : SET_PLUS];
  if (picture == 1) out.water = s->value[SET_ENHANCED_WATER];
  out.full = a[ADV_FULL];
  out.unlimited = a[ADV_FAR];
  out.shadows = a[ADV_SHADOWS];
  out.shallows = a[ADV_SHALLOWS];
  out.ground = a[ADV_GROUND];
  out.clouds = a[ADV_CLOUDS];
  out.cloud_shadows = a[ADV_CLOUD_SHADOWS] ? -1 : 0;
  out.edges = a[ADV_EDGES];
  out.clutter = a[ADV_CLUTTER];
  out.gear = a[ADV_GEAR];
  return out;
}
