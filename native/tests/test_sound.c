// The sound's rules, the processor and the chip, without game files or a sound device.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "retal.h"
#include "util.h"
#include "sound/driver.h"
#include "sound/logic.h"
#include "sound/watch.h"

#define CHECK(x) CHECK_INT(!!(x), 1)

static struct { int playing[2], volume, period, tone, starts; bool enabled; } heard;

static int playing(void *c, int channel) { (void)c; return heard.playing[channel]; }
static void start(void *c, int channel, int effect, int volume) {
  (void)c;
  heard.playing[channel] = effect;
  heard.volume = volume;
  heard.starts++;
}
static void period(void *c, int p) { (void)c; heard.period = p; }
static void tone(void *c, int channel, int t) { (void)c; (void)channel; heard.tone = t; }
static void enable(void *c, bool on) { (void)c; heard.enabled = on; }

static SoundLogic fresh(void) {
  SoundLogic l;
  memset(&heard, 0, sizeof heard);
  sound_logic_init(&l, (SoundSink){ NULL, playing, start, period, tone, enable });
  return l;
}

static void rules(void) {
  SoundLogic l = fresh();
  SoundFrame f = { .view = HEARD_COCKPIT, .engine = true, .throttle = 500, .load = 10, .y = 200, .warning = -1 };
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[0] == 3 && heard.period == (0x87F + 20 - 1000) * 4);
  const int started = heard.starts;
  sound_logic_frame(&l, &f);
  CHECK(heard.starts == started); // the engine runs on
  f.view = HEARD_OUTSIDE;
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[0] == 2 && heard.period == (0x39D + 20 - 500) * 4);
  f.view = HEARD_FAR;
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[0] == 1);

  SoundEvent e = { .kind = SOUND_EXPLOSION, .y = 200 };
  sound_logic_event(&l, &e);
  CHECK(heard.playing[0] == 0xD && heard.volume == 255);
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[0] == 0xD); // the engine waits for it
  e.x = 6000; // d = 549: the far one, at the lowest volume
  sound_logic_event(&l, &e);
  CHECK(heard.playing[0] == 0xB && heard.volume == 192);
  const int before = heard.starts;
  e.x = 9000;
  sound_logic_event(&l, &e);
  e.x = 6000, e.kind = SOUND_CANNON_HIT; // twice as far
  sound_logic_event(&l, &e);
  CHECK(heard.starts == before);

  l = fresh();
  f = (SoundFrame){ .view = HEARD_COCKPIT, .warning = 40 };
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[1] == 4 && heard.tone == 20);
  f.warning = -1;
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[1] == 0);
  sound_logic_event(&l, &(SoundEvent){ .kind = SOUND_CANNON });
  CHECK(heard.playing[1] == 0x13);
  f.warning = 40;
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[1] == 0x13); // the tone does not cut a shot off

  // On fire: the alarm sounds until the pilot is out, whatever else happens.
  f.alarm = true;
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[1] == 0x1B);
  const SoundKind others[] = { SOUND_CANNON, SOUND_LOCK, SOUND_MISSILE, SOUND_DECOY, SOUND_VIEW, SOUND_BEEP, SOUND_ROLLING };
  for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) sound_logic_event(&l, &(SoundEvent){ .kind = others[i] });
  sound_logic_event(&l, &(SoundEvent){ .kind = SOUND_EXPLOSION });
  sound_logic_cycle(&l);
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[1] == 0x1B);
  heard.playing[1] = 0; // run out
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[1] == 0x1B);
  f.alarm = false;
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[1] != 0x1B);

  l = fresh();
  f = (SoundFrame){ .view = HEARD_COCKPIT, .engine = true, .throttle = 300, .warning = -1 };
  sound_logic_cycle(&l);
  CHECK(l.setting == SOUND_NO_ENGINE && heard.enabled && heard.playing[1] == 0xF);
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[0] == 0);
  sound_logic_cycle(&l);
  CHECK(l.setting == SOUND_NONE && !heard.enabled);
  sound_logic_cycle(&l);
  CHECK(l.setting == SOUND_ALL && heard.enabled);
}

// A made-up driver: it answers command 6, plays a note on command 7, keeps AL for command A.
static const unsigned char TOY[] = {
  0x80, 0xFC, 0x06, 0x75, 0x03, 0xB2, 0x10, 0xCB,       // cmp ah,6; jne; mov dl,10h; retf
  0x80, 0xFC, 0x07, 0x75, 0x11,                          // cmp ah,7; jne done
  0xBE, 0x40, 0x00, 0xB9, 0x0B, 0x00,                    // mov si,40h; mov cx,11
  0xBA, 0x88, 0x03, 0xAC, 0xEE, 0x42, 0xAC, 0xEE, 0x4A, 0xE2, 0xF8, // next: out 388h, 389h; loop
  0xCB,
};
static const unsigned char NOTE[] = { // register, value
  0x20, 0x01, 0x23, 0x01, 0x40, 0x3F, 0x43, 0x00, 0x60, 0xF0, 0x63, 0xF0, 0x80, 0x07, 0x83, 0x07,
  0xC0, 0x00, 0xA0, 0x44, 0xB0, 0x32,
};

// The pilot under the parachute hears the wind, whatever the engine does, and no cockpit.
static void hanging(void) {
  SoundLogic l = fresh();
  SoundFrame f = { .view = HEARD_FAR, .engine = false, .y = 500, .warning = -1 };
  sound_logic_frame(&l, &f);
  CHECK(heard.playing[0] == 1);
  sound_logic_event(&l, &(SoundEvent){ .kind = SOUND_EJECT });
  CHECK(heard.playing[0] == 1 && heard.playing[1] == 0);
}

static void machine(void) {
  static Driver d;
  static unsigned char code[0x400];
  memcpy(code, TOY, sizeof TOY);
  memcpy(code + 0x40, NOTE, sizeof NOTE);
  CHECK(driver_open(&d, code, sizeof code, ON_ADLIB));
  static int16_t out[4096];
  driver_render(&d, out, 4096);
  int loudest = 0;
  for (int i = 0; i < 4096; i++) if (out[i] > loudest) loudest = out[i];
  CHECK(loudest == 0);
  driver_song(&d, 0);
  driver_render(&d, out, 4096);
  int crossings = 0;
  for (int i = 1; i < 4096; i++) {
    if (out[i] > loudest) loudest = out[i];
    crossings += out[i - 1] < 0 && out[i] >= 0;
  }
  CHECK(d.ok && loudest > 3000);
  // fnum 244h, block 4: 440 Hz, about 36 waves in 4096 samples.
  CHECK(crossings >= 34 && crossings <= 39);
}

static void wav(const char *dir, const char *kind, int which, const int16_t *s, int count) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s-%02X.wav", dir, kind, which);
  FILE *f = fopen(path, "wb");
  if (!f) return;
  const uint32_t bytes = (uint32_t)count * 2;
  const uint32_t head[11] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16, 0x00010001, OPL_RATE, OPL_RATE * 2, 0x00100002, 0x61746164, bytes };
  fwrite(head, sizeof head, 1, f);
  fwrite(s, 2, (size_t)count, f);
  fclose(f);
}

static void count_notes(void *notes, uint8_t byte) { if ((byte & 0xF0) == 0x90) ++*(int *)notes; }

// With the player's files: every song and effect of the real driver makes a sound.
static void original(const char *dir, const char *wavs) {
  char exe[1024], first[1024], second[1024];
  snprintf(exe, sizeof exe, "%s/X.EXE", dir);
  snprintf(first, sizeof first, "%s/RETAL.00", dir);
  snprintf(second, sizeof second, "%s/RETAL.01", dir);
  FILE *there = fopen(first, "rb");
  if (!there) { printf("no game files: the real driver is not checked\n"); return; }
  fclose(there);
  Game game;
  retal_open(&game, exe, first, second);
  const Bytes code = retal_resource(&game, 0, 15);
  static Driver d;
  static int16_t out[OPL_RATE * 60]; // a minute of each song to listen to
  const int effects[] = { 1, 2, 3, 4, 0xB, 0xC, 0xD, 0xF, 0x10, 0x12, 0x13, 0x14, 0x15, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x11, 0x16, 0x17, 0x18, 0x19 };
  const int count = (int)(sizeof effects / sizeof effects[0]);
  // Silencing the music leaves a channel counting as playing, so both are stopped after it.
  CHECK(driver_open(&d, code.data, code.size, ON_ADLIB));
  driver_effect(&d, 0, 3, 255);
  driver_silence(&d);
  printf("after silence, channel 0 counts as %d\n", driver_playing(&d, 0));
  driver_effect(&d, 0, 0, 255);
  CHECK(driver_playing(&d, 0) == 0);
  for (int n = 0; n < 6 + count; n++) {
    CHECK(driver_open(&d, code.data, code.size, ON_ADLIB));
    const bool song = n < 6;
    const int which = song ? n : effects[n - 6];
    if (song) driver_song(&d, which);
    else {
      driver_effect(&d, which >= 2 && which <= 3 ? 0 : 1, which, 255);
      if (which == 2 || which == 3) driver_period(&d, 4700);
      if (which == 4) driver_tone(&d, 1, 20);
    }
    const int length = OPL_RATE * (song && wavs ? 60 : 4);
    driver_render(&d, out, length);
    int loudest = 0;
    for (int i = 0; i < length; i++) if (abs(out[i]) > loudest) loudest = abs(out[i]);
    printf("%s %X: loudest %d%s\n", song ? "song" : "effect", which, loudest, d.ok ? "" : " FAILED");
    CHECK(d.ok);
    CHECK(loudest > 100);
    if (wavs) wav(wavs, song ? "song" : "effect", which, out, length);
  }
  // With an MT-32 it plays every song there as MIDI, and every effect on the speaker.
  for (int n = 0; n < 6 + count; n++) {
    int notes = 0, loudest = 0;
    CHECK(driver_open(&d, code.data, code.size, ON_MT32));
    d.midi = count_notes;
    d.midi_context = &notes;
    if (n < 6) driver_song(&d, n);
    else {
      driver_effect(&d, effects[n - 6] == 2 || effects[n - 6] == 3 ? 0 : 1, effects[n - 6], 255);
      if (effects[n - 6] == 2 || effects[n - 6] == 3) driver_period(&d, 4700);
    }
    driver_render(&d, out, OPL_RATE * 4);
    for (int i = 0; i < OPL_RATE * 4; i++) if (abs(out[i]) > loudest) loudest = abs(out[i]);
    CHECK(d.ok && (n < 6 ? notes > 20 && !loudest : !notes && loudest > 100));
  }
}

static int reported[SOUND_KINDS];
static void note(void *c, const SoundEvent *e) { (void)c; reported[e->kind]++; }

// What the game's state tells.
static void watching(void) {
  static CombatState s;
  static SoundWatch w;
  s.target = -1;
  FlightState f = { .alt = 500, .throttle = 250, .g = 10 };
  CombatControls pressed = { 0 };
  SoundFrame frame;
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(frame.engine && frame.throttle == 250 && frame.load == 10 && frame.warning == -1);
  s.gun_ready = 18, s.missile_count = 1, s.target = 3, s.decoy_id = 1, pressed.flare = true;
  s.explosions[0] = (Blast){ true, 100 * 65536, -200 * 65536, 0, BLAST_CANNON, 63, false };
  s.explosions[1] = (Blast){ true, 0, -500 * 65536, 0, BLAST_HIT, 63, true }; // the burning plane's: seen, not heard
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  sound_watch(&w, &s, &f, &(CombatControls){ 0 }, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(reported[SOUND_CANNON] == 1 && reported[SOUND_MISSILE] == 1 && reported[SOUND_LOCK] == 1);
  CHECK(reported[SOUND_DECOY] == 1 && reported[SOUND_CANNON_HIT] == 1 && reported[SOUND_EXPLOSION] == 0);
  s.damage = DAMAGE_ENGINE;
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(!frame.alarm);
  f.engine = 8;
  sound_watch(&w, &s, &f, &(CombatControls){ 0 }, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(frame.engine); // a dead engine runs down with its throttle
  // Gear, flaps, brakes, autopilot, jammer and stealth click, on and off; the next weapon has its own sound.
  reported[SOUND_VIEW] = 0;
#define SWITCH(change) do { change; sound_watch(&w, &s, &f, &(CombatControls){ 0 }, false, HEARD_COCKPIT, note, NULL, &frame); } while (0)
  SWITCH(f.devices ^= 0x0200); SWITCH(f.devices ^= 2); SWITCH(f.modes ^= 2); SWITCH(f.pilot ^= 2); SWITCH(s.ecm = true); SWITCH(s.stealth = true);
  SWITCH(f.devices ^= 0x0200);
  CHECK(reported[SOUND_VIEW] == 7 && !reported[SOUND_SELECT]);
  SWITCH((void)0);
  SWITCH(s.weapon = 2);
  CHECK(reported[SOUND_VIEW] == 7 && reported[SOUND_SELECT] == 1);
  s.damage |= DAMAGE_FATAL;
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(frame.alarm);
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(frame.alarm); // for as long as it burns
  sound_watch(&w, &s, &f, &pressed, true, HEARD_FAR, note, NULL, &frame);
  CHECK(!frame.alarm);
  f.ending = 1, f.reason = REASON_GEAR;
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(reported[SOUND_CRASH] == 1 && !frame.engine);
  f.ending = 0;
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  f.ending = 1, f.reason = REASON_NUKED;
  sound_watch(&w, &s, &f, &pressed, false, HEARD_COCKPIT, note, NULL, &frame);
  CHECK(reported[SOUND_NUKED] == 1 && reported[SOUND_CRASH] == 1);
}

int main(int argc, char **argv) {
  rules();
  hanging();
  machine();
  watching();
  if (argc > 1) original(argv[1], argc > 2 ? argv[2] : NULL);
  if (failures) printf("%d failures\n", failures);
  return failures != 0;
}
