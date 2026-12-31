// One picture of the classic view: 320x200 palette indexes (port of src/classic world.js,
// draw.js, hud.js, panel.js, eject.js, range.js and frame.js, without combat and missions).
// Game axes: x east, y down, z north; angles in degrees (bearing, nose up +, right wing down +).
#ifndef ORT_PICTURE_H
#define ORT_PICTURE_H
#include <stdbool.h>

#include "load.h"

enum { SCREEN_W = 320, SCREEN_H = 200, SCREEN_PIXELS = SCREEN_W * SCREEN_H, WINDOW_ROWS = 112 };

// How far the original looks: a square around the plane, half size RANGE + altitude.
enum { RANGE = 10240, EDGE = 32768 };
// Outside the war zone: off the map, which does not wrap (docs/war-zone.md).
static inline bool outside_zone(double x, double z) { return x < -EDGE || x >= EDGE || z < -EDGE || z >= EDGE; }

typedef struct { double x, z, altitude, heading, pitch, bank; } Body;

struct CombatView; // the fight as drawn (combat/combat.h)

// What a picture shows.
typedef struct {
  int theatre;
  Body eye;
  double speed, g;          // knots, load factor
  double throttle, fuel;    // 0..1
  int fuel_left;            // the game's fuel word; below 0: not known
  bool stall, brakes, autopilot, threat;
  uint8_t gear, flaps; // 0 up, 2 down, 6 strained, 7 broken
  double wind_west, wind_south; // how far the clouds have drifted
  bool unlimited;           // view distance
  bool ejected;             // the pilot hangs under the parachute
  bool external;            // eye is a camera outside (no cockpit or HUD), and plane is the player's
  Body plane;
  int gear_out;             // of the plane: 0 in, to GEAR_STEPS all the way out
  bool bare;                // from the cockpit, but without its panel and HUD (the other views)
  uint8_t side;             // then: 0 to the rear, 1 left, 2 right
  bool full;                // then: nothing of the cockpit, the front over the whole screen (F5)
  bool eject_armed;
  bool hud_off;             // H: the HUD's glass without its symbols
  bool has_abandoned;       // the plane left behind
  Body abandoned;
  bool has_wreck;           // the plane left behind has come down
  double wreck_x, wreck_z;  // where, in pose units
  int wreck_clock;          // when
  bool in_pieces;           // the player's plane is: there is none to draw
  int clock;                // ticks, for blinking
  uint8_t page[3];          // left, middle and right display: the original's page less one
  bool target_camera;       // the middle display's camera is ours, on the target (parked), not the missile's
  bool camera_apart;        // its picture is drawn by someone else: leave 255 there
  int rides;                // the eye is on this missile of the player's, from 1: it is not drawn
  const char *message;      // panel message, or NULL
  const char *question;     // ours: waiting for Y or N, or NULL
  const char *hint;         // ours: the targets, on top of any view, or NULL
  const char *advice;       // on the HUD while standing: how to end the mission, or NULL
  const struct CombatView *combat; // NULL: no fight
  double enemy_fade;        // enhanced pictures: how much of the enemy has faded out, 0 to 1
  bool no_clutter;    // without the dots on the ground
  bool classic_clutter; // as far as the original's and as sharp at the edge, in the looks too
  bool plane_shadows; // flat shadows under planes where a picture has none (ours, off unless asked)
  bool ghosts;              // build the fading enemy alone
} Scene;

typedef enum { OUTCOME_CRASHED, OUTCOME_DAMAGED, OUTCOME_OBJECT, OUTCOME_EJECTED, OUTCOME_NUKED } Outcome;
void picture_outcome(const ClassicData *data, Outcome outcome, int score, int kills, uint8_t pixels[SCREEN_PIXELS]);

// data->palettes[scene->theatre] is the palette of the result.
void picture_render(const ClassicData *data, const Scene *scene, uint8_t pixels[SCREEN_PIXELS]);

// The middle display's third page, a camera (camera.c). look: what it sees, for a window whose middle
// 64 by 52 pixels are shown. Nothing but CAMERA_ON fills it.
typedef enum { CAMERA_ON, CAMERA_NOISE, CAMERA_LOST } CameraState;
CameraState camera_scene(const Scene *scene, Scene *look);
// Whether that picture is on the panel now, not hidden by damage or the ejection's sign.
bool camera_shown(const Scene *scene, Scene *look);

// The pieces, for tests and for what comes later.
void picture_world(const ClassicData *data, const Scene *scene, int rows, uint8_t *pixels);
void picture_hud(const ClassicData *data, const Scene *scene, uint8_t *pixels);
void picture_panel(const ClassicData *data, const Scene *scene, uint8_t *pixels);
void picture_eject(const ClassicData *data, const Scene *scene, uint8_t *pixels);
// What of the cockpit the rear and side views show: the pilot under the canopy, a sill.
void picture_side(const ClassicData *data, const Scene *scene, uint8_t *pixels);
// How many rows of the world to draw; their middle is where the view looks. The cockpit covers the lowest.
// A yes or no question in a box, over any 320x200 picture.
void picture_question(const Font *font, const char *question, int dark, int light, uint8_t *px);
void picture_hint(const ClassicData *data, const Scene *scene, uint8_t *px);
int picture_rows(const Scene *scene);

// Ticks the wreck goes on exploding.
enum { BURNING = 250 };

// Radar contacts on the left screen: turned with the plane, shown within 20 pixels; the colour
// by height against the plane. Positions are the game's 16.16. range: 20, 10, 5 or 2. Returns how many are shown.
typedef struct { int32_t x, y, z; } Contact;
int picture_contacts(const Scene *scene, const Contact *contacts, int count, int range, uint8_t *pixels);

int picture_altitude_feet(double units);
void picture_sector_name(double x, double z, char out[3]);
int picture_bearing_back(double x, double z);
// Where the map screen starts in the theatre's map picture: 512 units a pixel, north up.
int picture_map_offset(double x, double z);
int picture_segments(double fraction);

// ---- drawing ----
static inline void set_pixel(uint8_t *px, int x, int y, int c) {
  if (x >= 0 && x < SCREEN_W && y >= 0 && y < SCREEN_H) px[y * SCREEN_W + x] = (uint8_t)c;
}
// The 3x5 font in 4 pixel cells.
void draw_text(uint8_t *px, const Font *font, const char *text, int x, int y, int colour);
// clear: the transparent index, or -1. rows [first, first + count) of the sprite.
void draw_blit(uint8_t *px, Sprite sprite, int x, int y, int clear, int first, int count);

#endif
