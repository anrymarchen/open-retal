#include "audio.h"
#include <SDL3/SDL.h>
#include "driver.h"
#include "logic.h"
#include "roland.h"

enum { EFFECTS = 0x1F, SONGS = 6, CHANNELS = 2, MUSIC = CHANNELS, VOICES, CHUNK = 512, TICK = OPL_RATE / DRIVER_TICKS,
       LAST_LOOPING = 4 };

static const float ROLAND_LEVEL = 1; // beside the chip

typedef struct { float *samples; int count; } Sample;             // mono at OPL_RATE
typedef struct { const Sample *sample; int at, effect; bool loop; float gain; } Voice;

typedef struct { float in, out; } Steady; // a high-pass filter

struct Sound {
  SDL_AudioStream *stream; // its lock guards everything below
  Driver driver;
  Driver band;    // a second copy for the music, if it plays on another device than the effects
  bool apart;     // there is one
  Roland *roland; // what it plays on, or NULL: the Sound Blaster
  SoundLogic logic;
  Sample effects[EFFECTS], songs[SONGS];
  Voice voices[VOICES]; // replacement files that are playing
  Steady chip, band_chip;
  SoundVolumes volume;
  bool song;               // a song is playing
  float level; // of a replaced song
};

static const char *const NAMES[EFFECTS] = {
  [1] = "wind", [2] = "engine-outside", [3] = "engine", [4] = "warning",
  [0xB] = "explosion-far", [0xC] = "explosion-middle", [0xD] = "explosion", [0xF] = "beep",
  [0x10] = "view", [0x11] = "select", [0x12] = "lock", [0x13] = "cannon", [0x14] = "decoy", [0x15] = "missile",
  [0x1A] = "rolling", [0x1B] = "damage", [0x1C] = "crash", [0x1D] = "eject", [0x1E] = "landed",
};

static Sample load(const char *dir, const char *folder, const char *name) {
  Sample s = { NULL, 0 };
  char path[1024];
  if (!dir || !name || SDL_snprintf(path, sizeof path, "%s/%s/%s.wav", dir, folder, name) >= (int)sizeof path) return s;
  SDL_AudioSpec from, to = { SDL_AUDIO_F32, 1, OPL_RATE };
  Uint8 *data = NULL, *converted = NULL;
  Uint32 length = 0;
  int bytes = 0;
  if (!SDL_GetPathInfo(path, NULL)) return s;
  if (!SDL_LoadWAV(path, &from, &data, &length)
      || !SDL_ConvertAudioSamples(&from, data, (int)length, &to, &converted, &bytes)) {
    SDL_Log("%s: %s", path, SDL_GetError());
  } else {
    s.samples = (float *)converted;
    s.count = bytes / (int)sizeof(float);
  }
  SDL_free(data);
  return s;
}

static int sink_playing(void *context, int channel) {
  Sound *s = context;
  const Voice *v = &s->voices[channel];
  return v->sample ? v->effect : driver_playing(&s->driver, channel);
}

static void sink_start(void *context, int channel, int effect, int volume) {
  Sound *s = context;
  Voice *v = &s->voices[channel];
  *v = (Voice){ 0 };
  const bool replaced = effect > 0 && effect < EFFECTS && s->effects[effect].count;
  const bool silent = effect <= 0 || (replaced && s->logic.setting == SOUND_NONE);
  if (replaced && !silent)
    *v = (Voice){ &s->effects[effect], 0, effect, effect <= LAST_LOOPING, (float)volume / 255.0f };
  const bool known = effect > 0 && effect < EFFECTS;
  if (v->sample && known) v->gain *= s->volume.effect[effect] * s->volume.replaced;
  const int scaled = known ? SDL_min(255, (int)((float)volume * s->volume.effect[effect])) : volume;
  driver_effect(&s->driver, channel, replaced || silent ? 0 : effect, scaled);
}

static void sink_period(void *context, int period) {
  Sound *s = context;
  if (!s->voices[0].sample) driver_period(&s->driver, period);
}

static void sink_tone(void *context, int channel, int tone) {
  Sound *s = context;
  if (!s->voices[channel].sample) driver_tone(&s->driver, channel, tone);
}

static void sink_enable(void *context, bool effects) {
  Sound *s = context;
  if (!effects) s->voices[0] = s->voices[1] = (Voice){ 0 };
  driver_enable(&s->driver, effects);
}

// Some of the chip's waves are one-sided; a real card blocks the steady part.
static float steady(Steady *f, int16_t sample) {
  const float in = (float)sample / 16384.0f; // four full voices of the chip reach 1
  f->out = in - f->in + 0.999f * f->out;
  f->in = in;
  return f->out;
}

static void SDLCALL fill(void *context, SDL_AudioStream *stream, int needed, int total) {
  Sound *s = context;
  (void)total;
  for (int left = needed / (2 * (int)sizeof(float)); left > 0; left -= CHUNK) {
    int16_t chip[CHUNK], band[CHUNK] = { 0 };
    float roland[CHUNK * 2] = { 0 }, out[CHUNK * 2];
    const int n = left < CHUNK ? left : CHUNK;
    driver_render(&s->driver, chip, n);
    for (int at = 0; s->apart && at < n; at += TICK) { // so that each note keeps its time
      const int part = SDL_min(TICK, n - at);
      driver_render(&s->band, band + at, part);
      if (s->roland) roland_render(s->roland, roland + 2 * at, part);
    }
    for (int i = 0; i < n; i++) {
      const float effects = s->volume.all * s->volume.effects, music = s->volume.all * s->volume.music;
      float sum = steady(&s->chip, chip[i]) * (s->song && !s->apart ? music : effects) + steady(&s->band_chip, band[i]) * music;
      for (int k = 0; k < VOICES; k++) {
        Voice *v = &s->voices[k];
        if (!v->sample) continue;
        sum += v->sample->samples[v->at] * v->gain * (k == MUSIC ? music * s->level : effects);
        if (++v->at < v->sample->count) continue;
        if (v->loop) v->at = 0; else v->sample = NULL;
      }
      for (int side = 0; side < 2; side++) out[2 * i + side] = SDL_clamp(sum + roland[2 * i + side] * ROLAND_LEVEL * music, -1.0f, 1.0f);
    }
    SDL_PutAudioStreamData(stream, out, n * 2 * (int)sizeof(float));
  }
}

void sound_close(Sound *s) {
  if (!s) return;
  if (s->stream) SDL_DestroyAudioStream(s->stream);
  roland_close(s->roland);
  for (int i = 0; i < EFFECTS; i++) SDL_free(s->effects[i].samples);
  for (int i = 0; i < SONGS; i++) SDL_free(s->songs[i].samples);
  SDL_free(s);
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

// The music's own device, where it is not the effects'. The MT-32 only if its ROMs are there and the driver takes to it.
static void open_band(Sound *s, const unsigned char *code, size_t size, const SoundChoices *choices) {
  s->roland = choices->roms ? roland_open(choices->roms, choices->roland, OPL_RATE) : NULL;
  if (s->roland && driver_open(&s->band, code, size, ON_MT32)) {
    s->band.midi = roland_byte;
    s->band.midi_context = s->roland;
    s->apart = true;
    return;
  }
  roland_close(s->roland);
  s->roland = NULL;
  s->apart = choices->speaker && driver_open(&s->band, code, size, ON_ADLIB);
}

static Driver *player(Sound *s) { return s->apart ? &s->band : &s->driver; }

Sound *sound_open(const unsigned char *code, size_t size, const SoundChoices *choices) {
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    SDL_Log("No sound: %s", SDL_GetError());
    return NULL;
  }
  Sound *s = SDL_calloc(1, sizeof *s);
  if (!s) { SDL_QuitSubSystem(SDL_INIT_AUDIO); return NULL; }
  if (!driver_open(&s->driver, code, size, choices->speaker ? ON_SPEAKER : ON_ADLIB)) {
    SDL_Log("No sound: the driver in RETAL.00 does not run.");
    sound_close(s);
    return NULL;
  }
  open_band(s, code, size, choices);
  s->volume = (SoundVolumes){ 1, 1, 1, 1, { 0 } };
  s->level = 1;
  for (int i = 0; i < EFFECTS; i++) s->volume.effect[i] = 1;
  for (int i = 0; i < EFFECTS; i++) s->effects[i] = load(choices->effects_from, "sound", NAMES[i]);
  for (int i = 0; i < SONGS; i++) {
    char name[8];
    SDL_snprintf(name, sizeof name, "song%d", i);
    s->songs[i] = load(choices->music_from, "music", name);
  }
  sound_logic_init(&s->logic, (SoundSink){ s, sink_playing, sink_start, sink_period, sink_tone, sink_enable });
  const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, OPL_RATE };
  s->stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, fill, s);
  if (!s->stream) {
    SDL_Log("No sound: %s", SDL_GetError());
    sound_close(s);
    return NULL;
  }
  SDL_ResumeAudioStreamDevice(s->stream);
  return s;
}

void sound_volumes(Sound *s, const SoundVolumes *v) {
  if (!s) return;
  SDL_LockAudioStream(s->stream);
  s->volume = *v;
  SDL_UnlockAudioStream(s->stream);
}

void sound_event(Sound *s, const SoundEvent *e) {
  if (!s) return;
  SDL_LockAudioStream(s->stream);
  sound_logic_event(&s->logic, e);
  SDL_UnlockAudioStream(s->stream);
}

void sound_frame(Sound *s, const SoundFrame *f) {
  if (!s) return;
  SDL_LockAudioStream(s->stream);
  sound_logic_frame(&s->logic, f);
  SDL_UnlockAudioStream(s->stream);
}

void sound_cycle(Sound *s) {
  if (!s) return;
  SDL_LockAudioStream(s->stream);
  sound_logic_cycle(&s->logic);
  SDL_UnlockAudioStream(s->stream);
}

void sound_music(Sound *s, int song) {
  if (!s) return;
  SDL_LockAudioStream(s->stream);
  s->voices[MUSIC] = (Voice){ 0 };
  driver_silence(&s->driver);
  if (s->apart) driver_silence(&s->band);
  sound_logic_quiet(&s->logic); // so that no channel still counts as playing
  s->song = song >= 0 && song < SONGS;
  if (song >= 0 && song < SONGS) {
    if (s->songs[song].count) s->voices[MUSIC] = (Voice){ &s->songs[song], 0, 0, true, s->volume.replaced };
    else driver_song(player(s), song);
  }
  SDL_UnlockAudioStream(s->stream);
}

void sound_loudness(Sound *s, int level) {
  if (!s) return;
  SDL_LockAudioStream(s->stream);
  driver_volume(player(s), level);
  // The driver's steps as measured from its own song, for a replaced one: about 3.5 dB for each 20.
  s->level = SDL_powf(10, (float)(level - 240) * 3.5f / 400);
  SDL_UnlockAudioStream(s->stream);
}

void sound_quiet(Sound *s) {
  if (!s) return;
  SDL_LockAudioStream(s->stream);
  sound_logic_quiet(&s->logic);
  SDL_UnlockAudioStream(s->stream);
}

void sound_pause(Sound *s, bool paused) {
  if (!s) return;
  if (paused) SDL_PauseAudioStreamDevice(s->stream);
  else SDL_ResumeAudioStreamDevice(s->stream);
}
