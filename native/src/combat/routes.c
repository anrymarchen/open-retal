// The routes of a mission's vehicles, as X.EXE holds them (port of src/combat/routes.js,
// docs/missions.md): a short script of speeds and places to go to, measured from where the
// vehicle starts, over and over.
#include <math.h>
#include <string.h>

#include "../jsmath.h"
#include "combat.h"

enum { TABLE = 0x4ee7, BY_MISSION = 0x4704, LISTS = 0x46c6, TRAIN_MISSION = 46, CHOICES = 6 };

static int at8(Bytes img, size_t at) { return at < img.size ? img.data[at] : 0; }
static int at16(Bytes img, size_t at) { return at8(img, at) | (at8(img, at + 1) << 8); }

static int read_route(Bytes img, size_t at, RouteOp *ops) {
  int n = 0;
  size_t p = at;
  while (n < ROUTE_OPS) {
    const int op = p < img.size ? img.data[p] : -1;
    const int a = s16(at16(img, p + 1)), b = s16(at16(img, p + 3));
    if (op == 0x02) { ops[n++] = (RouteOp){ .is_speed = true, .speed = (int8_t)at8(img, p + 1) }; p += 2; }
    else if (op == 0x04) { ops[n++] = (RouteOp){ .to = { a, b } }; p += 5; }
    else if (op == 0x06) { ops[n++] = (RouteOp){ .to = { a, b }, .has_height = true, .height = s16(at16(img, p + 5)) }; p += 7; }
    else if (op == 0x08) { ops[n++] = (RouteOp){ .is_place = true, .to = { a, b } }; p += 5; } // a place on the map
    else if (op == 0x0a) { ops[n++] = (RouteOp){ .step = STEP_RUN, .speed = (int8_t)at8(img, p + 1), .ticks = 4 * at8(img, p + 2) }; p += 3; }
    else if (op == 0x0c) { ops[n++] = (RouteOp){ .step = STEP_TURN, .turn = a }; p += 3; }
    else if (op == 0x0e) { ops[n++] = (RouteOp){ .step = STEP_REPEAT, .times = at8(img, p + 1) }; p += 2; }
    else if (op == 0x10) { ops[n++] = (RouteOp){ .step = STEP_NEXT }; p += 1; }
    else if (op == 0x14 || op == 0x16) { ops[n++] = (RouteOp){ .step = STEP_FIGHT, .against = op == 0x14 ? TANK : TANK_TOO }; p += 1; }
    else if (op == 0x18) { ops[n++] = (RouteOp){ .step = STEP_STRIKE }; p += 1; } // 4849: ending 0Ch
    else if (op == 0x12) p += 1; // all of them begin again together: left out
    else if (op == 0x00) { ops[n++] = (RouteOp){ .to = { 0, 0 } }; break; } // home, then from the top
    else break;
  }
  return n;
}

static void add_route(Bytes img, size_t at, int code, bool chosen, Routes *out) {
  if (out->count == ROUTES_PER_MISSION) return;
  Route *r = &out->routes[out->count];
  r->code = code;
  r->chosen = chosen;
  r->count = read_route(img, at, r->ops);
  for (int i = 0; i < r->count; i++) if (r->ops[i].step == STEP_GO && !r->ops[i].is_speed) { out->count++; return; }
}

void routes_of(Bytes img, int mission, Routes *out) {
  out->count = 0;
  size_t k = retal_at(img, LISTS) + (size_t)at8(img, retal_at(img, BY_MISSION) + (size_t)mission);
  const size_t types = retal_at(img, TABLE);
  const int train = (int)retal_at(img, 0x4d78), train_else = (int)retal_at(img, 0x4d6e);
  for (int n = 0; n < 32; k++, n++) {
    const size_t entry = types + 2 * (size_t)(at8(img, k) & 0x7f);
    const int code = at16(img, entry), init = at16(img, entry + 4);
    // The unit type's set-up starts by loading the address of its route, or, for the tanks of a
    // battle, of a table of six to choose from (4EC5).
    const int how = at8(img, (size_t)init);
    int at = how == 0xb8 ? at16(img, (size_t)init + 1) : 0;
    if (at == train && mission != TRAIN_MISSION) at = train_else; // the same test as the program's
    bool known = false;
    for (int i = 0; i < out->count; i++) known = known || out->routes[i].code == code;
    if (at && !known) add_route(img, (size_t)at, code, false, out);
    if (how == 0xbf && !known) {
      const size_t table = (size_t)at16(img, (size_t)init + 1);
      for (int i = 0; i < CHOICES; i++) add_route(img, (size_t)at16(img, table + 2 * (size_t)i), code, true, out);
    }
    if (at8(img, k) & 0x80) break;
  }
}

Vehicle vehicle_start(double x, double z) { return (Vehicle){ .x = x, .z = z, .from = { x, z } }; }

static void look(Vehicle *v, double degrees) {
  v->heading = degrees - 360 * floor(degrees / 360);
  v->face = (int)js_round(v->heading * FACES / 360) % FACES;
}
// Places are on the game's 16-bit map: the short way there.
static double short_way(double v) { return v - 65536 * js_round(v / 65536); }

// One frame of `dt` hundredths of a second. A speed of 8 is one unit a hundredth. At a speed below
// 0 it goes backwards, as the program does.
int vehicle_advance(Vehicle *v, const RouteOp *ops, int count, int dt) {
  for (int turns = 0; turns <= count; turns++) {
    const RouteOp *op = &ops[v->op];
    const int next = (v->op + 1) % count;
    if (op->step == STEP_GO && op->is_speed) { v->speed = op->speed; v->op = next; continue; }
    if (op->step == STEP_TURN) { look(v, v->heading + op->turn * 360.0 / 2048); v->op = next; continue; }
    if (op->step == STEP_REPEAT) { v->times = op->times; v->loop = next; v->op = next; continue; }
    if (op->step == STEP_NEXT) { v->op = --v->times > 0 ? v->loop : next; continue; }
    if (op->step == STEP_FIGHT) { v->op = next; return op->against; }
    if (op->step == STEP_STRIKE) { v->op = next; return STRUCK; }
    if (op->step == STEP_RUN) {
      if (!v->left) v->left = op->ticks > 0 ? op->ticks : 1;
      const int part = v->left < dt ? v->left : dt;
      if (op->speed != STAND) {
        v->x += js_sin(v->heading * JS_PI / 180) * op->speed * part / 8;
        v->z += js_cos(v->heading * JS_PI / 180) * op->speed * part / 8;
      }
      v->left -= part;
      if (!v->left) v->op = next;
      break;
    }
    const double dx = short_way(op->is_place ? op->to[0] - v->x : v->from[0] + op->to[0] - v->x);
    const double dz = short_way(op->is_place ? op->to[1] - v->z : v->from[1] + op->to[1] - v->z);
    const double dy = (op->has_height ? op->height : v->from_y) - v->y;
    const double far = js_hypot2(dx, dz), step = fabs((double)v->speed) * dt / 8;
    if (far >= 1) look(v, atan2(dx, dz) * 180 / JS_PI + (v->speed < 0 ? 180 : 0));
    if (far <= step) {
      v->x += dx;
      v->z += dz;
      v->y += dy;
      v->op = next;
      if (far == 0) continue;
    } else {
      v->x += dx * step / far;
      v->z += dz * step / far;
      v->y += dy * step / far;
    }
    break;
  }
  return 0;
}
