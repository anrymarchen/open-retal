// Draws the pictures native/tools/frames.js asks for, so that they can be compared with the
// JavaScript's.  openretal_frames <project folder> <poses file> <output file>
// The output is 64000 palette indexes a pose: game data, keep it in build/.
#include <stdlib.h>

#include "files.h"
#include "picture.h"
#include "replay.h"

int main(int argc, char **argv) {
  if (argc != 4) { fputs("openretal_frames <project folder> <poses> <output>\n", stderr); return 1; }
  static Game game;
  static ClassicData data;
  static Notes notes;
  char error[700];
  if (!files_open_game(argv[1], &game, &notes, error, sizeof error) || !load_classic_checked(&data, &game, error, sizeof error)) {
    fprintf(stderr, "%s\n", error);
    return 1;
  }
  FILE *in = ort_fopen(argv[2], "r"), *out = ort_fopen(argv[3], "wb");
  if (!in || !out) { fputs("cannot open the files\n", stderr); return 1; }
  static uint8_t pixels[SCREEN_PIXELS];
  static Replay replay;
  static char flying[1024];
  int done = 0;
  for (;;) {
    Scene s = { 0 };
    int lamps, unlimited, ejected, armed, abandoned;
    Body *e = &s.eye, *a = &s.abandoned;
    int wrecked;
    if (fscanf(in, "%d %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %d %d %lf %lf %d %d %d %d", &s.theatre, &e->x, &e->z, &e->altitude, &e->heading,
          &e->pitch, &e->bank, &s.speed, &s.g, &s.throttle, &s.fuel, &s.fuel_left, &lamps, &s.wind_west, &s.wind_south,
          &unlimited, &ejected, &armed, &abandoned) != 19) break;
    if (abandoned && fscanf(in, "%lf %lf %lf %lf %lf %lf", &a->x, &a->z, &a->altitude, &a->heading, &a->pitch, &a->bank) != 6) break;
    if (fscanf(in, "%d %d %lf %lf %d", &s.clock, &wrecked, &s.wreck_x, &s.wreck_z, &s.wreck_clock) != 5) break;
    s.has_wreck = wrecked != 0;
    s.stall = lamps & 1; s.gear = (uint8_t)(!(lamps & 2) ? 0 : lamps & 64 ? 6 : lamps & 128 ? 7 : 2);
    s.flaps = (uint8_t)(!(lamps & 4) ? 0 : lamps & 128 ? 6 : lamps & 64 ? 7 : 2); s.brakes = lamps & 8; s.autopilot = lamps & 16;
    s.threat = lamps & 32;
    s.unlimited = unlimited != 0; s.ejected = ejected != 0; s.eject_armed = armed != 0; s.has_abandoned = abandoned != 0;
    int in_fight, step;
    char script[1024];
    if (fscanf(in, "%d", &in_fight) != 1) break;
    const ClassicData *drawn = &data;
    if (in_fight) {
      // Poses of one fight come in the order of their steps: fly on from where it is.
      if (fscanf(in, "%d %1023[^\n]", &step, script) != 2) break;
      if (strcmp(script, flying) || step < done) {
        if (!replay_open(&replay, &game, &data, ort_fopen(script, "r"))) { fprintf(stderr, "cannot fly %s\n", script); return 1; }
        snprintf(flying, sizeof flying, "%s", script);
        done = 0;
      }
      for (; done < step; done++) if (!replay_step(&replay)) { fprintf(stderr, "%s ends before step %d\n", script, step); return 1; }
      s.combat = &replay.view;
      s.clock = replay.view.clock;
      drawn = &replay.mission.data;
    }
    picture_render(drawn, &s, pixels);
    fwrite(pixels, 1, sizeof pixels, out);
  }
  replay_close(&replay);
  fclose(in);
  fclose(out);
  return 0;
}
