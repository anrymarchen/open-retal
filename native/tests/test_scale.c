#include "check.h"
#include "scale.h"

static void check(int w, int h, int sx, int sy) {
  const Placement p = place_picture(w, h);
  CHECK_INT(p.sx, sx);
  CHECK_INT(p.sy, sy);
  CHECK_INT(p.w, sx * 320);
  CHECK_INT(p.h, sy * 200);
  CHECK_INT(p.x, (w - p.w) / 2);
  CHECK_INT(p.y, (h - p.h) / 2);
}

int main(void) {
  check(1920, 1080, 4, 5);  // Full HD
  check(2560, 1440, 6, 7);  // 1440p
  check(3840, 2160, 8, 10); // 4K
  check(1280, 1000, 4, 5);  // the window on Full HD
  check(1280, 800, 3, 4);   // not 4x4, a fifth too wide
  check(1000, 1080, 3, 4);  // too narrow for 4x5
  check(960, 799, 3, 3);
  check(320, 200, 1, 1);
  check(200, 100, 1, 1);    // smaller than the picture: cut off, never shrunk
  scale_fill(true); // full screen: no bars above and below
  const Placement p = place_picture(1920, 1080), tall = place_picture(1080, 1920);
  CHECK_INT(p.x, 240); CHECK_INT(p.y, 0); CHECK_INT(p.w, 1440); CHECK_INT(p.h, 1080);
  CHECK_INT(tall.x, 0); CHECK_INT(tall.w, 1080); CHECK_INT(tall.h, 810);
  return failures != 0;
}
