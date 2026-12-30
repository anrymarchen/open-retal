// The picture's small rules, with the values src/classic's tests check. The pictures themselves
// are compared pixel for pixel by native/tools/frames.js.
#include <string.h>

#include "check.h"
#include "picture.h"
#include "views.h"

int main(void) {
  CHECK_INT(picture_altitude_feet(3000), 11920);
  CHECK_INT(picture_segments(0), 0);
  CHECK_INT(picture_segments(0.55), 5);
  CHECK_INT(picture_segments(1), 10);
  CHECK_INT(picture_segments(2), 10);
  CHECK_INT(picture_map_offset(0, -2533), 165 * 144 + 8);
  char name[3];
  picture_sector_name(0, -2533, name);
  CHECK_INT(strcmp(name, "4E"), 0);
  picture_sector_name(18528, -28000, name);
  CHECK_INT(strcmp(name, "1G"), 0);
  // Outside the war zone, and the way back (values read off the original).
  CHECK_INT(outside_zone(-32768, 32767), 0);
  CHECK_INT(outside_zone(32768, 0), 1);
  CHECK_INT(outside_zone(0, -32769), 1);
  CHECK_INT(picture_bearing_back(-20000, -33536), 30);
  CHECK_INT(picture_bearing_back(-18820, -33536), 29);
  CHECK_INT(picture_bearing_back(-33536, -15000), 66);
  CHECK_INT(picture_bearing_back(0, 40000), 180);
  CHECK_INT(picture_bearing_back(40000, 0), 270);
  // An aircraft 5120 units north on the 20 range is 5 pixels above the radar's centre.
  static uint8_t px[SCREEN_PIXELS];
  const Scene scene = { .eye = { .x = 1000, .z = 2000, .altitude = 500 } };
  const Contact aircraft = { 1000 * 65536, -900 * 65536, 7120 * 65536 };
  picture_contacts(&scene, &aircraft, 1, 20, px);
  CHECK_INT(px[168 * 320 + 64], 15);
  int drawn = 0;
  for (int i = 0; i < SCREEN_PIXELS; i++) drawn += px[i] != 0;
  CHECK_INT(drawn, 1);

  // The views: nose up 10, right wing down 20, heading east.
  const Scene ahead = { .eye = { 100, 200, 3000, 90, 10, 20 } };
  Views views = VIEWS_START;
  Scene s = ahead;
  views_apply(&views, &s);
  CHECK_INT(s.bare || s.external, 0);
  views.kind = VIEW_LEFT;
  s = ahead;
  views_apply(&views, &s);
  CHECK_INT(s.bare, 1);
  CHECK_INT(picture_rows(&s), s.side ? 176 : 136);
  views.kind = VIEW_FULL;
  s = ahead;
  views_apply(&views, &s);
  CHECK_INT(s.bare && s.full, 1);
  CHECK_INT(picture_rows(&s), 200);
  views.kind = VIEW_LEFT;
  s = ahead;
  views_apply(&views, &s);
  CHECK_INT((int)s.eye.heading, 0);
  CHECK_INT((int)s.eye.pitch, 20);  // the left wing is up
  CHECK_INT((int)s.eye.bank, -10);
  views.kind = VIEW_NORTH;
  s = ahead;
  views_apply(&views, &s);
  CHECK_INT(s.external, 1);
  CHECK_INT((int)s.eye.z, 20);      // 180 south of the plane
  CHECK_INT((int)s.eye.altitude, 3016);
  CHECK_INT((int)s.plane.pitch, 10);
  views_zoom(&views, -1);
  CHECK_INT(views.distance, 160);
  for (int i = 0; i < 100; i++) views_zoom(&views, -1);
  CHECK_INT(views.distance, 140);
  for (int i = 0; i < 100; i++) views_zoom(&views, 1);
  CHECK_INT(views.distance, 980);
  return failures != 0;
}
