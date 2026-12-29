// Finds what is to be heard in the game's state: compare after each step of the flight. The game's
// rules stay as they are and know nothing of sound.
#ifndef ORT_SOUND_WATCH_H
#define ORT_SOUND_WATCH_H
#include "combat/combat.h"
#include "events.h"
#include "flight.h"

typedef struct {
  bool started, chute;
  int ending, gun_ready, missiles, decoy_id, target, ground_alt, devices, modes, pilot, auto_, weapon;
  bool ecm, stealth;
  Blast blasts[BLAST_SLOTS];
} SoundWatch;

typedef void (*SoundReport)(void *context, const SoundEvent *event);

// Zero a SoundWatch at the start of every flight. `controls` are the presses of this step. Events
// go to `report`; `frame` gets the state that lasts.
void sound_watch(SoundWatch *watch, const CombatState *fight, const FlightState *flight, const CombatControls *controls,
                 bool chute, SoundView view, SoundReport report, void *context, SoundFrame *frame);

#endif
