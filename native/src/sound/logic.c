#include "logic.h"
#include <stdint.h>

enum { OUTER, COCKPIT };
enum { SILENCE = 0, WIND = 1, ENGINE_OUTSIDE = 2, ENGINE = 3, WARNING = 4, BLAST_FAR = 0xB,
       BLAST_MIDDLE = 0xC, BLAST_NEAR = 0xD };

static const int COCKPIT_EFFECT[SOUND_KINDS] = {
  [SOUND_BEEP] = 0xF, [SOUND_VIEW] = 0x10, [SOUND_SELECT] = 0x11, [SOUND_LOCK] = 0x12, [SOUND_CANNON] = 0x13,
  [SOUND_DECOY] = 0x14, [SOUND_MISSILE] = 0x15, [SOUND_ROLLING] = 0x1A, [SOUND_DAMAGE] = 0x1B,
};

static int playing(SoundLogic *l, int channel) { return l->sink.playing(l->sink.context, channel); }
static void start(SoundLogic *l, int channel, int effect, int volume) {
  l->sink.start(l->sink.context, channel, effect, volume);
}

void sound_logic_init(SoundLogic *l, SoundSink sink) {
  *l = (SoundLogic){ .sink = sink, .setting = SOUND_ALL };
}

void sound_logic_quiet(SoundLogic *l) {
  l->alarm = false;
  start(l, OUTER, 0, 255);
  start(l, COCKPIT, 0, 255);
}

void sound_logic_cycle(SoundLogic *l) {
  l->setting = (SoundSetting)((l->setting + 1) % 3);
  l->sink.enable(l->sink.context, l->setting != SOUND_NONE);
  if (!l->alarm) start(l, COCKPIT, COCKPIT_EFFECT[SOUND_BEEP], 255);
}

static void explosion(SoundLogic *l, const SoundEvent *e, int shift) {
  int64_t dx = (int64_t)e->x - l->x, dy = (int64_t)e->y - l->y, dz = (int64_t)e->z - l->z;
  int64_t d = (dx * dx + dy * dy + dz * dz) >> 16;
  if (d >= 1024) return;
  d <<= shift;
  if (d >= 1024) return;
  if (d > 511) d = 511;
  const int volume = 255 - (int)((d >> 1) & 255) / 4;
  if (playing(l, COCKPIT) == WARNING) start(l, COCKPIT, 0, 255);
  start(l, OUTER, volume >= 0xEC ? BLAST_NEAR : volume >= 0xD7 ? BLAST_MIDDLE : BLAST_FAR, volume);
}

void sound_logic_event(SoundLogic *l, const SoundEvent *e) {
  switch (e->kind) {
    case SOUND_EXPLOSION: explosion(l, e, 0); return;
    case SOUND_CANNON_HIT: explosion(l, e, 1); return;
    case SOUND_BLAST: explosion(l, e, 3); return;
    case SOUND_PLAYER_BLOWN: start(l, OUTER, BLAST_NEAR, 255); return;
    case SOUND_CRASH: start(l, OUTER, 0x1C, 255); return;
    case SOUND_EJECT: return; // the original's sound for it is not identified yet
    case SOUND_LANDED: start(l, OUTER, 0x1E, 255); return;
    case SOUND_NUKED: start(l, OUTER, 0x1D, 255); return;
    default: break;
  }
  if (e->kind < 0 || e->kind >= SOUND_KINDS) return;
  const int effect = COCKPIT_EFFECT[e->kind];
  if (!effect || l->alarm) return;
  if (!e->stop) start(l, COCKPIT, effect, 255);
  else if (playing(l, COCKPIT) == effect) start(l, COCKPIT, 0, 255);
}

static void engine(SoundLogic *l, const SoundFrame *f) {
  const int now = playing(l, OUTER);
  if (now > ENGINE) return; // an explosion or the end of the flight
  int effect = 0, period = -1;
  if (l->setting == SOUND_ALL && f->view == HEARD_FAR) {
    effect = f->y > 80 ? WIND : SILENCE; // the wind, well above the ground
  } else if (l->setting == SOUND_ALL && f->engine) {
    if (f->view == HEARD_COCKPIT) {
      if (f->throttle > 0) effect = ENGINE, period = (0x87F + 2 * f->load - 2 * f->throttle) * 4;
    } else if (f->view == HEARD_OUTSIDE && f->throttle > 0) {
      effect = ENGINE_OUTSIDE, period = (0x39D + 2 * f->load - f->throttle) * 4;
    } else {
      effect = f->y > 80 ? WIND : SILENCE;
    }
  }
  if (effect != now) start(l, OUTER, effect, 255);
  if (period > 0) l->sink.period(l->sink.context, period);
}

static void warning(SoundLogic *l, const SoundFrame *f) {
  if (playing(l, OUTER) >= 6) return;
  const int now = playing(l, COCKPIT);
  if (now > WARNING) return;
  if (f->view != HEARD_FAR && f->warning >= 0 && f->warning < 0x7E) {
    if (now != WARNING) start(l, COCKPIT, WARNING, 255);
    l->sink.tone(l->sink.context, COCKPIT, f->warning / 2);
  } else if (now == WARNING) {
    start(l, COCKPIT, 0, 255);
  }
}

// Once the alarm sounds, the original starts no other cockpit sound (430E clears the 4250 that 424B
// tests) until the pilot is out (A106). Asked for in every frame, so that nothing silences it.
static void alarm(SoundLogic *l, const SoundFrame *f) {
  const int effect = COCKPIT_EFFECT[SOUND_DAMAGE];
  if (f->alarm && playing(l, COCKPIT) != effect) start(l, COCKPIT, effect, 255);
  if (!f->alarm && l->alarm && playing(l, COCKPIT) == effect) start(l, COCKPIT, 0, 255);
  l->alarm = f->alarm;
}

void sound_logic_frame(SoundLogic *l, const SoundFrame *f) {
  l->view = f->view;
  l->x = f->x, l->y = f->y, l->z = f->z;
  engine(l, f);
  warning(l, f);
  alarm(l, f);
}
