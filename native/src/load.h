// Turns the player's game files into what the picture takes (port of src/classic/load.js, without
// what only missions, combat and the enhanced pictures use). Nothing from the game is stored in
// this source; art is read here.
#ifndef ORT_LOAD_H
#define ORT_LOAD_H
#include "breaks.h"
#include "mesh.h"
#include "world.h"

// A rectangle of pixels, one palette index each.
typedef struct { int w, h; const uint8_t *px; } Sprite;

// Levels of detail: from each distance, a model or (model -1) a dot.
typedef struct { int distance, model, dot; } Level;
typedef struct {
  int code, points, strength, wreck;
  int size[3];
  Level levels[OBJECT_LEVELS];
} Object;
typedef struct { Object *items; int count; } Objects;

enum { FONT_ROWS = 5, EXPLOSION_SIZES = 8, EXPLOSION_FRAMES = 6 };
typedef struct { uint8_t rows[128][FONT_ROWS]; uint8_t has[128]; } Font; // 3 bits a row
typedef struct { char hud[10][16], panel[10][16]; } Names;
typedef struct {
  char vector[88], for_zone[88], outcome[88], ejected[88], altitude[88], ejecting[88], crashed[88], score[88], kills[88];
  char eject[88], infrared[88], radar[88], splash[88], closing[88], structure[88], outside[88];
  char done[88], diagnostics[88], no_landing[88], go_back[88]; // once the mission's goals are met
  char quit[88], end[88];                     // on the HUD while standing
} Texts;

typedef struct {
  World world;
  MeshModel *models;
  int model_count, model_cap;
  Objects scenery, units, wrecks, weapons, decoys;
  Object cloud, plane, aircraft, bomber; // type codes 52h and 53h
  Breaks breaks[4]; // the last two, broken; then the player's F-22 and F-29
  int scorch;       // the wrecks' object that is a black patch as a tank leaves one, or -1
  MeshModel foam;   // the same, white: where a plane fell into water
  Object plane_gear[GEAR_STEPS]; // the same with the landing gear out, a step at a time
  Sprite explosions[EXPLOSION_SIZES][EXPLOSION_FRAMES];
  // Our own shadows, for the enhanced looks: models in the air, to throw one, and flat ones.
  struct { Object plane, gear[GEAR_STEPS]; int shadow; } own[2]; // what classic_choose_plane picks from
  int plane_shadow, canopy_air, canopy_ground, pilot_air, pilot_ground;
  Names names;
  Texts text;
  Font font;
  uint8_t face_colours[34][2];
  Palette palettes[THEATRE_COUNT];
  size_t map_bytes[THEATRE_COUNT]; // how much of each map is the game's; the rest is black
  Sprite sides[3], arch[3]; // the rear and side views' part of the cockpit, and the canopy over the pilot
  Sprite cockpit, screens, eject, maps[THEATRE_COUNT], corner_left, corner_right, hud_bar, canopy, pilot;
  Sprite warning_frames[2], device_frames[2], arm[2], run[2]; // the lamps' boxes, unlit and lit
  Bytes lamp_letters; // masks, two bytes for eight pixels (panel.c)
} ClassicData;

// Fails through ort_fail.
void load_classic(ClassicData *data, const Game *game);
void classic_choose_plane(ClassicData *data, int plane); // 0 the F-22, as loaded; 1 the F-29
// The same with a plain message instead.
bool load_classic_checked(ClassicData *data, const Game *game, char *error, size_t error_size);

#endif
