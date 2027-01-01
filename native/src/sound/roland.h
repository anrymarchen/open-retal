// An MT-32 or CM-32L: the emulator Munt (mt32emu) with the player's own two ROM files. The only file that knows Munt.
#ifndef ORT_SOUND_ROLAND_H
#define ORT_SOUND_ROLAND_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Roland Roland;
typedef enum { ROLAND_MT32, ROLAND_CM32L, ROLAND_MODELS } RolandModel;
// Which of the two files of each model there are.
typedef struct { bool control[ROLAND_MODELS], pcm[ROLAND_MODELS]; } RolandFiles;

// Whether `folder` holds both ROMs of that model, whatever their files are called. If not, `missing` says what to do.
bool roland_ready(const char *folder, RolandModel model, char *missing, size_t room);
void roland_advise(const RolandFiles *files, RolandModel model, char *missing, size_t room); // empty when nothing is missing
Roland *roland_open(const char *folder, RolandModel model, int rate); // NULL without the ROMs
void roland_close(Roland *roland);
void roland_byte(void *roland, uint8_t midi);          // one byte of the MIDI stream
void roland_render(Roland *roland, float *stereo, int frames); // pairs, at the rate given

#endif
