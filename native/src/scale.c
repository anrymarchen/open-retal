#include "scale.h"

static int at_least_one(int n) { return n < 1 ? 1 : n; }

Placement place_picture(int window_w, int window_h) {
  int sy = window_h / PICTURE_H;
  int sx = (sy * 10 + 6) / 12; // sy / 1.2, rounded
  while (sy >= 4 && sx * PICTURE_W > window_w) { // a narrow window
    sy--;
    sx = (sy * 10 + 6) / 12;
  }
  if (sy < 4) {
    const int across = window_w / PICTURE_W, down = window_h / PICTURE_H;
    sx = sy = at_least_one(across < down ? across : down);
  }
  const int w = sx * PICTURE_W, h = sy * PICTURE_H;
  return (Placement){ (window_w - w) / 2, (window_h - h) / 2, w, h, sx, sy };
}
