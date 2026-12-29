#include "opl.h"
#include <math.h>
#include <string.h>

enum { ATTACK, DECAY, SUSTAIN, RELEASE };
enum { SILENT = 511 };

static uint16_t log_sine[256], power[256];

// Slot n is operator n % 6 / 3 of channel n / 6 * 3 + n % 3; its registers are at this offset.
static int offset_of(int slot) { return slot / 6 * 8 + slot % 6; }
static int slot_of(int channel, int operator_) { return channel / 3 * 6 + channel % 3 + 3 * operator_; }

void opl_reset(Opl *o) {
  if (!power[0]) {
    for (int i = 0; i < 256; i++) {
      log_sine[i] = (uint16_t)lround(-log2(sin((i + 0.5) * 3.14159265358979323846 / 512)) * 256);
      power[i] = (uint16_t)lround(pow(2, (255 - i) / 256.0) * 1024);
    }
  }
  memset(o, 0, sizeof *o);
  o->noise = 1;
  for (int i = 0; i < 18; i++) o->slot[i].env = SILENT, o->slot[i].state = RELEASE;
}

static void key(Opl *o, int slot, int source, int on) {
  OplSlot *s = &o->slot[slot];
  const int before = s->key;
  s->key = on ? before | source : before & ~source;
  if (!before && s->key) s->state = ATTACK, s->phase = 0;
  else if (before && !s->key) s->state = RELEASE;
}

void opl_write(Opl *o, int reg, int value) {
  reg &= 0xFF;
  o->reg[reg] = (uint8_t)value;
  if (reg >= 0xB0 && reg <= 0xB8) {
    for (int op = 0; op < 2; op++) key(o, slot_of(reg - 0xB0, op), 1, value & 0x20);
  } else if (reg == 0xBD) {
    const int on = value & 0x20 ? value : 0;
    key(o, slot_of(6, 0), 2, on & 0x10);
    key(o, slot_of(6, 1), 2, on & 0x10);
    key(o, slot_of(7, 0), 2, on & 0x01); // hi-hat
    key(o, slot_of(7, 1), 2, on & 0x08); // snare
    key(o, slot_of(8, 0), 2, on & 0x04); // tom
    key(o, slot_of(8, 1), 2, on & 0x02); // cymbal
  }
}

static void envelope(Opl *o, OplSlot *s, int offset, int keycode) {
  const int flags = o->reg[0x20 + offset], ad = o->reg[0x60 + offset], sr = o->reg[0x80 + offset];
  int level = sr >> 4;
  level = (level == 15 ? 31 : level) << 4;
  if (s->state == DECAY && s->env >= level) s->state = SUSTAIN;
  const int base = s->state == ATTACK ? ad >> 4 : s->state == DECAY ? ad & 15
    : s->state == SUSTAIN && (flags & 0x20) ? 0 : sr & 15;
  if (!base) return;
  int rate = base * 4 + (flags & 0x10 ? keycode : keycode >> 2);
  if (rate > 63) rate = 63;
  const int high = rate >> 2, low = rate & 3;
  static const uint8_t pattern[4][8] = {
    { 0, 1, 0, 1, 0, 1, 0, 1 }, { 0, 1, 0, 1, 1, 1, 0, 1 }, { 0, 1, 1, 1, 0, 1, 1, 1 }, { 0, 1, 1, 1, 1, 1, 1, 1 } };
  int step;
  if (high <= 12) {
    const int shift = 12 - high;
    if (o->clock & ((1u << shift) - 1)) return;
    step = pattern[low][(o->clock >> shift) & 7];
  } else {
    step = high == 15 ? 4 : (1 + pattern[low][o->clock & 7]) << (high - 13);
  }
  if (s->state == ATTACK) {
    if (high == 15) s->env = 0;
    else if (step) s->env += (~s->env * step) >> 3;
    if (s->env <= 0) s->env = 0, s->state = DECAY;
  } else {
    s->env += step;
    if (s->env > SILENT) s->env = SILENT;
  }
}

// The wave at `phase` (10 bits), `quiet` in steps of 3/64 dB.
static int wave(int shape, int phase, int quiet) {
  const int quarter = phase & 0x100 ? (~phase & 0xFF) : phase & 0xFF;
  int negative = phase & 0x200, level = log_sine[quarter];
  if (shape == 1 && negative) return 0;
  if (shape == 2) negative = 0;
  if (shape == 3) { if (phase & 0x100) return 0; negative = 0; level = log_sine[phase & 0xFF]; }
  level += quiet;
  if (level >= 0x1F00) return 0;
  const int v = (power[level & 0xFF] << 1) >> (level >> 8);
  return negative ? -v : v;
}

// One operator: moves its envelope and phase on, returns its place in the wave.
static int advance(Opl *o, int slot, int channel, int *quiet) {
  OplSlot *s = &o->slot[slot];
  const int offset = offset_of(slot), flags = o->reg[0x20 + offset], level = o->reg[0x40 + offset];
  int fnum = o->reg[0xA0 + channel] | (o->reg[0xB0 + channel] & 3) << 8;
  const int block = (o->reg[0xB0 + channel] >> 2) & 7;
  const int keycode = block << 1 | ((fnum >> (o->reg[0x08] & 0x40 ? 8 : 9)) & 1);
  envelope(o, s, offset, keycode);

  static const uint8_t ksl[16] = { 0, 32, 40, 45, 48, 51, 53, 55, 56, 58, 59, 60, 61, 62, 63, 64 };
  static const uint8_t ksl_shift[4] = { 8, 1, 2, 0 };
  int scaled = ksl[fnum >> 6] * 4 - (8 - block) * 32;
  if (scaled < 0) scaled = 0;
  int total = s->env + (level & 63) * 4 + (scaled >> ksl_shift[level >> 6]);
  if (flags & 0x80) {
    const int at = (int)((o->clock >> 6) % 210);
    total += (at < 105 ? at : 210 - at) >> (o->reg[0xBD] & 0x80 ? 2 : 4);
  }
  if (total > SILENT) total = SILENT;
  *quiet = total << 3;

  const int now = (int)(s->phase >> 9) & 0x3FF;
  if (flags & 0x40) {
    const int at = (int)(o->clock >> 10) & 7;
    int range = (fnum >> 7) & 7;
    if (!(at & 3)) range = 0;
    else if (at & 1) range >>= 1;
    if (!(o->reg[0xBD] & 0x40)) range >>= 1;
    fnum += at & 4 ? -range : range;
  }
  static const uint8_t twice[16] = { 1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30 };
  s->phase += ((uint32_t)((fnum << block) >> 1) * twice[flags & 15]) >> 1;
  return now;
}

static int shape_of(const Opl *o, int slot) {
  return o->reg[0x01] & 0x20 ? o->reg[0xE0 + offset_of(slot)] & 3 : 0;
}

static int voice(Opl *o, int channel) {
  const int first = slot_of(channel, 0), second = slot_of(channel, 1);
  const int connection = o->reg[0xC0 + channel], feedback = (connection >> 1) & 7;
  OplSlot *m = &o->slot[first], *c = &o->slot[second];
  int quiet;
  int phase = advance(o, first, channel, &quiet);
  const int back = feedback ? (m->out + m->previous) >> (9 - feedback) : 0;
  m->previous = m->out;
  m->out = wave(shape_of(o, first), (phase + back) & 0x3FF, quiet);
  phase = advance(o, second, channel, &quiet);
  const int added = connection & 1 ? 0 : m->out;
  c->out = wave(shape_of(o, second), (phase + added) & 0x3FF, quiet);
  return connection & 1 ? c->out + m->out : c->out;
}

// Channels 6 to 8 as drums.
static int drums(Opl *o) {
  int quiet_bass, q[4];
  const int bass = slot_of(6, 0), bass2 = slot_of(6, 1);
  int phase = advance(o, bass, 6, &quiet_bass);
  const int connection = o->reg[0xC6], feedback = (connection >> 1) & 7;
  OplSlot *m = &o->slot[bass];
  const int back = feedback ? (m->out + m->previous) >> (9 - feedback) : 0;
  m->previous = m->out;
  m->out = wave(shape_of(o, bass), (phase + back) & 0x3FF, quiet_bass);
  phase = advance(o, bass2, 6, &quiet_bass);
  int sum = wave(shape_of(o, bass2), (phase + (connection & 1 ? 0 : m->out)) & 0x3FF, quiet_bass);

  const int hat = slot_of(7, 0), snare = slot_of(7, 1), tom = slot_of(8, 0), cymbal = slot_of(8, 1);
  const int p_hat = advance(o, hat, 7, &q[0]);
  advance(o, snare, 7, &q[1]);
  const int p_tom = advance(o, tom, 8, &q[2]);
  const int p_cymbal = advance(o, cymbal, 8, &q[3]);
  const int noise = (int)o->noise & 1;
  const int mix = (((p_hat >> 2) ^ (p_hat >> 7)) | ((p_hat >> 3) ^ (p_cymbal >> 5))
    | ((p_cymbal >> 3) ^ (p_cymbal >> 5))) & 1;
  sum += wave(shape_of(o, hat), (mix << 9) | (mix ^ noise ? 0xD0 : 0x34), q[0]);
  sum += wave(shape_of(o, snare), (0x100 << ((p_hat >> 8) & 1)) ^ (noise << 8), q[1]);
  sum += wave(shape_of(o, tom), p_tom, q[2]);
  sum += wave(shape_of(o, cymbal), (mix << 9) | 0x80, q[3]);
  return sum * 2;
}

int16_t opl_sample(Opl *o) {
  const int melody = o->reg[0xBD] & 0x20 ? 6 : 9;
  int sum = 0;
  for (int c = 0; c < melody; c++) sum += voice(o, c);
  if (melody == 6) sum += drums(o);
  o->clock++;
  o->noise = (o->noise >> 1) ^ (o->noise & 1 ? 0x800302u : 0);
  return (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
}
