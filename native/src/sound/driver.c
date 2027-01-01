#include "driver.h"
#include <string.h>

enum { AX, CX, DX, BX };
enum { PIT_RATE = 1193182, SPEAKER_LEVEL = 3000, INAUDIBLE = 64, MUSIC_EVERY = 10 };
// The MIDI card: its two ports, and how long it takes to answer, in the counter's steps. The driver takes
// it for a real one only if the change to plain MIDI needs about 14 thousandths of a second.
enum { MIDI_DATA = 0x330, MIDI_STATUS = 0x331, MIDI_RESET = 0xFF, MIDI_ANSWER = 0xFE, MIDI_NOTHING = 0x80, LOOK_TAKES = 0x200, CHANGE_TAKES = 0x9000 };

// The driver of March 1991 has the same commands under other numbers (docs/releases.md).
static const uint8_t OLDER[] = { [0] = 2, [3] = 5, [4] = 0x0D, [6] = 6, [7] = 1, [8] = 0x10, [0xA] = 0x12, [0xC] = 0x14, [0xD] = 0x15, [0xE] = 0x16 };
enum { OLDER_MUSIC = 0 }; // its music has a tick of its own

static uint8_t midi_in(MidiCard *m, int port) {
  if (port == MIDI_STATUS) return m->answering && m->now >= m->ready ? 0 : MIDI_NOTHING;
  if (port == MIDI_DATA) { m->answering = false; return MIDI_ANSWER; }
  m->second = !m->second; // the counter, low byte first
  return (uint8_t)(m->second ? m->held : m->held >> 8);
}

static void midi_out(Driver *d, int port, uint8_t value) {
  MidiCard *m = &d->card;
  if (port == MIDI_STATUS) { m->answering = true; m->ready = m->now + (value == MIDI_RESET ? 0 : CHANGE_TAKES); }
  if (port == MIDI_DATA && d->midi) d->midi(d->midi_context, value);
  if (port == 0x42) m->set = m->now;
  if (port == 0x43) {
    m->second = false;
    if (value != 0xB6) { m->now += LOOK_TAKES; m->held = (uint16_t)(m->set - m->now); } // it counts down
  }
}

static uint8_t port_in(void *context, int port) {
  Driver *d = context;
  if (d->device == ON_MT32 && (port == MIDI_DATA || port == MIDI_STATUS || port == 0x42)) return midi_in(&d->card, port);
  return port == 0x388 ? (uint8_t)d->timer : port == 0x61 ? d->gate : 0;
}

static void port_out(void *context, int port, uint8_t value) {
  Driver *d = context;
  if (d->device == ON_MT32) midi_out(d, port, value);
  if (port == 0x61) d->gate = value;
  if (port == 0x43 && value == 0xB6) d->high_byte = false;
  if (port == 0x42) {
    d->period = d->high_byte ? (d->period & 0xFF) | value << 8 : (d->period & 0xFF00) | value;
    d->high_byte = !d->high_byte;
  }
  if (port == 0x388) d->address = value;
  if (port != 0x389) return;
  // The timer is only used to find the chip: it has run out as soon as it is started.
  if (d->address == 4) d->timer = value & 0x80 ? 0 : value & 1 ? 0xC0 : d->timer;
  opl_write(&d->opl, d->address, value);
}

static bool call_number(Driver *d, int command, int al, int dx) {
  if (!d->ok) return false;
  d->cpu.r[AX] = (uint16_t)(command << 8 | (al & 0xFF));
  d->cpu.r[DX] = (uint16_t)dx;
  d->ok = cpu_call(&d->cpu, 0);
  return d->ok;
}

static bool call(Driver *d, int command, int al, int dx) { return call_number(d, d->older ? OLDER[command] : command, al, dx); }

// Which of the two it is: the command that silences it starts by clearing AX and a flag.
static bool is_older(const unsigned char *code, size_t size) {
  const size_t table = (size_t)(code[0x17] | code[0x18] << 8);
  bool silences[2];
  for (size_t i = 0; i < 2; i++) { // commands 0 and 2
    if (table + 4 * i + 2 > size) return false;
    const size_t at = (size_t)(code[table + 4 * i] | code[table + 4 * i + 1] << 8);
    silences[i] = at + 3 <= size && code[at] == 0x2B && code[at + 1] == 0xC0 && code[at + 2] == 0xA2;
  }
  return !silences[0] && silences[1];
}

// The speaker's square wave, the average of a few points of each sample.
static int speaker(Driver *d) {
  if ((d->gate & 3) != 3 || d->period < INAUDIBLE) return 0;
  const int64_t whole = (int64_t)d->period * OPL_RATE;
  int sum = 0;
  for (int i = 0; i < 4; i++) {
    d->phase += PIT_RATE / 4;
    if (d->phase >= whole) d->phase %= whole;
    sum += d->phase < whole / 2 ? 1 : -1;
  }
  return sum * SPEAKER_LEVEL / 4;
}

bool driver_open(Driver *d, const unsigned char *code, size_t size, DriverDevice device) {
  memset(d, 0, sizeof *d);
  opl_reset(&d->opl);
  if (size < 0x400 || size > 0x8000) return false;
  memcpy(d->cpu.mem, code, size);
  d->older = is_older(code, size);
  d->device = device;
  d->cpu.context = d;
  d->cpu.in = port_in;
  d->cpu.out = port_out;
  d->ok = true;
  if (!call(d, 6, (int)device, 0) || (d->cpu.r[DX] & 0xFF) != (int)device) return d->ok = false;
  call(d, 0xC, 0xFF, 0);
  return d->ok;
}

int driver_playing(Driver *d, int channel) {
  return call(d, 0xA, 0, channel) ? d->cpu.r[AX] & 0xFF : 0;
}

void driver_effect(Driver *d, int channel, int effect, int volume) {
  // The game's two forms: DL = the channel, or DL = 80h for channel 0 at volume DH.
  const int dx = channel == 0 && volume < 255 ? volume << 8 | 0x80 : channel;
  call(d, 8, effect, dx);
}

void driver_period(Driver *d, int period) { call(d, 0xD, 0, period); }
void driver_tone(Driver *d, int channel, int tone) { call(d, 0xE, channel, tone); }
void driver_enable(Driver *d, bool effects) { call(d, 0xC, effects ? 0xFF : 0, 0); }
void driver_song(Driver *d, int song) { call(d, 7, song, 0); }
void driver_volume(Driver *d, int level) { call(d, 3, level, 0); }
void driver_silence(Driver *d) { call(d, 0, 0, 0); }

void driver_render(Driver *d, int16_t *out, int samples) {
  for (int i = 0; i < samples; i++) {
    d->due -= DRIVER_TICKS;
    if (d->due < 0) {
      d->due += OPL_RATE;
      call(d, 4, 0, 0);
      if (d->older && --d->beat < 0) { // 50 times a second
        d->beat = MUSIC_EVERY - 1;
        call_number(d, OLDER_MUSIC, 0, 0);
      }
    }
    const int sum = (d->device == ON_ADLIB ? opl_sample(&d->opl) : 0) + (d->older || d->device != ON_ADLIB ? speaker(d) : 0);
    out[i] = (int16_t)(sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum);
  }
}
