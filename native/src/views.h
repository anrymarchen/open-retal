// The original's views (F1-F9, PgUp/PgDn), from X.EXE v2: keys 9ECD, views A81D and A894-A9E8,
// zoom A098.
#ifndef ORT_VIEWS_H
#define ORT_VIEWS_H

#include "picture.h"

// The first five look out of the plane; the rest are cameras outside it. FULL is the front
// without the cockpit (F5, not in the manual).
typedef enum { VIEW_FRONT, VIEW_REAR, VIEW_LEFT, VIEW_RIGHT, VIEW_FULL, VIEW_BEHIND, VIEW_NORTH, VIEW_SOUTH,
  VIEW_SATELLITE, VIEW_COUNT } ViewKind;

typedef struct {
  ViewKind kind;
  int distance, height; // units: how far the camera stands off (F6-F8), how high the satellite (F9)
} Views;

extern const Views VIEWS_START;

static inline bool view_outside(ViewKind kind) { return kind >= VIEW_BEHIND; }
// PgUp (-1) and PgDn (+1) move the outside camera in or out.
void views_zoom(Views *views, int step);
// Turns a scene seen from the cockpit, looking ahead, into the chosen view.
void views_apply(const Views *views, Scene *scene);

#endif
