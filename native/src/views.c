#include "views.h"

#include <math.h>

#include "jsmath.h"

const Views VIEWS_START = { VIEW_FRONT, 180, 0x700 };

// The original's steps and limits; the upper one is not reached.
void views_zoom(Views *views, int step) {
  if (!view_outside(views->kind)) return;
  const bool high = views->kind == VIEW_SATELLITE;
  int *value = high ? &views->height : &views->distance;
  const int next = *value + step * (high ? 160 : 20);
  if (next >= (high ? 600 : 140) && next < (high ? 6000 : 1000)) *value = next;
}

static double turned(double heading, double by) { return fmod(heading + by + 360, 360); }

void views_apply(const Views *views, Scene *s) {
  const Body p = s->eye;
  Body e = p;
  // Out of the sides the original swaps pitch and bank, which is exact only for small angles.
  switch (views->kind) {
  case VIEW_REAR: e.heading = turned(p.heading, 180); e.pitch = -p.pitch; e.bank = -p.bank; break;
  case VIEW_LEFT: e.heading = turned(p.heading, -90); e.pitch = p.bank; e.bank = -p.pitch; break;
  case VIEW_RIGHT: e.heading = turned(p.heading, 90); e.pitch = -p.bank; e.bank = p.pitch; break;
  case VIEW_BEHIND: case VIEW_NORTH: case VIEW_SOUTH: {
    e.heading = views->kind == VIEW_BEHIND ? p.heading : views->kind == VIEW_NORTH ? 0 : 180;
    const double h = e.heading * JS_PI / 180;
    e.x = p.x - views->distance * js_sin(h);
    e.z = p.z - views->distance * js_cos(h);
    e.altitude = p.altitude + 16;
    e.pitch = e.bank = 0;
    break;
  }
  case VIEW_SATELLITE: e.altitude = p.altitude + views->height; e.pitch = -90; e.bank = 0; break;
  default: break;
  }
  if (view_outside(views->kind)) {
    s->external = true;
    s->plane = p;
  } else {
    s->bare = views->kind != VIEW_FRONT;
    s->side = views->kind == VIEW_LEFT ? 1 : views->kind == VIEW_RIGHT ? 2 : 0;
    s->full = views->kind == VIEW_FULL;
  }
  s->eye = e;
}
