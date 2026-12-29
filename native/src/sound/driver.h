// The player's own sound driver (RETAL.00, entry 15), run as the original game runs it, with
// the AdLib answered by opl.c. No SDL here.
#ifndef ORT_SOUND_DRIVER_H
#define ORT_SOUND_DRIVER_H
#include <stdbool.h>
#include <stddef.h>
#include "i8086.h"
#include "opl.h"

enum { DRIVER_TICKS = 500 }; // a second

typedef struct {
  Cpu cpu;
  Opl opl;
  int address, timer; // the chip's selected register, and its status byte
  bool older;         // the driver of March 1991: other command numbers, effects on the PC speaker
  int beat;           // its ticks to go before the next one of the music
  uint8_t gate;       // port 61h: the speaker is on with bits 0 and 1 set
  bool high_byte;     // which half of the speaker's period comes next
  int period;
  int64_t phase;      // how far into it; the period is in 1/1193182 s, this in OPL_RATE parts of that
  int due;            // samples to go before the next tick, in 1/500ths
  bool ok;
} Driver;

// `code` is the unpacked entry. False if it is not a driver this can run.
bool driver_open(Driver *driver, const unsigned char *code, size_t size);
int driver_playing(Driver *driver, int channel);
void driver_effect(Driver *driver, int channel, int effect, int volume); // 0 stops
void driver_period(Driver *driver, int period);
void driver_tone(Driver *driver, int channel, int tone);
void driver_enable(Driver *driver, bool effects);
void driver_song(Driver *driver, int song);
void driver_volume(Driver *driver, int level); // of the music, 0 to 255
void driver_silence(Driver *driver);
void driver_render(Driver *driver, int16_t *out, int samples); // at OPL_RATE

#endif
