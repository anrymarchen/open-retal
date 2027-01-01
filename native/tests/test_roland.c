// The MT-32: what the player is told without the ROMs and, with them, the original's music on it.
// test_roland [game-data] [folder of ROMs] [folder for WAV files]
#include "roland.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include "sound/driver.h"
#include "load.h"
#include "retal.h"

static int failures;
#define CHECK(ok) do { if (!(ok)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #ok); failures++; } } while (0)

enum { SECONDS = 30, TICK = OPL_RATE / DRIVER_TICKS, LENGTH = OPL_RATE * SECONDS / TICK * TICK };

static void without(void) {
  char missing[300] = "";
  CHECK(!roland_ready("no such folder", ROLAND_MT32, missing, sizeof missing));
  CHECK(missing[0]);
  CHECK(!roland_open("no such folder", ROLAND_MT32, OPL_RATE));
  // Files of the other model are named as such.
  const RolandFiles newer = { .control = { false, true }, .pcm = { false, true } }, mixed = { .control = { true, false }, .pcm = { false, true } };
  roland_advise(&newer, ROLAND_CM32L, missing, sizeof missing);
  CHECK(!missing[0]);
  roland_advise(&newer, ROLAND_MT32, missing, sizeof missing);
  CHECK(SDL_strstr(missing, "for the CM-32L, not the MT-32") && SDL_strstr(missing, "Choose CM-32L") && SDL_strstr(missing, "MT32_CONTROL.ROM and MT32_PCM.ROM"));
  roland_advise(&mixed, ROLAND_MT32, missing, sizeof missing);
  CHECK(SDL_strstr(missing, "MT32_PCM.ROM") && SDL_strstr(missing, "for the CM-32L"));
  roland_advise(&mixed, ROLAND_CM32L, missing, sizeof missing);
  CHECK(SDL_strstr(missing, "CM32L_CONTROL.ROM") && SDL_strstr(missing, "for the MT-32"));
  roland_close(NULL);
}

static double rms(const float *s, int count) {
  double sum = 0;
  for (int i = 0; i < count; i++) sum += (double)s[i] * (double)s[i];
  return SDL_sqrt(sum / count);
}

static void with(const char *data, const char *roms, const char *wavs) {
  char missing[300], exe[1024], first[1024], second[1024];
  SDL_snprintf(exe, sizeof exe, "%s/X.EXE", data);
  SDL_snprintf(first, sizeof first, "%s/RETAL.00", data);
  SDL_snprintf(second, sizeof second, "%s/RETAL.01", data);
  if (!SDL_GetPathInfo(first, NULL)) { printf("no game files: the music is not checked\n"); return; }
  Roland *second_model = roland_ready(roms, ROLAND_CM32L, missing, sizeof missing) ? roland_open(roms, ROLAND_CM32L, OPL_RATE) : NULL;
  CHECK(missing[0] || second_model);
  roland_close(second_model);
  if (!roland_ready(roms, ROLAND_MT32, missing, sizeof missing)) { printf("no ROMs: the music is not checked. %s\n", missing); return; }
  Game game;
  retal_open(&game, exe, first, second);
  const Bytes code = retal_resource(&game, 0, 15);
  static Driver band, chip;
  static float out[LENGTH * 2], beside[LENGTH];
  static int16_t samples[LENGTH];
  const Uint64 opening = SDL_GetTicksNS();
  Roland *roland = roland_open(roms, ROLAND_MT32, OPL_RATE);
  printf("opened in %.0f ms\n", (double)(SDL_GetTicksNS() - opening) / 1e6);
  CHECK(roland);
  if (!roland) return;
  for (int song = 0; song < 6; song++) {
    CHECK(driver_open(&band, code.data, code.size, ON_MT32) && driver_open(&chip, code.data, code.size, ON_ADLIB));
    band.midi = roland_byte;
    band.midi_context = roland;
    driver_song(&band, song);
    driver_song(&chip, song);
    const Uint64 began = SDL_GetTicksNS();
    for (int at = 0; at < LENGTH; at += TICK) {
      driver_render(&band, samples, TICK);
      roland_render(roland, out + 2 * at, TICK);
    }
    const double took = (double)(SDL_GetTicksNS() - began) / 1e9;
    driver_render(&chip, samples, LENGTH);
    for (int i = 0; i < LENGTH; i++) beside[i] = (float)samples[i] / 16384.0f;
    float loudest = 0;
    for (int i = 0; i < LENGTH * 2; i++) loudest = SDL_max(loudest, SDL_fabsf(out[i]));
    printf("song %d: loudness %.3f, highest %.2f, the AdLib's %.3f; %.1f %% of the time\n", song, rms(out, LENGTH * 2), (double)loudest, rms(beside, LENGTH), took / SECONDS * 100);
    CHECK(rms(out, LENGTH * 2) > 0.005 && loudest < 1.5f);
    if (wavs) {
      char path[1024];
      SDL_snprintf(path, sizeof path, "%s/mt32-song%d.raw", wavs, song);
      SDL_SaveFile(path, out, sizeof out);
    }
  }
  roland_close(roland);
}

int main(int argc, char **argv) {
  without();
  if (argc > 2) with(argv[1], argv[2], argc > 3 ? argv[3] : NULL);
  return failures != 0;
}
