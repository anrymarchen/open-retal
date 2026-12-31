// A theatre with one of its mission groups in it (port of src/classic/mission.js): the group's
// ground units join the scenery, so that they are drawn, locked, hit and scored like it. The
// group 0 is the quick mission, which has none and keeps its aircraft. A group's aircraft (type
// code 52h) are not ground units: they fly, from where the group places them, and its other
// aircraft are taken away.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../jsmath.h"
#include "combat.h"

enum { FLIES = 0x52, FLIES_TOO = 0x53 };
enum { RECORD = 0x33, DRIVEN_RECORD = 0x5c }; // bytes of a unit in the original (465C-4683)

static void *keep(Mission *m, size_t bytes) {
  void *p = m->own_count < (int)(sizeof m->own / sizeof *m->own) ? calloc(1, bytes ? bytes : 1) : NULL;
  if (!p) ort_fail("out of memory");
  m->own[m->own_count++] = p;
  return p;
}

// What a unit's shape, facing north as the game has it, looks like turned to one of FACES ways.
static void turned(int face, const double in[3], double out[3]) {
  static const double quarter[5] = { 0, 1, 0, -1, 0 };
  const int whole = face * 4 / FACES;
  const bool square = whole * FACES == face * 4; // north, east, south and west exactly
  const double s = square ? quarter[whole] : js_sin(face * 2 * JS_PI / FACES), c = square ? quarter[whole + 1] : js_cos(face * 2 * JS_PI / FACES);
  out[0] = in[0] * c + in[2] * s;
  out[1] = in[1];
  out[2] = in[2] * c - in[0] * s;
}

// The route of the nth unit of this type. Where the original draws one of several at random, they
// take them by turns, the same on every flight.
static const Route *route_of(const Routes *r, int code, int nth) {
  const Route *found[ROUTES_PER_MISSION];
  int n = 0;
  for (int i = 0; r && i < r->count; i++) if (r->routes[i].code == code) found[n++] = &r->routes[i];
  return n ? found[nth % n] : NULL;
}

void mission_open_routes(Mission *m, const ClassicData *data, int theatre, int group, const Routes *routes, const int battle[2]) {
  memset(m, 0, sizeof *m);
  m->data = *data;
  m->theatre = theatre;
  m->units_from = -1;
  m->aircraft = true; // the quick mission's
  const Placement3 *place = &data->world.theatres[theatre];
  if (!group || group > place->mission_count) return;
  if (routes) m->routes = *routes;
  const Group units = place->missions[group - 1];
  const int first = data->scenery.count, fixed = place->scenery.count, types = data->units.count;
  int levels = 0;
  for (int i = 0; i < types; i++) levels += OBJECT_LEVELS;

  Object *scenery = keep(m, (size_t)(first + FACES * types) * sizeof *scenery);
  memcpy(scenery, data->scenery.items, (size_t)first * sizeof *scenery);
  memcpy(scenery + first, data->units.items, (size_t)types * sizeof *scenery);
  int shapes = first + types;
  MeshModel *models = keep(m, (size_t)(data->model_count + (FACES - 1) * levels) * sizeof *models);
  if (data->model_count) memcpy(models, data->models, (size_t)data->model_count * sizeof *models);
  int model_count = data->model_count;
  Placed *records = keep(m, (size_t)(fixed + units.count) * sizeof *records);
  if (fixed) memcpy(records, place->scenery.records, (size_t)fixed * sizeof *records);
  int (*faces)[FACES] = keep(m, (size_t)(types ? types : 1) * sizeof *faces); // of each unit type, once made
  int *met = keep(m, (size_t)(types ? types : 1) * sizeof *met); // how many of each there were so far

  int count = fixed, taken = 0;
  m->aircraft = false;
  m->placed = true;
  for (int k = 0; k < units.count; k++) {
    const Placed *u = &units.records[k];
    const Object *unit = u->type < types ? &data->units.items[u->type] : NULL;
    if (unit && (unit->code == FLIES || unit->code == FLIES_TOO)) {
      m->aircraft = true;
      if (m->plane_count < MAX_PLANES) {
        for (int i = 0; i < 3; i++) m->planes[m->plane_count][i] = u->pos[i];
        m->bombers[m->plane_count] = unit->code == FLIES_TOO;
        m->before[m->plane_count] = taken;
        m->plane_count++;
      }
      continue;
    }
    records[count] = (Placed){ (uint16_t)(first + u->type), { u->pos[0], u->pos[1], u->pos[2] } };
    // Vehicles with a route drive it, each with a copy of its shape for every way it can face.
    const Route *route = unit ? route_of(&m->routes, unit->code, met[u->type]++) : NULL;
    taken += route ? DRIVEN_RECORD : RECORD;
    if (route && route->chosen && battle) { // 4EC8: their places are from the battle's, set at EE25
      records[count].pos[0] = (int16_t)s16(u->pos[0] + battle[0]);
      records[count].pos[2] = (int16_t)s16(u->pos[2] + battle[1]);
    }
    const RouteOp *lead = NULL;
    for (int i = 0; route && i < route->count && !lead; i++) if (route->ops[i].step == STEP_GO && !route->ops[i].is_speed) lead = &route->ops[i];
    if (lead && m->moving_count < MAX_UNITS) {
      const int type = u->type;
      if (!faces[type][0]) {
        int corners = 0;
        for (int i = 0; data->model_count && i < OBJECT_LEVELS; i++) if (unit->levels[i].model >= 0) corners += data->models[unit->levels[i].model].nv;
        double (*verts)[3] = keep(m, (size_t)(corners ? corners : 1) * (FACES - 1) * sizeof *verts);
        for (int face = 0; face < FACES; face++) {
          if (!face || !data->model_count) { faces[type][face] = first + type; continue; }
          Object o = *unit;
          // The box it is hit in does not turn with it but by quarters.
          if ((face * 4 + FACES / 2) / FACES % 2) { o.size[0] = unit->size[2]; o.size[2] = unit->size[0]; }
          for (int i = 0; i < OBJECT_LEVELS; i++) {
            if (o.levels[i].model < 0) continue;
            MeshModel copy = data->models[o.levels[i].model];
            for (int v = 0; v < copy.nv; v++) turned(face, copy.verts[v], verts[v]);
            copy.verts = (const double (*)[3])verts;
            verts += copy.nv;
            models[model_count] = copy;
            o.levels[i].model = model_count++;
          }
          scenery[shapes] = o;
          faces[type][face] = shapes++;
        }
      }
      Moving *moving = &m->moving[m->moving_count++];
      *moving = (Moving){ count, route, data->model_count > 0, { 0 } };
      memcpy(moving->faces, faces[type], sizeof moving->faces);
      int to[2] = { lead->to[0], lead->to[1] };
      if (lead->is_place) { to[0] = s16(lead->to[0] - u->pos[0] - 32768); to[1] = s16(lead->to[1] - u->pos[2] - 32768); }
      const double way = atan2(to[0], to[1]) / (2 * JS_PI);
      records[count].type = (uint16_t)faces[type][(int)js_round((way < 0 ? way + 1 : way) * FACES) % FACES];
    }
    count++;
  }
  m->units_from = fixed;
  m->data.scenery = (Objects){ scenery, shapes };
  m->data.models = models;
  m->data.model_count = m->data.model_cap = model_count;
  m->data.world.theatres[theatre].scenery = (Group){ records, count };
}

void mission_open(Mission *m, const ClassicData *data, int theatre, int group, const Bytes *img, const int battle[2]) {
  static Routes routes;
  routes.count = 0;
  if (img && group) {
    // A theatre's first mission number is the first of its war stages (docs/missions.md); its
    // group 0 is that mission's.
    const size_t at = retal_at(*img, 0x9501) + (size_t)theatre;
    ort_need(img->size, at, 1, "war stages");
    const size_t from = at + 1 + img->data[at];
    ort_need(img->size, from, 1, "war stages");
    routes_of(*img, img->data[from] + group - 1, &routes);
  }
  mission_open_routes(m, data, theatre, group, &routes, battle);
}

void mission_close(Mission *m) {
  for (int i = 0; i < m->own_count; i++) free(m->own[i]);
  memset(m, 0, sizeof *m);
}

int mission_groups(const ClassicData *data, int theatre) { return data->world.theatres[theatre].mission_count; }
