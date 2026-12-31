// Cockpit panel: the art, then gauges and the three small screens (port of
// src/classic/panel.js).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "combat/combat.h"
#include "jsmath.h"
#include "picture.h"

enum { TOP = 112, RED = 10, GREEN = 5, AMBER = 9, UNLIT = 1, SHADE = 2 };
// Ten segments, four pixel rows each; colour depends on the segment's zone.
typedef struct { int low, mid, high; } Zones;
typedef struct { int y, split[2]; Zones rows[4]; } Gauge;
static const Gauge GAUGES[2] = {
  { 120, { 2, 8 }, { { 6, 5, 4 }, { 13, 12, 9 }, { 6, 5, 10 }, { 2, 2, 4 } } },
  { 126, { 2, 4 }, { { 4, 6, 5 }, { 9, 13, 12 }, { 10, 6, 5 }, { 4, 2, 2 } } },
};
int picture_segments(double fraction) {
  const double n = floor(fraction * 10 + 1e-9);
  return n < 0 ? 0 : n > 10 ? 10 : (int)n;
}
// Ring of marks round the map's centre: row, how many, offsets from the centre column.
static const int COMPASS[13][7] = {
  { -7, 3, -2, 0, 2 }, { -6, 5, -4, -3, 0, 3, 4 }, { -5, 2, -5, 5 }, { -4, 2, -6, 6 }, { -3, 2, -6, 6 }, { -2, 2, -7, 7 }, { 0, 5, -7, -6, 0, 7 },
  { 2, 2, -7, 7 }, { 3, 2, -6, 6 }, { 4, 2, -6, 6 }, { 5, 2, -5, 5 }, { 6, 5, -4, -3, 0, 3, 4 }, { 7, 3, -2, 0, 2 } };
// Ammunition counts at the stations of the weapons page.
static const int STATIONS[7][2] = { { 132, 179 }, { 140, 171 }, { 148, 165 }, { 160, 163 }, { 172, 165 }, { 180, 171 }, { 188, 179 } };

// ---- the lamps (X.EXE: B080-B245) --------------------------------------------------------------
// Every lamp is the original's own art: frames in pictures, and letters as masks in which a pixel
// is black, the shade or the letters' colour. An unlit lamp has black for its shade.
enum { OFF, LOW_, HIGH_, FULL_ }; // a lamp's two bits: amber, red blinking, red
enum { FLASH = 16 };              // ticks on, then as long off (bit 4 of the frame's clock)

static void letters(const ClassicData *data, uint8_t *px, int at, int bytes, int rows, int x, int y, int colour) {
  const uint8_t *mask = data->lamp_letters.data + at;
  for (int r = 0; r < rows; r++) for (int i = 0; i < 8 * bytes; i++) {
    const uint8_t *m = mask + (r * bytes + i / 8) * 2;
    const int bit = 7 - i % 8, solid = m[0] >> bit & 1, tinted = m[1] >> bit & 1;
    if (solid || tinted) px[(y + r) * SCREEN_W + x + i] = (uint8_t)(!tinted ? 0 : solid ? colour : colour == UNLIT ? 0 : SHADE);
  }
}

// The eight lamps that are letters alone (B204).
typedef struct { int at, bytes, rows, x, y; } Letters;
static const Letters THREAT = { 0x000, 4, 5, 256, 126 }, STEL = { 0x1ac, 2, 5, 272, 118 }, ECM = { 0x198, 2, 5, 256, 118 },
  STALL = { 0x028, 3, 5, 32, 117 }, LCH = { 0x17c, 2, 7, 208, 129 }, LOK = { 0x160, 2, 7, 208, 116 },
  FIRE_LOWER = { 0x046, 3, 7, 88, 126 }, FIRE_UPPER = { 0x046, 3, 7, 88, 117 };
static void lamp(const ClassicData *data, uint8_t *px, const Letters *l, bool lit, int colour) {
  letters(data, px, l->at, l->bytes, l->rows, l->x, l->y, lit ? colour : UNLIT);
}

// FUE, ENG, ALT, R D, WEP and COM (B1ED).
static void warning_lamp(const ClassicData *data, uint8_t *px, int i, int state, int clock) {
  static const int colours[4] = { UNLIT, AMBER, RED, RED };
  if (state == HIGH_ && (clock & FLASH)) state = OFF; // in turn with the FIRE lamps
  draw_blit(px, data->warning_frames[state != OFF], 112 + 16 * i, 119, -1, 0, 11);
  letters(data, px, 0xe8 + 20 * i, 2, 5, 112 + 16 * i, 122, colours[state]);
}

// GEAR, FLAP, BRKS and AUTO (B1D6). state: 1 on, 2 strained, 3 broken.
static void device_lamp(const ClassicData *data, uint8_t *px, int i, int state) {
  static const int colours[4] = { UNLIT, GREEN, AMBER, RED };
  draw_blit(px, data->device_frames[state != OFF], 0, 154 + 11 * i, -1, 0, 11);
  letters(data, px, 0x70 + 30 * i, 3, 5, 0, 157 + 11 * i, colours[state]);
}
static int device_state(int device) { return device == 6 ? 2 : device == 7 ? 3 : device ? 1 : 0; }

// threat: something shows on a radar or the warning receiver (BAE4, BB1D, BB5D, B886).
static void draw_lamps(const ClassicData *data, const Scene *scene, bool threat, uint8_t *px) {
  const CombatView *combat = scene->combat;
  const int clock = combat ? combat->clock : scene->clock, damage = combat ? combat->damage : 0;
  lamp(data, px, &THREAT, threat, GREEN);
  lamp(data, px, &ECM, combat && combat->ecm, GREEN);
  lamp(data, px, &STEL, combat && combat->stealth, GREEN);
  lamp(data, px, &STALL, scene->stall, GREEN);
  lamp(data, px, &LOK, combat && combat->lok, RED);
  lamp(data, px, &LCH, combat && combat->lch, RED);
  // Nothing is there until a fire; then red and grey in turn.
  const int fire = combat ? combat->fire_lamps : 0;
  if (fire & 1) lamp(data, px, &FIRE_UPPER, clock & FLASH, RED);
  if (fire & 2) lamp(data, px, &FIRE_LOWER, clock & FLASH, RED);
  device_lamp(data, px, 0, device_state(scene->gear));
  device_lamp(data, px, 1, device_state(scene->flaps));
  device_lamp(data, px, 2, scene->brakes);
  device_lamp(data, px, 3, scene->autopilot);
  // F2B9-F30E. Fuel under 2000, under 500 and none; the engine dead or stopped; under 500, 200
  // and 50 feet; then what damage put out (red) or only hit (the high byte, amber).
  const int fuel = scene->fuel_left, height = (int)floor(scene->eye.altitude);
  const int states[6] = {
    fuel < 0 || fuel >= 2000 ? OFF : fuel >= 500 ? LOW_ : fuel ? HIGH_ : FULL_,
    damage & DAMAGE_ENGINE ? FULL_ : scene->throttle * 500 < 1 ? LOW_ : OFF,
    height >= 145 ? OFF : height >= 70 ? LOW_ : height >= 32 ? HIGH_ : FULL_,
#define HURT(bit) (damage & (bit) ? FULL_ : damage & ((bit) << 8) ? LOW_ : OFF)
    HURT(4), HURT(2), HURT(1),
#undef HURT
  };
  for (int i = 0; i < 6; i++) warning_lamp(data, px, i, states[i], clock);
  draw_blit(px, data->arm[combat && combat->arm], 0, 139, -1, 0, 12);
  // RUN: lit under 40% (B085; seen in the original, though its manual says from 20% up).
  draw_blit(px, data->run[scene->throttle * 500 < 200], 296, 138, -1, 0, 12);
}

// A knocked-out display shows grey static that keeps changing, as seen in the original: 7 pixels
// in 10 black, the rest in the greys. The three are 64 by 52 from row 146.
enum { NOISE_TICKS = 8 };
static int64_t static_seed(int clock) { return clock / NOISE_TICKS * 2 + 1; }
static void draw_static(uint8_t *px, int left, int64_t *seed) {
  static const int up_to[5] = { 70, 80, 89, 95, 100 }, colour[5] = { 0, 1, 2, 7, 12 };
  for (int row = 146; row < 198; row++) for (int x = left; x < left + 64; x++) {
    *seed = (*seed * 25173 + 13849) % 65536;
    const int r = (int)(*seed * 100 / 65536);
    int i = 0;
    while (r >= up_to[i]) i++;
    px[row * 320 + x] = (uint8_t)colour[i];
  }
}
static void draw_broken(uint8_t *px, int broken, int clock) {
  static const int bits[3] = { 1, 2, 4 }, left[3] = { 32, 128, 224 };
  int64_t seed = static_seed(clock);
  for (int b = 0; b < 3; b++) if (broken & bits[b]) draw_static(px, left[b], &seed);
}

int picture_map_offset(double x, double z) {
  const double u = floor(fmod(fmod(x + 32768, 65536) + 65536, 65536) / 512);
  const double v = floor(fmod(fmod(z + 32768, 65536) + 65536, 65536) / 512);
  return (int)((224 - v) * 144 + u - 56);
}

enum { MAP_FIRST = 114, MAP_END = 258 };
static void draw_map(const ClassicData *data, const Scene *scene, uint8_t *px) {
  const uint8_t *map = data->maps[scene->theatre].px;
  const Body *s = &scene->eye;
  const int from = picture_map_offset(s->x, s->z);
  const bool away = outside_zone(s->x, s->z);
  const double column = floor((s->x + 32768) / 512) - 32;
  for (int y = 0; y < 52; y++) {
    for (int x = 0; x < 64; x++) {
      // Only rows 114..257 of the picture are map, and 128 columns with 8 of letters on either
      // side; beyond them, and all over outside the war zone, the screen is black.
      const int at = from + y * 144 + x, row = at / 144;
      set_pixel(px, 224 + x, 146 + y, !away && column + x >= -8 && column + x < 136 && at >= 0 && row >= MAP_FIRST && row < MAP_END ? map[at] : 0);
    }
  }
  if (scene->page[2] == 2) return;
  for (int r = 0; r < 13; r++) for (int i = 0; i < COMPASS[r][1]; i++) set_pixel(px, 256 + COMPASS[r][2 + i], 171 + COMPASS[r][0], 15);
  const double h = s->heading * JS_PI / 180;
  for (int d = 8; d <= 23; d++) set_pixel(px, (int)js_round(256 + d * js_sin(h)), (int)js_round(171 - d * js_cos(h)), 15);
}

// BAC8: a shift of 9 on the 20 range, of a product already halved (the sines go to 32766).
int picture_contacts(const Scene *scene, const Contact *contacts, int count, int range, uint8_t *px) {
  const int unit = range == 10 ? 512 : range == 5 ? 256 : range == 2 ? 128 : 1024;
  int shown = 0;
  const Body *s = &scene->eye;
  const double h = s->heading * JS_PI / 180, sn = js_sin(h), cs = js_cos(h);
  for (int i = 0; i < count; i++) {
    const Contact *a = &contacts[i];
    // Not wrapped across the map.
    const double dx = (int16_t)(uint16_t)(int64_t)js_round(a->x / 65536.0) - s->x, dz = (int16_t)(uint16_t)(int64_t)js_round(a->z / 65536.0) - s->z;
    const double right = floor((dx * cs - dz * sn) / unit), down = floor(-(dx * sn + dz * cs) / unit);
    if (right * right + down * down >= 400) continue;
    set_pixel(px, 64 + (int)right, 173 + (int)down, -(double)a->y / 65536 < s->altitude ? 13 : 15);
    shown++;
  }
  return shown;
}

// The warning receiver, the round scope at the top right (AB11-AB30, BAFC): aircraft white, enemy
// missiles red, 512 units a pixel. It only listens, so it works in stealth too.
static bool receiver_dot(const Scene *scene, const Mover *m, int colour, uint8_t *px) {
  enum { REACH = 0x1400 };
  const Body *s = &scene->eye;
  const double h = s->heading * JS_PI / 180, sn = js_sin(h), cs = js_cos(h);
  const double dx = m->x / 65536.0 - s->x, dz = m->z / 65536.0 - s->z;
  if (fabs(dx) > REACH || fabs(dz) > REACH) return false;
  const int right = (int)floor((dx * cs - dz * sn) / 512), down = (int)floor(-(dx * sn + dz * cs) / 512);
  if (right * right + down * down >= 121) return false;
  set_pixel(px, 239 + right, 127 + down, colour);
  return true;
}
static bool draw_receiver(const Scene *scene, uint8_t *px) {
  const CombatState *fight = scene->combat ? scene->combat->s : NULL;
  bool any = false;
  for (int i = 0; fight && i < fight->aircraft_count; i++) if (!fight->aircraft[i].gone) any |= receiver_dot(scene, &fight->aircraft[i].m, 15, px);
  for (int i = 0; fight && i < fight->incoming_count; i++) any |= receiver_dot(scene, &fight->incoming[i].m, RED, px);
  return any;
}

// ---- the other pages of the small screens (X.EXE: B7C6, B9B7; B539, B5F8; B787, BA14) -----------

// Rows of the sheet of screen pictures: eight of 52 rows.
enum { SHEET_APPROACH = 52, SHEET_SYSTEMS = 104, SHEET_ATTITUDE = 156, SHEET_NOISE = 260 };

static void line(uint8_t *px, int x0, int y0, int x1, int y1, int colour) {
  const int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
  for (int i = 0; i <= n; i++) set_pixel(px, x0 + (n ? (x1 - x0) * i / n : 0), y0 + (n ? (y1 - y0) * i / n : 0), colour);
}

// The target from the player: to the right, ahead and above, in pose units.
static bool target_offset(const Scene *scene, double *right, double *ahead, double *up) {
  const CombatView *combat = scene->combat;
  if (!combat || !combat->target.set) return false;
  const Body *s = &scene->eye;
  const double h = s->heading * JS_PI / 180, sn = js_sin(h), cs = js_cos(h);
  const double dx = combat->target.x - s->x, dz = combat->target.z - s->z;
  *right = dx * cs - dz * sn;
  *ahead = dx * sn + dz * cs;
  *up = -combat->target.y - s->altitude;
  return true;
}

// Left display, page 1 (B95A): a beam round the plane, once in 512 ticks, under the contacts.
static void draw_beam(int clock, uint8_t *px) {
  const double turn = ((clock >> 3) & 63) * JS_PI / 32;
  line(px, 64, 172, 64 + (int)floor(22 * js_sin(turn)), 172 - (int)floor(22 * js_cos(turn)), GREEN);
}

// Left display, page 3: a sector 45 degrees each way with a sweeping line and the contacts in it.
static bool draw_approach(const Scene *scene, int clock, uint8_t *px) {
  const CombatView *combat = scene->combat;
  const double sweep = (((clock >> 3) & 31) * 360.0 / 128 - 45) * JS_PI / 180;
  line(px, 63, 190, 63 + (int)js_round(35 * js_sin(sweep)), 190 - (int)js_round(35 * js_cos(sweep)), GREEN);
  if (!combat || outside_zone(scene->eye.x, scene->eye.z)) return false;
  bool any = false;
  const Body *s = &scene->eye;
  const double h = s->heading * JS_PI / 180, sn = js_sin(h), cs = js_cos(h);
  for (int i = 0; i < combat->contact_count; i++) {
    const Contact *a = &combat->contacts[i];
    const double dx = (int16_t)(uint16_t)(int64_t)js_round(a->x / 65536.0) - s->x, dz = (int16_t)(uint16_t)(int64_t)js_round(a->z / 65536.0) - s->z;
    const double right = dx * cs - dz * sn, ahead = dx * sn + dz * cs;
    if (ahead <= 0 || fabs(right) >= ahead) continue;
    const int x = 63 + (int)floor(right * 3 / 4096), y = 191 - (int)floor(ahead * 3 / 4096);
    if (y >= 146) { set_pixel(px, x, y, 15); any = true; }
  }
  return any;
}

// Left display, page 2: the horizon's roll, the target's direction and a scanning line.
static bool draw_attitude(const Scene *scene, int clock, uint8_t *px) {
  const double roll = scene->eye.bank * JS_PI / 180;
  const int x = (int)js_round(15 * js_cos(roll)), y = (int)js_round(15 * js_sin(roll));
  line(px, 64 - x, 172 + y, 64 + x, 172 - y, GREEN);
  double right, ahead, up;
  bool any = false;
  if (target_offset(scene, &right, &ahead, &up) && ahead > 32) {
    const int tx = (int)(32 * right / ahead), ty = (int)(-32 * up / ahead); // the scale is ours
    if (tx * tx + ty * ty < 256) { set_pixel(px, 64 + tx, 172 + ty, 15); any = true; }
  }
  int wave = (int8_t)(uint8_t)(clock >> 1) >> 2;
  if (wave < 0) wave = -wave;
  line(px, 40 + wave * 3 / 2, 148, 40 + wave * 3 / 2, 195, GREEN);
  return any;
}

// Middle display, page 2: fuel, engine, speed and height in figures.
static void draw_systems(const ClassicData *data, const Scene *scene, uint8_t *px) {
  draw_blit(px, data->screens, 128, 146, 0, SHEET_SYSTEMS, 52);
  const int values[4] = { scene->fuel_left < 0 ? 0 : scene->fuel_left, (int)js_round(scene->throttle * 100),
    (int)js_round(scene->speed), picture_altitude_feet(scene->eye.altitude) };
  for (int i = 0; i < 4; i++) {
    char text[16];
    snprintf(text, sizeof text, "%05d", values[i]);
    draw_text(px, &data->font, text, 152, 164 + 7 * i, RED);
  }
}

// Middle display, page 3: what the camera sees, with the original's cross (B70C-B725).
static void draw_camera(const ClassicData *data, const Scene *scene, uint8_t *px) {
  Scene look;
  const CameraState state = camera_scene(scene, &look);
  if (state == CAMERA_LOST) {
    draw_text(px, &data->font, "TRACKING", 144, 164, GREEN);
    draw_text(px, &data->font, "LOST", 152, 172, GREEN);
    return;
  }
  if (state == CAMERA_NOISE) {
    int64_t seed = static_seed(scene->combat->clock);
    draw_static(px, 128, &seed);
    return;
  }
  if (scene->camera_apart) for (int row = 0; row < 52; row++) memset(px + (146 + row) * SCREEN_W + 128, 255, 64);
  else {
    static uint8_t window[SCREEN_PIXELS];
    picture_world(data, &look, WINDOW_ROWS, window);
    for (int row = 0; row < 52; row++) memcpy(px + (146 + row) * SCREEN_W + 128, window + (WINDOW_ROWS / 2 - 26 + row) * SCREEN_W + 128, 64);
  }
  if (scene->target_camera) return;
  line(px, 145, 172, 175, 172, 0);
  line(px, 160, 157, 160, 187, 0);
}

// Right display, page 2: the artificial horizon, a ball in a ring. Ring marks as seen in the
// original, offsets from its centre: the upper and left ones, mirrored down and right.
static void draw_ball(const Scene *scene, uint8_t *px) {
  static const int TOP_MARKS[][3] = { { 0, -21, 1 }, { 0, -20, 2 }, { -2, -19, 2 }, { 0, -19, 7 }, { 2, -19, 2 },
    { -4, -18, 2 }, { -2, -18, 7 }, { 0, -18, 12 }, { 2, -18, 7 }, { 4, -18, 2 },
    { -6, -17, 1 }, { -4, -17, 2 }, { -2, -17, 7 }, { 0, -17, 15 }, { 2, -17, 7 }, { 4, -17, 2 }, { 6, -17, 1 },
    { -6, -16, 1 }, { 0, -16, 12 }, { 6, -16, 1 } };
  static const int SIDE_MARKS[][3] = { { -20, -3, 1 }, { -19, -3, 2 }, { -18, -3, 7 }, { -17, -3, 7 }, { -15, -3, 7 },
    { -21, 0, 1 }, { -20, 0, 2 }, { -19, 0, 7 }, { -18, 0, 12 }, { -17, 0, 15 }, { -16, 0, 12 } };
  for (int y = 146; y < 198; y++) memset(px + y * SCREEN_W + 224, 0, 64);
  for (size_t i = 0; i < sizeof TOP_MARKS / sizeof *TOP_MARKS; i++) for (int side = -1; side <= 1; side += 2) {
    set_pixel(px, 256 + TOP_MARKS[i][0], 173 + side * TOP_MARKS[i][1], TOP_MARKS[i][2]);
  }
  for (size_t i = 0; i < sizeof SIDE_MARKS / sizeof *SIDE_MARKS; i++) for (int side = -1; side <= 1; side += 2) {
    for (int low = -1; low <= 1; low += 2) set_pixel(px, 256 + side * SIDE_MARKS[i][0], 173 + low * SIDE_MARKS[i][1], SIDE_MARKS[i][2]);
  }
  const double roll = scene->eye.bank * JS_PI / 180, sn = js_sin(roll), cs = js_cos(roll);
  const double pitch = scene->eye.pitch * 0.4; // pixels a degree: ours
  for (int y = -16; y <= 16; y++) for (int x = -16; x <= 16; x++) {
    const int square = x * x + y * y;
    if (square > 248) continue;
    int colour = square > 210 ? 15 : square > 182 ? 1 : 0;
    if (!colour) {
      const double u = x * cs - y * sn, v = x * sn + y * cs - pitch; // along and below the horizon
      const long a = lround(u), b = lround(v);
      const bool rung = (labs(b) == 4 && labs(a) <= 3) || (labs(b) == 8 && labs(a) <= 4) || (a == 0 && labs(b) <= 11);
      colour = b == 0 || rung ? 1 : v < 0 ? 13 : 11;
    }
    set_pixel(px, 256 + x, 173 + y, colour);
  }
}

void picture_panel(const ClassicData *data, const Scene *scene, uint8_t *px) {
  const Font *font = &data->font;
  draw_blit(px, data->cockpit, 0, TOP, -1, 0, data->cockpit.h);
  const double fill[2] = { scene->throttle, scene->fuel };
  for (int n = 0; n < 2; n++) {
    const Gauge *g = &GAUGES[n];
    for (int i = 0; i < picture_segments(fill[n]); i++) for (int r = 0; r < 4; r++) {
      set_pixel(px, 67 + 2 * i, g->y + r, i < g->split[0] ? g->rows[r].low : i < g->split[1] ? g->rows[r].mid : g->rows[r].high);
    }
  }
  const CombatView *combat = scene->combat;
  const bool away = outside_zone(scene->eye.x, scene->eye.z);
  const char *message = away ? data->text.outside : combat && combat->message && !(combat->message_yields && scene->message) ? combat->message : scene->message;
  bool threat = !away && (combat ? draw_receiver(scene, px) : scene->threat);
  // Centred in the message window, as the original places its messages.
  if (message && message[0]) draw_text(px, font, message, 158 - 2 * (int)strlen(message), 135, GREEN);
  // Left display: radar (rows 206.. of the screen pictures, with its range), attitude, approach.
  const int clock = combat ? combat->clock : scene->clock;
  char text[16];
  if (combat && combat->stealth) { // own radar off: every page is noise
    draw_blit(px, data->screens, 32, 146, -1, SHEET_NOISE + 52 * (clock / 8 % 3), 52);
  } else if (scene->page[0] == 1) {
    draw_blit(px, data->screens, 32, 146, 0, SHEET_ATTITUDE, 52);
    threat |= draw_attitude(scene, clock, px);
  } else if (scene->page[0] == 2) {
    draw_blit(px, data->screens, 32, 146, 0, SHEET_APPROACH, 52);
    threat |= draw_approach(scene, clock, px);
  } else {
    draw_blit(px, data->screens, 32, 144, 0, 206, 54);
    draw_beam(clock, px);
    if (combat && !away) threat |= picture_contacts(scene, combat->contacts, combat->contact_count, combat->range, px) > 0;
    snprintf(text, sizeof text, "%d", combat ? combat->range : 20);
    draw_text(px, font, text, 36, 191, RED);
  }
  draw_lamps(data, scene, threat, px);
  // Middle display: weapons, systems report, target view.
  if (scene->page[1] == 1) draw_systems(data, scene, px);
  else if (scene->page[1] == 2) draw_camera(data, scene, px);
  else {
    draw_blit(px, data->screens, 128, 146, 0, 0, 54);
    draw_text(px, font, combat ? data->names.panel[combat->weapon] : "CANNON", 128, 147, RED);
    for (int i = 0; i < 7; i++) draw_text(px, font, "0", STATIONS[i][0], STATIONS[i][1], RED);
    snprintf(text, sizeof text, "%05d", combat ? combat->cannon : 1760);
    draw_text(px, font, text, 152, 178, RED);
    snprintf(text, sizeof text, "%d", combat ? combat->chaff : 9);
    draw_text(px, font, text, 152, 190, RED);
    snprintf(text, sizeof text, "%d", combat ? combat->flare : 9);
    draw_text(px, font, text, 168, 190, RED);
  }
  // Right display: the map with its compass, the artificial horizon, the map alone.
  if (scene->page[2] == 1) draw_ball(scene, px);
  else draw_map(data, scene, px);
  if (combat && combat->broken) draw_broken(px, combat->broken, combat->clock);
  // Ejection armed: the three displays go black, with EJECT blinking on each.
  if (scene->eject_armed) {
    static const int left[3] = { 32, 128, 224 };
    const bool lit = (clock & 32) != 0; // B4D3
    for (int i = 0; i < 3; i++) {
      for (int row = 146; row < 198; row++) memset(px + row * 320 + left[i], 0, 64);
      if (lit) draw_blit(px, data->eject, left[i], 168, 0, 0, data->eject.h);
    }
  }
}
