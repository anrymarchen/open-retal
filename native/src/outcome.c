// The screen the original shows when a flight ends: outcome, score and kills, placed as seen
// after a crash in the quick mission (port of src/classic/outcome.js). Letters are our 3x5 HUD
// font at double width; its frame, pilot name and reference are left out.
#include <stdio.h>
#include <string.h>

#include "picture.h"

enum { RED = 10, GREEN = 5 };

static void write_wide(uint8_t *px, const Font *font, const char *text, int x, int y, int colour) {
  for (int n = 0; text[n]; n++) {
    const unsigned char ch = (unsigned char)text[n];
    if (ch >= 128 || !font->has[ch]) continue;
    for (int dy = 0; dy < FONT_ROWS; dy++) for (int dx = 0; dx < 6; dx++) {
      if (font->rows[ch][dy] & (4 >> (dx >> 1))) set_pixel(px, x + 7 * n + dx, y + dy, colour);
    }
  }
}

void picture_outcome(const ClassicData *data, Outcome outcome, int score, int kills, uint8_t pixels[SCREEN_PIXELS]) {
  memset(pixels, 0, SCREEN_PIXELS);
  // Our own words for the endings whose original line is not read; the crash line is the game's.
  const char *how = outcome == OUTCOME_DAMAGED ? "YOUR PLANE WAS DAMAGED" : outcome == OUTCOME_OBJECT ? "YOU FLEW INTO AN OBJECT"
    : outcome == OUTCOME_NUKED ? "THE CRUISE MISSILE GOT THROUGH" : outcome == OUTCOME_EJECTED ? data->text.ejected : data->text.crashed;
  char number[16];
  write_wide(pixels, &data->font, data->text.outcome, 16, 23, RED);
  write_wide(pixels, &data->font, how, 16, 32, GREEN);
  write_wide(pixels, &data->font, data->text.score, 16, 86, RED);
  snprintf(number, sizeof number, "%d", score);
  write_wide(pixels, &data->font, number, 72, 86, GREEN);
  write_wide(pixels, &data->font, data->text.kills, 22, 95, RED);
  snprintf(number, sizeof number, "%d", kills);
  write_wide(pixels, &data->font, number, 72, 95, GREEN);
}
