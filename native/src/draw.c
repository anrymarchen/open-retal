// Small drawing helpers on a 320x200 array of palette indexes (port of src/classic/draw.js).
#include "picture.h"

void draw_text(uint8_t *px, const Font *font, const char *text, int x, int y, int colour) {
  for (int n = 0; text[n]; n++) {
    const unsigned c = (unsigned char)text[n];
    if (c >= 128 || !font->has[c]) continue;
    for (int dy = 0; dy < FONT_ROWS; dy++) {
      for (int dx = 0; dx < 3; dx++) if (font->rows[c][dy] & (4 >> dx)) set_pixel(px, x + 4 * n + dx, y + dy, colour);
    }
  }
}

void draw_blit(uint8_t *px, Sprite sprite, int x, int y, int clear, int first, int count) {
  for (int r = 0; r < count && first + r < sprite.h; r++) {
    for (int c = 0; c < sprite.w; c++) {
      const int v = sprite.px[(first + r) * sprite.w + c];
      if (v != clear) set_pixel(px, x + c, y + r, v);
    }
  }
}
