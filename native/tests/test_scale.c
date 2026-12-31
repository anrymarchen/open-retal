#include "check.h"
#include "pace.h"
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
  // The driver is late once and early the next time, as measured: the game moves on evenly all the same.
  const double refresh = 1000.0 / 60;
  Pace pace = { 0 };
  double moved = 0, passed = 0, least = 99, most = 0;
  for (int k = 0; k < 600; k++) {
    const double ms = k == 300 ? 28.04 : k == 301 ? 5.78 : refresh + (k % 3 - 1) * 0.4, step = pace_step(&pace, ms, refresh);
    moved += step, passed += ms;
    if (step < least) least = step;
    if (step > most) most = step;
  }
  CHECK_INT(least > refresh * 0.95 && most < refresh * 1.05, 1);
  CHECK_INT(moved > passed - refresh && moved < passed + refresh, 1);
  // Late once and early twice after it.
  const double late[4] = { 32.5, 8, 9.9, refresh };
  for (int k = 0; k < 4; k++) { const double step = pace_step(&pace, late[k], refresh); CHECK_INT(step > refresh * 0.95 && step < refresh * 1.05, 1); }
  // A picture the screen missed is made up for unseen, a longer wait mostly at once.
  moved = pace_step(&pace, 2 * refresh, refresh);
  CHECK_INT(moved < refresh * 1.05, 1);
  for (int k = 0; k < 200; k++) moved += pace_step(&pace, refresh, refresh);
  CHECK_INT(moved > 201.9 * refresh && moved < 202.1 * refresh, 1);
  CHECK_INT((int)(pace_step(&pace, 5 * refresh, refresh) / refresh + 0.5), 4);
  // Without vertical sync, on half the refreshes, or with an unknown screen: the time as it is, on the whole.
  for (int way = 0; way < 3; way++) {
    pace = (Pace){ 0 }, moved = passed = 0;
    const double each = way == 0 ? 2.5 : way == 1 ? 2 * refresh : 21;
    for (int k = 0; k < 2000; k++) moved += pace_step(&pace, each, way == 2 ? 0 : refresh), passed += each;
    CHECK_INT(moved > passed - 2 * refresh && moved < passed + 2 * refresh, 1);
  }
  return failures != 0;
}
