// The Original sound player: the logic, the player's driver and SDL3's audio, with files from
// override/ in place of single sounds, and the music on an MT-32 if the player has its ROMs. Every function takes NULL and then does nothing.
#ifndef ORT_SOUND_AUDIO_H
#define ORT_SOUND_AUDIO_H
#include <stdbool.h>
#include <stddef.h>
#include "events.h"

#include "roland.h"

typedef struct Sound Sound;

// `driver` is the unpacked RETAL.00 entry 15. Replacement files are read from `effects_from` and
// `music_from`, the override folder or NULL for the original's sounds. NULL if there is no sound
// device or the driver does not run: the game goes on without sound.
// speaker: the effects on the PC speaker. roms: the folder of Roland's ROMs to play the music on that model, or NULL;
// without the ROMs the music stays on the Sound Blaster.
typedef struct { const char *effects_from, *music_from, *roms; RolandModel roland; bool speaker; } SoundChoices;
Sound *sound_open(const unsigned char *driver, size_t size, const SoundChoices *choices);
void sound_close(Sound *sound);

// Factors on the original's loudness, 1 as it is. effect: one by one, by the driver's number.
// The chip mixes its own voices, so music and effects go by whether a song is playing.
typedef struct { float all, effects, music, replaced, effect[31]; } SoundVolumes;
void sound_volumes(Sound *sound, const SoundVolumes *volumes);
void sound_event(Sound *sound, const SoundEvent *event);
void sound_frame(Sound *sound, const SoundFrame *frame);
void sound_cycle(Sound *sound);            // the Q key
void sound_music(Sound *sound, int song);  // 0..5; -1 stops
void sound_loudness(Sound *sound, int level); // of the music, 0 to 255 as the driver has it; 240 is the usual
void sound_quiet(Sound *sound);            // all effects stop (a flight ends or restarts)
void sound_pause(Sound *sound, bool paused);

#endif
