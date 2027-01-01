// Our own settings, chosen in the launcher and kept between starts. No SDL, no window.
#ifndef ORT_SETTINGS_H
#define ORT_SETTINGS_H
#include <stdbool.h>
#include <stddef.h>

typedef enum { LOOK_ORIGINAL, LOOK_ENHANCED, LOOK_PLUS, LOOK_GROUPS } LookGroup;
// The advanced settings of one of the two enhanced looks, in this order.
enum { ADV_FULL, ADV_FAR, ADV_SHADOWS, ADV_SHALLOWS, ADV_GROUND, ADV_CLOUDS, ADV_CLOUD_SHADOWS, ADV_EDGES, ADV_CLUTTER, ADV_GEAR, ADV_COUNT };

enum { SOUNDS = 18 }; // effects with a volume of their own

typedef enum {
  SET_LOOK, SET_SCENERY, SET_FULLSCREEN, SET_ORIGINAL_FULL, SET_PLANE_SHADOWS, SET_ORIGINAL_CLUTTER, SET_ORIGINAL_GEAR,
  SET_ENHANCED,                    // ADV_COUNT of them
  SET_PLUS = SET_ENHANCED + ADV_COUNT,
  SET_ORIGINAL_FLIGHT = SET_PLUS + ADV_COUNT, SET_TURN, SET_MUSIC, SET_ENGINE, SET_REPLACE_EFFECTS, SET_GOD, SET_AMMO, SET_MODEL, SET_DEVICE,
  SET_EFFECTS_DEVICE, SET_ADVANCED_SOUNDS, SET_VOLUME_ALL, SET_VOLUME_EFFECTS, SET_VOLUME_MUSIC, SET_VOLUME_REPLACED,
  SET_VOLUME_SOUND, // SOUNDS of them
  SET_LAST_SOUND = SET_VOLUME_SOUND + SOUNDS - 1,
  SET_UNLOCK,
  SET_SCATTER, // Zulu Alert's enemies at random places; with these:
  SET_ENEMIES, // how many, less 1
  SET_ZULU_AMMO, // unlimited
  SET_HINTS,
  SET_PHASE,  // of the war, less 1, with every mission unlocked
  SET_FINALE, // how the war went, for the last phase: Finale
  SET_DAMAGE,     // planes break up, and leave pieces, in either flight model
  SET_VANILLA,    // the original picture: with nothing of ours in the picture, the flight, the fight or the sound
  SET_GROUND,     // Zulu Alert at random places: the plane starts on the ground
  SET_BLACK,      // the picture goes black when the pilot dies in a crash
  SET_ORIGINAL_FAR,    // the original picture: nothing is left out for being far away
  SET_ENHANCED_WATER,  // Enhanced: waves and glints on the water, or one plain colour
  SET_LEVER,           // the joystick's axis for the throttle: 0 none, 1 the third, 2 the fourth, where most have it, and so on
  SET_INVERT,          // pushed forward it climbs
  SET_RESPONSE,        // StickResponse
  SET_HAT,             // the hat's view: 0 stays, 1 only while the hat is held
  SET_VIEW_SOUND,      // when the view changes: 0 the original's, 1 none
  SET_COUNT
} SettingKey;
enum { DEVICE_ADLIB, DEVICE_MT32, DEVICE_CM32L }; // of the music
enum { EFFECTS_BLASTER, EFFECTS_SPEAKER }; // what the original plays them on, with an AdLib and with an MT-32

// The original's effects that can be turned up and down one by one: the driver's number and a name.
extern const struct SoundName { int effect; const char *label; } SOUND_NAMES[SOUNDS];
// Volumes are percentages of the original's.
enum { VOLUME_MAX = 200 };

typedef struct { int value[SET_COUNT]; } Settings;

// Turning this on makes flights that earn no score. Asked before it is done.
bool settings_is_extra(int key);
#define EXTRAS_WARNING "Missions flown with this on earn no score, and the pilot is kept off the best pilots' board for good.\n\nTurn it on?"

// What the original has where a setting adds or changes something of ours; -1 for the others (volumes, extras, the window).
int settings_original(int key);
// The setting as it counts: the original's with SET_VANILLA and the original picture chosen. The player's own choice stays kept.
int settings_value(const Settings *s, int key);

void settings_defaults(Settings *s);
// Back to the defaults of one look, the others and everything else untouched.
void settings_reset_look(Settings *s, LookGroup look);
size_t settings_save(const Settings *s, char *text, size_t room);
// From the defaults, taking only what checks out.
// The extras are not taken from it: they are off at every start.
void settings_restore(Settings *s, const char *text);
// One setting by its name in the file, the extras too; false when there is no such name or value.
bool settings_set(Settings *s, const char *name, const char *value);
// Every name with its largest value and its default, a line each.
size_t settings_names(char *text, size_t room);

// What a picture (an index of PICTURE_IDS) is drawn with. cloud_shadows: -1 as the look has it, or 0.
typedef struct { int full, unlimited, shadows, shallows, ground, clouds, cloud_shadows, edges, plane_shadows, clutter, gear, turn, water; } LookSettings;
int settings_picture(const Settings *s);
LookSettings settings_look(const Settings *s, int picture);

#endif
