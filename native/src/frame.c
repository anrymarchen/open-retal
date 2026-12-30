// One picture (port of src/classic/frame.js), and the view after ejecting (eject.js): the world
// seen level over the whole screen, the pilot under the parachute, the altitude and EJECTING along
// the top. The canopy and the words are the player's; the lines are drawn here.
#include <stdio.h>
#include <string.h>

#include "jsmath.h"
#include "picture.h"

enum { CLEAR_IN_SPRITE = 3, BLACK = 0, CORD = 2, CANOPY_X = 120, CANOPY_Y = 9, PILOT_X = 144, PILOT_Y = 97 };
// The cords, as in the original: ten, from the canopy's rim to the pilot's two hands.
static const int CORDS[10][2] = { { 1, 0 }, { 13, 0 }, { 23, 0 }, { 27, 0 }, { 36, 0 }, { 45, 1 }, { 48, 1 }, { 56, 1 }, { 60, 1 }, { 76, 1 } };
static const int HANDS[2][2] = { { 152, 100 }, { 164, 98 } };

// The lowest painted row of a column, so that a cord starts on the canopy.
static int rim(Sprite s, int x) {
  int y = s.h - 1;
  while (y > 0 && s.px[y * s.w + x] == CLEAR_IN_SPRITE) y--;
  return y;
}

void picture_eject(const ClassicData *data, const Scene *scene, uint8_t *px) {
  for (int c = 0; c < 10; c++) {
    const int x = CORDS[c][0], hand = CORDS[c][1];
    const int x0 = CANOPY_X + x, y0 = CANOPY_Y + rim(data->canopy, x) - 1, x1 = HANDS[hand][0], n = HANDS[hand][1] - y0; // tucked under the rim
    for (int i = 0; i <= n; i++) set_pixel(px, (int)js_round(x0 + ((double)(x1 - x0) * i) / n), y0 + i, CORD);
  }
  draw_blit(px, data->canopy, CANOPY_X, CANOPY_Y, CLEAR_IN_SPRITE, 0, data->canopy.h);
  draw_blit(px, data->pilot, PILOT_X, PILOT_Y, CLEAR_IN_SPRITE, 0, data->pilot.h);
  char text[128];
  snprintf(text, sizeof text, "%s %d", data->text.altitude, picture_altitude_feet(scene->eye.altitude));
  draw_text(px, &data->font, text, 8, 1, BLACK);
  draw_text(px, &data->font, data->text.ejecting, 272, 1, BLACK);
}

void picture_question(const Font *font, const char *question, int dark, int light, uint8_t *px) {
  static const char keys[] = "Y: YES     N: NO";
  const int longest = (int)(strlen(question) > strlen(keys) ? strlen(question) : strlen(keys)), w = 4 * longest + 17, h = 31, x = (SCREEN_W - w) / 2, y = 84;
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) set_pixel(px, x + i, y + j, !i || !j || i == w - 1 || j == h - 1 ? light : dark);
  draw_text(px, font, question, (SCREEN_W - 4 * (int)strlen(question)) / 2, y + 8, light);
  draw_text(px, font, keys, (SCREEN_W - 4 * (int)strlen(keys)) / 2, y + 19, light);
}

// One line on a dark strip at the top, and a question.
void picture_hint(const ClassicData *data, const Scene *scene, uint8_t *px) {
  if (scene->question) picture_question(&data->font, scene->question, BLACK, 15, px);
  if (!scene->hint) return;
  const int w = 4 * (int)strlen(scene->hint) + 5, x = (SCREEN_W - w) / 2;
  for (int j = 0; j < 9; j++) for (int i = 0; i < w; i++) set_pixel(px, x + i, j, BLACK);
  draw_text(px, &data->font, scene->hint, x + 3, 2, 15);
}

int picture_rows(const Scene *scene) {
  if (scene->ejected || scene->external) return SCREEN_H;
  if (scene->full) return SCREEN_H;
  if (scene->bare) return scene->side ? 2 * 88 : 2 * 68; // the views' middle rows, A810h
  return WINDOW_ROWS;
}

void picture_side(const ClassicData *data, const Scene *scene, uint8_t *px) {
  if (scene->full) return;
  const Sprite below = data->sides[scene->side];
  draw_blit(px, below, 0, SCREEN_H - below.h, -1, 0, below.h);
  if (scene->side) return;
  static const int AT[3][2] = { { 88, 2 }, { 64, 35 }, { 40, 66 } }; // AA4D
  for (int i = 0; i < 3; i++) draw_blit(px, data->arch[i], AT[i][0], AT[i][1], CLEAR_IN_SPRITE, 0, data->arch[i].h);
}

static void render(const ClassicData *data, const Scene *scene, uint8_t *pixels) {
  memset(pixels, 0, SCREEN_PIXELS);
  picture_world(data, scene, picture_rows(scene), pixels);
  if (scene->external) return;
  if (scene->bare) { picture_side(data, scene, pixels); return; }
  if (scene->ejected) { picture_eject(data, scene, pixels); return; }
  picture_hud(data, scene, pixels);
  picture_panel(data, scene, pixels);
}

void picture_render(const ClassicData *data, const Scene *scene, uint8_t pixels[SCREEN_PIXELS]) {
  render(data, scene, pixels);
  picture_hint(data, scene, pixels);
}
