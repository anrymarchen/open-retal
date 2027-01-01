// An MT-32 or CM-32L: the emulator Munt (mt32emu) with the player's own two ROM files. The only file that knows Munt.
#ifndef ORT_SOUND_ROLAND_H
#define ORT_SOUND_ROLAND_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Roland Roland;

// Whether `folder` holds a pair of ROMs that go together, whatever their files are called. If not, `missing` says what to do.
bool roland_ready(const char *folder, char *missing, size_t room);
Roland *roland_open(const char *folder, int rate); // NULL without the ROMs
void roland_close(Roland *roland);
void roland_byte(void *roland, uint8_t midi);          // one byte of the MIDI stream
void roland_render(Roland *roland, float *stereo, int frames); // pairs, at the rate given

#endif
