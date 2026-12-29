// A small emulator of the AdLib's FM chip (Yamaha YM3812, OPL2), written from its documented
// behaviour. It makes one sample each 1/49716 s.
#ifndef ORT_SOUND_OPL_H
#define ORT_SOUND_OPL_H
#include <stdint.h>

enum { OPL_RATE = 49716 };

typedef struct {
  uint32_t phase;
  int env, state, out, previous;
  int key; // bit 0 from the channel, bit 1 from the drums
} OplSlot;

typedef struct {
  uint8_t reg[256];
  OplSlot slot[18];
  uint32_t clock, noise;
} Opl;

void opl_reset(Opl *opl);
void opl_write(Opl *opl, int reg, int value);
int16_t opl_sample(Opl *opl);

#endif
