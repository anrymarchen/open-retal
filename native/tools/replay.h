// Flies again, in C, a fight of native/tools/fight.js: the script's first line is the area, the
// mission group, whether stores are counted and the nine stores; then one line a step (left right
// up down ticks keys, and where the plane is put or "-"), or "restart".
#ifndef ORT_REPLAY_H
#define ORT_REPLAY_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "combat/combat.h"
#include "files.h"

// Large: keep it static.
typedef struct {
  FlightTables flight_tables;
  CombatTables tables;
  Mission mission;
  Combat combat;
  CombatState state;
  CombatView view;
  FlightState flight;
  int theatre;
  FILE *in;
} Replay;

static void replay_close(Replay *r) {
  if (r->in && r->in != stdin) fclose(r->in);
  r->in = NULL;
  combat_free(&r->combat);
  mission_close(&r->mission);
}

// Takes the tables from the game and starts the script's fight.
static bool replay_open(Replay *r, const Game *game, const ClassicData *data, FILE *in) {
  char line[256];
  int group, counted, stores[9];
  replay_close(r);
  r->in = in;
  if (!in || !fgets(line, sizeof line, in)) return false;
  if (sscanf(line, "%d %d %d %d %d %d %d %d %d %d %d %d", &r->theatre, &group, &counted, &stores[0], &stores[1], &stores[2], &stores[3],
        &stores[4], &stores[5], &stores[6], &stores[7], &stores[8]) != 12) return false;
  flight_load_tables(&r->flight_tables, game->exe);
  combat_load_tables(&r->tables, game->exe);
  const Bytes img = { game->exe.data + 512, game->exe.size - 512 };
  mission_open(&r->mission, data, r->theatre, group, &img, NULL);
  combat_arm(&r->combat, &r->state, &r->tables, &r->mission, counted, stores);
  r->flight = flight_start(&r->flight_tables, false, r->theatre, -1);
  return true;
}

// The next step; false at the end of the script or at a line that is not one.
static bool replay_step(Replay *r) {
  char line[256];
  for (;;) {
    if (!fgets(line, sizeof line, r->in)) return false;
    if (strncmp(line, "restart", 7)) break;
    r->flight = flight_start(&r->flight_tables, false, r->theatre, -1);
    r->state.crashed = false;
  }
  int left, right, up, down, ticks, bits, used = 0;
  if (sscanf(line, "%d %d %d %d %d %d %n", &left, &right, &up, &down, &ticks, &bits, &used) != 6) return false;
  int x, x_ext, z, z_ext, alt, heading;
  if (sscanf(line + used, "%d %d %d %d %d %d", &x, &x_ext, &z, &z_ext, &alt, &heading) == 6) {
    r->flight = flight_start(&r->flight_tables, false, r->theatre, -1);
    r->flight.x = x; r->flight.xExt = x_ext; r->flight.z = z; r->flight.zExt = z_ext; r->flight.alt = alt; r->flight.heading = heading;
  }
  const FlightControls controls = { .left = left, .right = right, .up = up, .down = down };
  r->flight = flight_advance(&r->flight_tables, &r->flight, &controls, ticks, 0);
  if (!r->flight.ending) {
    const CombatControls weapons = { bits & 1, bits & 2, bits & 4, bits & 8, bits & 16, bits & 32 };
    combat_advance(&r->combat, &r->state, &r->flight, &weapons, ticks);
    combat_hurt(&r->state, &r->flight, ticks);
  }
  combat_view(&r->combat, &r->state, &r->view);
  return true;
}
#endif
