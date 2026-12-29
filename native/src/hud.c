// Head-up display, positions measured on the original (port of src/classic/hud.js).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "combat/combat.h"
#include "jsmath.h"
#include "visible.h"

enum { WHITE = 15, SIGHT_X = 160, SIGHT_Y = 52 };
static const double ROWS_PER_DEGREE = 5.6;

// Half width of the sight circle's pixels for each row above or below centre.
typedef struct { int n, dx[3]; } RingRow;
static const RingRow RING[9] = { { 1, { 8 } }, { 1, { 8 } }, { 1, { 8 } }, { 1, { 7 } }, { 1, { 7 } }, { 1, { 6 } }, { 1, { 5 } }, { 2, { 3, 4 } }, { 3, { 0, 1, 2 } } };

int picture_altitude_feet(double units) {
  const double feet = (js_round(units) - 20) * 4;
  return feet > 0 ? (int)feet : 0;
}

// Columns A..H run east, rows 1..8 north, 8192 units each; game position 0 is the west and south
// edge of column E and row 5.
static int sector(double v) { return (int)fmod(fmod(floor(v / 8192) + 4, 8) + 8, 8); }
void picture_sector_name(double x, double z, char out[3]) {
  out[0] = (char)('1' + sector(z));
  out[1] = "ABCDEFGH"[sector(x)];
  out[2] = 0;
}

static void pad(char *out, size_t size, double v, int width) {
  const double r = js_round(v);
  snprintf(out, size, "%0*.0f", width, r > 0 ? r : 0.0);
}

// The ring of the air weapons: columns from the centre, both sides, by rows above or below it.
typedef struct { int n, dx[5]; } BigRow;
static const BigRow BIG_RING[19] = { { 1, { 18 } }, { 1, { 18 } }, { 1, { 18 } }, { 1, { 18 } }, { 1, { 18 } }, { 1, { 17 } }, { 1, { 17 } }, { 1, { 17 } },
  { 1, { 16 } }, { 1, { 16 } }, { 1, { 15 } }, { 1, { 14 } }, { 1, { 14 } }, { 1, { 13 } }, { 2, { 11, 12 } }, { 1, { 10 } }, { 2, { 8, 9 } },
  { 3, { 5, 6, 7 } }, { 5, { 0, 1, 2, 3, 4 } } };
// The W at its middle, measured on the owner's picture of the original: from the row above the
// centre down, columns both sides.
static const struct { int n, dx[14]; } W_MARK[4] = { { 14, { 0, 6, 7, 8, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20 } }, { 2, { 1, 5 } }, { 2, { 2, 4 } }, { 1, { 3 } } };
// Target marker, measured from the left and top of its 12 pixel square: the points of the ring
// round it when a launch is ready, for one quarter.
static const int READY[6][2] = { { 5, -2 }, { 4, -1 }, { 2, 1 }, { 1, 2 }, { -1, 4 }, { -2, 5 } };

static void mark(uint8_t *px, int dx, int dy) { set_pixel(px, SIGHT_X + dx, SIGHT_Y + dy, WHITE); }

// Sight of the selected weapon: the cannon's ring, a ring with a W for the air, or a cross.
static void sight(uint8_t *px, SightKind kind) {
  if (kind == SIGHT_CROSS) {
    for (int d = -20; d <= 20; d++) mark(px, d, 0);
    for (int d = -20; d <= 19; d++) mark(px, 0, d);
    return;
  }
  if (kind == SIGHT_AIR) {
    for (int dy = -18; dy <= 18; dy++) {
      const BigRow *row = &BIG_RING[dy < 0 ? -dy : dy];
      for (int i = 0; i < row->n; i++) { mark(px, row->dx[i], dy); mark(px, -row->dx[i], dy); }
    }
    for (int row = 0; row < 4; row++) for (int i = 0; i < W_MARK[row].n; i++) {
      mark(px, W_MARK[row].dx[i], row - 1);
      mark(px, -W_MARK[row].dx[i], row - 1);
    }
    return;
  }
  for (int dy = -8; dy <= 8; dy++) {
    const RingRow *row = &RING[dy < 0 ? -dy : dy];
    for (int i = 0; i < row->n; i++) {
      set_pixel(px, SIGHT_X + row->dx[i], SIGHT_Y + dy, WHITE);
      set_pixel(px, SIGHT_X - row->dx[i], SIGHT_Y + dy, WHITE);
    }
  }
  for (int d = 9; d <= 11; d++) {
    set_pixel(px, SIGHT_X, SIGHT_Y - d, WHITE);
    set_pixel(px, SIGHT_X, SIGHT_Y + d, WHITE);
    set_pixel(px, SIGHT_X - d, SIGHT_Y, WHITE);
    set_pixel(px, SIGHT_X + d, SIGHT_Y, WHITE);
  }
}

// Marker of the locked target, and the flashing cross when it is very near.
static void marker(uint8_t *px, const Scene *scene) {
  const CombatView *combat = scene->combat;
  if (!combat->target.set) return;
  const Body *s = &scene->eye;
  double m[3][3];
  view_basis(s, m);
  const double d[3] = { combat->target.x - s->x, -combat->target.y - s->altitude, combat->target.z - s->z };
  const double x = m[0][0] * d[0] + m[0][1] * d[1] + m[0][2] * d[2], y = m[1][0] * d[0] + m[1][1] * d[1] + m[1][2] * d[2],
    z = m[2][0] * d[0] + m[2][1] * d[1] + m[2][2] * d[2];
  if (z < 64) return;
  if (combat->near && (combat->clock / 25) % 2) {
    for (int i = 0; i <= 96; i++) {
      const int row = 16 + (int)js_round(i * 75 / 96.0);
      set_pixel(px, 112 + i, row, WHITE);
      set_pixel(px, 208 - i, row, WHITE);
    }
  }
  const double sx = floor(160 + x * 256 / z), sy = floor(WINDOW_ROWS / 2.0 - y * 256 / z);
  if (sx < 120 || sx >= 194 || sy < -6 || sy >= 110) return;
#define PUT(a, b) set_pixel(px, (int)sx - 5 + (a), (int)sy - 6 + (b), WHITE)
  for (int i = 0; i < 12; i++) { PUT(i, 0); PUT(i, 11); PUT(0, i); PUT(11, i); }
  if (combat->ready && (combat->clock / 50) % 2) {
    for (int k = 0; k < 6; k++) {
      const int a = READY[k][0], b = READY[k][1];
      PUT(a, b); PUT(11 - a, b); PUT(a, 11 - b); PUT(11 - a, 11 - b);
    }
  }
#undef PUT
}

static bool inside(double x, double y) { return x > 90 && x < 230 && y > 19 && y < 98; }

static void ladder(uint8_t *px, const Font *font, const Scene *scene) {
  const double b = -scene->eye.bank * JS_PI / 180, c = js_cos(b), s = js_sin(b);
  for (int level = -90; level <= 90; level += 10) {
    const double dy = -(level - scene->eye.pitch) * ROWS_PER_DEGREE;
    if (fabs(dy) > 45) continue;
    const double off = js_round(dy);
    for (int half = -56; half <= 56; half++) {
      const double dx = half / 2.0;
      const double x = js_round(SIGHT_X + dx * c - off * s), y = js_round(SIGHT_Y + dx * s + off * c);
      if (inside(x, y)) set_pixel(px, (int)x, (int)y, WHITE);
    }
    const double x = js_round(SIGHT_X + -28 * c - off * s), y = js_round(SIGHT_Y + -28 * s + off * c);
    if (inside(x, y + 4)) {
      char text[8];
      pad(text, sizeof text, abs(level) / 10, 2);
      draw_text(px, font, text, (int)x, (int)y + 4, WHITE);
    }
  }
}

// The way back to the war zone: the bearing of the middle of the map, in the game's 1024 steps.
int picture_bearing_back(double x, double z) {
  const double step = ceil(atan2(-x, -z) / (2 * JS_PI) * 1024);
  return (int)floor(fmod(step + 1024, 1024) * 360 / 1024);
}

// The HUD's glass is part of the cockpit: two straight runs on each edge, corners and bottom bar.
static void hud_frame(const ClassicData *data, uint8_t *px) {
  for (int x = 96; x < 224; x++) { set_pixel(px, x, 6, 12); set_pixel(px, x, 7, 0); }
  for (int y = 16; y < 104; y++) {
    set_pixel(px, 87, y, 12); set_pixel(px, 88, y, 0); set_pixel(px, 231, y, 0); set_pixel(px, 232, y, 12);
  }
  draw_blit(px, data->corner_left, 88, 7, 3, 0, data->corner_left.h);
  draw_blit(px, data->corner_right, 224, 7, 3, 0, data->corner_right.h);
  draw_blit(px, data->hud_bar, 88, 104, 3, 0, data->hud_bar.h);
}

// A number in a box of one pixel lines.
static void box(uint8_t *px, const Font *font, const char *text, int x, int y) {
  const int w = 4 * (int)strlen(text) + 7;
  for (int i = 0; i < w; i++) { set_pixel(px, x + i, y, WHITE); set_pixel(px, x + i, y + 8, WHITE); }
  for (int i = 1; i < 8; i++) { set_pixel(px, x, y + i, WHITE); set_pixel(px, x + w - 1, y + i, WHITE); }
  draw_text(px, font, text, x + 4, y + 2, WHITE);
}

// The way back, flashing, from outside the war zone.
static void vector(const ClassicData *data, const Scene *scene, uint8_t *px) {
  const int clock = scene->combat ? scene->combat->clock : scene->clock;
  if ((clock / 32) % 2) return;
  char text[16];
  draw_text(px, &data->font, data->text.vector, 112, 23, WHITE);
  pad(text, sizeof text, picture_bearing_back(scene->eye.x, scene->eye.z), 4);
  draw_text(px, &data->font, text, 140, 23, WHITE);
  draw_text(px, &data->font, data->text.for_zone, 160, 23, WHITE);
}

void picture_hud(const ClassicData *data, const Scene *scene, uint8_t *px) {
  const CombatView *combat = scene->combat;
  const Font *font = &data->font;
  const Body *s = &scene->eye;
  char text[64];
  hud_frame(data, px);
  if (scene->advice) draw_text(px, font, scene->advice, scene->advice == data->text.end ? 92 : 112, 23, WHITE); // 963B, 9649
  if (scene->hud_off) return;
  if (combat && combat->hud_dead) {
    if (outside_zone(s->x, s->z)) vector(data, scene, px); // still shown in the original
    return;
  }
  ladder(px, font, scene);
  sight(px, combat ? combat->sight : SIGHT_GUN);
  if (combat) marker(px, scene);
  pad(text, sizeof text, fmod(fmod(s->heading, 360) + 360, 360), 4);
  box(px, font, text, 148, 10);
  pad(text, sizeof text, scene->speed, 5);
  box(px, font, text, 92, 47);
  pad(text, sizeof text, picture_altitude_feet(s->altitude), 5);
  box(px, font, text, 200, 47);
  snprintf(text, sizeof text, "G %c%.1f", scene->g < 0 ? '-' : '+', fabs(scene->g));
  draw_text(px, font, text, 92, 82, WHITE);
  if (combat) snprintf(text, sizeof text, "%s %s", combat->count, data->names.hud[combat->weapon]);
  else snprintf(text, sizeof text, "1760 CANNON");
  draw_text(px, font, text, 92, 88, WHITE);
  if (outside_zone(s->x, s->z)) {
    vector(data, scene, px);
  } else {
    char name[3];
    picture_sector_name(s->x, s->z, name);
    snprintf(text, sizeof text, "SECTOR %s", name);
    draw_text(px, font, text, 144, 97, WHITE);
  }
  // Devices in use, in fixed places.
  const bool on[4] = { scene->gear && scene->gear != 7, scene->flaps && scene->flaps != 7, scene->brakes, scene->autopilot };
  static const char *const words[4] = { "GEAR", "FLAPS", "BRAKES", "AUTO" };
  for (int i = 0; i < 4; i++) if (on[i]) draw_text(px, font, words[i], 200, 82 + 6 * i, WHITE);
}
