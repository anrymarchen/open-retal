// As much of an 8086 as the sound driver needs: one 64K segment for code, data and stack.
#ifndef ORT_SOUND_I8086_H
#define ORT_SOUND_I8086_H
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint8_t mem[0x10000];
  uint16_t r[8];  // AX CX DX BX SP BP SI DI
  uint16_t ip;
  bool cf, pf, af, zf, sf, df, of, intf;
  void *context;
  uint8_t (*in)(void *context, int port);
  void (*out)(void *context, int port, uint8_t value);
} Cpu;

// Far-calls the code at `entry` and runs until it returns. False for an instruction it does not
// know, or one that does not come back.
bool cpu_call(Cpu *cpu, uint16_t entry);

#endif
