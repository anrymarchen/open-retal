// The original's rules for what is heard: events and frames in, driver commands out.
// It knows neither the driver's code nor the sound device (docs/sound.md).
#ifndef ORT_SOUND_LOGIC_H
#define ORT_SOUND_LOGIC_H
#include "events.h"

typedef struct {
  void *context;
  int (*playing)(void *context, int channel);             // effect number, 0 none
  void (*start)(void *context, int channel, int effect, int volume); // volume 0..255
  void (*period)(void *context, int period);              // the engine's pitch
  void (*tone)(void *context, int channel, int tone);
  void (*enable)(void *context, bool effects);
} SoundSink;

typedef enum { SOUND_ALL, SOUND_NO_ENGINE, SOUND_NONE } SoundSetting; // the Q key

typedef struct {
  SoundSink sink;
  SoundSetting setting;
  SoundView view;
  int x, y, z; // the listener
  bool alarm;  // sounds, and keeps every other cockpit sound out
} SoundLogic;

void sound_logic_init(SoundLogic *logic, SoundSink sink);
void sound_logic_event(SoundLogic *logic, const SoundEvent *event);
void sound_logic_frame(SoundLogic *logic, const SoundFrame *frame);
void sound_logic_cycle(SoundLogic *logic); // Q: all, no engine, no effects
void sound_logic_quiet(SoundLogic *logic); // stops both channels

#endif
