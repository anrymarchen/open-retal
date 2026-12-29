// Draws poses with the graphics card, or writes their vertex lists, for native/tools/looks.js to
// compare with the JavaScript.
//   openretal_looks ROOT POSES OUTFOLDER [--streams]
// A line of POSES: see native/tools/looks.js. --streams writes the vertex list instead of the
// picture, and needs no graphics card.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"
#include "gl/gfx.h"
#include "highres/highres.h"
#include "highres/shared.h"
#include "replay.h"

static ClassicData data;

static int fail(const char *what) { fprintf(stderr, "%s\n", what); return 1; }

// One vertex list: its ranges, the number of puffs and of numbers, the puffs, the numbers.
static void write_list(FILE *out, const ClassicData *drawn, const Scene *s, const SceneOptions *options, const VisibleLook *own, Stream *stream) {
  Built built;
  scene_build(&built, drawn, s, options, own, stream);
  const int ranges[] = { built.clutter.count, built.flat.count, built.solid.first, built.solid.count, built.casters.count,
    built.air_casters.count, built.ground_casters.first, built.ground_casters.count, built.bursts.count, built.shadows.count, built.clouds.count };
  const int numbers = (int)stream->n;
  fwrite(ranges, sizeof ranges, 1, out);
  fwrite(&built.puff_count, sizeof built.puff_count, 1, out);
  fwrite(&numbers, sizeof numbers, 1, out);
  fwrite(built.puffs, sizeof *built.puffs, (size_t)built.puff_count, out);
  fwrite(stream->v, sizeof *stream->v, stream->n, out);
  scene_free(&built);
}

int main(int argc, char **argv) {
  if (argc < 4) return fail("openretal_looks ROOT POSES OUTFOLDER [--streams]");
  const bool streams = argc > 4 && !strcmp(argv[4], "--streams");
  static Game game;
  static Notes notes;
  char error[700];
  if (!files_open_game(argv[1], &game, &notes, error, sizeof error) || !load_classic_checked(&data, &game, error, sizeof error)) return fail(error);
  FILE *in = fopen(argv[2], "r");
  if (!in) return fail("no poses file");

  SDL_Window *window = NULL;
  Gfx *gfx = NULL;
  if (!streams) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return fail(SDL_GetError());
    gfx = gfx_open("openretal_looks", 320, 200, SDL_WINDOW_HIDDEN, &window, error, sizeof error);
    if (!gfx) return fail(error);
    printf("%s\n", gfx_describe(gfx));
  }

  Stream stream = { 0 };
  int count = 0;
  for (;;) {
    Scene s = { 0 };
    GfxOptions o = { 0 };
    int lamps, unlimited, ejected, armed, abandoned, wrecked, full, shadows, shallows, ground, clouds, sx, sy;
    Body *e = &s.eye, *a = &s.abandoned;
    if (fscanf(in, "%d %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf %d %d %lf %lf %d %d %d %d", &s.theatre, &e->x, &e->z, &e->altitude, &e->heading,
          &e->pitch, &e->bank, &s.speed, &s.g, &s.throttle, &s.fuel, &s.fuel_left, &lamps, &s.wind_west, &s.wind_south,
          &unlimited, &ejected, &armed, &abandoned) != 19) break;
    if (abandoned && fscanf(in, "%lf %lf %lf %lf %lf %lf", &a->x, &a->z, &a->altitude, &a->heading, &a->pitch, &a->bank) != 6) break;
    if (fscanf(in, "%d %d %lf %lf %d", &s.clock, &wrecked, &s.wreck_x, &s.wreck_z, &s.wreck_clock) != 5) break;
    if (fscanf(in, "%d %d %d %d %d %d %lf %d %d", &o.look, &full, &shadows, &shallows, &ground, &clouds, &o.time, &sx, &sy) != 9) break;
    s.stall = lamps & 1; s.gear = (uint8_t)(!(lamps & 2) ? 0 : lamps & 64 ? 6 : lamps & 128 ? 7 : 2);
    s.flaps = (uint8_t)(!(lamps & 4) ? 0 : lamps & 128 ? 6 : lamps & 64 ? 7 : 2); s.brakes = lamps & 8; s.autopilot = lamps & 16;
    s.threat = lamps & 32;
    s.unlimited = unlimited != 0; s.ejected = ejected != 0; s.eject_armed = armed != 0; s.has_abandoned = abandoned != 0;
    s.has_wreck = wrecked != 0;
    o.full = full != 0; o.shadows = shadows != 0; o.shallows = shallows != 0; o.ground = ground != 0; o.clouds = clouds != 0;

    int in_fight, step;
    char script[1024];
    static Replay replay;
    const ClassicData *drawn = &data;
    if (fscanf(in, "%lf %d", &s.enemy_fade, &in_fight) != 2) break;
    if (in_fight) {
      if (fscanf(in, "%d %1023[^\n]", &step, script) != 2) break;
      if (!replay_open(&replay, &game, &data, ort_fopen(script, "r"))) return fail("cannot fly a fight");
      for (int i = 0; i < step; i++) if (!replay_step(&replay)) return fail("a fight ends too soon");
      s.combat = &replay.view;
      s.clock = replay.view.clock;
      drawn = &replay.mission.data;
    }

    char file[1024];
    snprintf(file, sizeof file, "%s/%d.%s", argv[3], count, streams ? "f32" : "rgba");
    FILE *out = fopen(file, "wb");
    if (!out) return fail("cannot write");
    if (streams) {
      // As the renderer builds it, at the pictures' width.
      const Look *look = o.look >= 0 ? &LOOKS[o.look] : NULL;
      VisibleLook own = { .own_shadows = look != NULL };
      if (look && look->shadow) {
        double sun[3];
        sun_direction(look->sun, sun);
        own.throws = true; own.sun_fall[0] = -sun[0] / sun[1]; own.sun_fall[1] = -sun[2] / sun[1];
      }
      SceneOptions options = { .unlimited = s.unlimited, .looks = look != NULL, .rows = s.ejected ? SCREEN_H : WINDOW_ROWS,
        .clutter_reach = look ? CLUTTER_REACH : 0, .line_pixel = look ? 320.0 / (full ? 320 * sx : 320) : 0 };
      write_list(out, drawn, &s, &options, &own, &stream);
      if (s.enemy_fade > 0 && s.enemy_fade < 1) { // the enemy alone, as the renderer draws it fading
        Scene ghosts = s;
        ghosts.ghosts = true;
        options.line_pixel = 320.0 / (full ? 320 * sx : 320);
        options.clutter_reach = 0;
        write_list(out, drawn, &ghosts, &options, &own, &stream);
      }
    } else {
      const int w = 320 * sx, h = 200 * sy;
      uint8_t *rgba = malloc((size_t)w * (size_t)h * 4);
      if (!rgba || !gfx_picture(gfx, drawn, &s, &o, NULL, w, h) || !gfx_read(gfx, rgba)) return fail("frame");
      fwrite(rgba, 4, (size_t)w * (size_t)h, out);
      free(rgba);
    }
    fclose(out);
    count++;
  }
  fclose(in);
  if (streams) { // the soft cloud's outline picture
    static uint8_t rgba[OUTLINE_SIZE * OUTLINE_SIZE * 4];
    double half[2];
    int model = -1;
    for (int i = 0; i < OBJECT_LEVELS; i++) if (data.cloud.levels[i].model >= 0) model = data.cloud.levels[i].model;
    char file[1024];
    snprintf(file, sizeof file, "%s/outline.rgba", argv[3]);
    FILE *out = model >= 0 ? fopen(file, "wb") : NULL;
    if (!out) return fail("cannot write the outline");
    cloud_outline(&data.models[model], rgba, half);
    fwrite(rgba, 1, sizeof rgba, out);
    fclose(out);
  }
  free(stream.v);
  gfx_close(gfx);
  if (window) SDL_DestroyWindow(window);
  SDL_Quit();
  printf("%d %s written\n", count, streams ? "vertex lists" : "pictures");
  return 0;
}
