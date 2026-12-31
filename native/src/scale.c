#include "scale.h"

static int at_least_one(int n) { return n < 1 ? 1 : n; }

static bool fill;
void scale_fill(bool on) { fill = on; }

Placement place_picture(int window_w, int window_h) {
  if (fill && window_w >= PICTURE_W && window_h >= PICTURE_H) {
    const int h = window_h * 4 <= window_w * 3 ? window_h : window_w * 3 / 4, w = h * 4 / 3;
    return (Placement){ (window_w - w) / 2, (window_h - h) / 2, w, h, w / PICTURE_W, h / PICTURE_H };
  }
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
