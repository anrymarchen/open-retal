// What the game tells the sound: what happened, where and how fast. Nothing about how it is
// played (docs/sound.md). Places are map units (4 ft), +x east, +y up, +z north.
#ifndef ORT_SOUND_EVENTS_H
#define ORT_SOUND_EVENTS_H
#include <stdbool.h>

typedef enum {
  SOUND_EXPLOSION, SOUND_CANNON_HIT, SOUND_BLAST, // the original's three explosion kinds
  SOUND_PLAYER_BLOWN,                             // the player's own plane
  SOUND_CANNON, SOUND_MISSILE, SOUND_DECOY, SOUND_LOCK, SOUND_VIEW, SOUND_SELECT, SOUND_BEEP,
  SOUND_ROLLING, SOUND_DAMAGE, SOUND_CRASH, SOUND_EJECT, SOUND_LANDED, SOUND_NUKED,
  SOUND_KINDS
} SoundKind;

typedef struct {
  SoundKind kind;
  bool stop;       // a lasting sound ends
  int id;          // which source, for sounds that are followed; 0 = the player
  int x, y, z;     // place
  int vx, vy, vz;  // units a second
} SoundEvent;

typedef enum { HEARD_COCKPIT, HEARD_OUTSIDE, HEARD_FAR } SoundView; // FAR: map and the like

// The state that lasts, reported every frame of a flight.
typedef struct {
  SoundView view;
  bool engine;     // running
  int throttle;    // 0..500
  int load;        // 10 = 1 g
  int x, y, z;     // the listener
  int vx, vy, vz;
  bool alarm;      // fatally hit, with the pilot in the plane
  int warning;     // an incoming missile close by: its angle error 0..125; -1 none
} SoundFrame;

#endif
