// Every mission of the game, chosen in the menu and opened as the flight opens it: its own units are
// there, and so is all its goals ask for. Needs the player's game files; without them it passes and
// says so.
//   test_missions <project folder>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#define CHECK(ok) CHECK_INT(!!(ok), 1)
#include "combat/combat.h"
#include "files.h"
#include "flight_advanced.h"
#include "hint.h"
#include "menu/menu.h"
#include "picture.h"
#include "visible.h"

static Game game;
static Notes notes;
static ClassicData data;
static MenuData menu;
static Mission mission;

// How many units of a type code the opened mission has, and whether one stands at a place.
static int units_of(int code, int x, int z, bool *there) {
  const Group all = mission.data.world.theatres[mission.theatre].scenery;
  int n = 0;
  *there = false;
  for (int i = 0; i < all.count; i++) {
    const Placed *p = &all.records[i];
    if (mission.data.scenery.items[p->type].code != code) continue;
    n++;
    if (((p->pos[0] + 32768) & 0xffff) == x && ((p->pos[2] + 32768) & 0xffff) == z) *there = true; // as combat_tally has them
  }
  for (int i = 0; i < mission.plane_count; i++) if (code == (mission.bombers[i] ? 0x53 : 0x52)) n++;
  return n;
}

// The goals the opened units cannot meet.
static int unmet(const MissionText *text) {
  int bad = 0;
  for (int i = 0; i < text->goal_count; i++) {
    const Goal *g = &text->goals[i];
    bool there;
    const int n = units_of(g->code, g->x, g->z, &there);
    bad += g->kind == GOAL_AT ? !there : n < (g->kind == GOAL_COUNT ? g->count : 1);
  }
  return bad;
}

static CombatTables tables;
static Combat combat;
static CombatState state;
static CombatView view;
static Tally tally[MAX_OBJECTS];

static bool met(const MissionText *text) { return campaign_goals_met(text->goals, text->goal_count, tally, combat_tally(&combat, &state, tally, MAX_OBJECTS)); }

// What the original's radar never shows: the train, some vehicles and ships, and the launchers.
static bool hidden(int code) { return (code >= 0x5a && code <= 0x5f) || code == 0x45 || code == 0x46 || code == 0x55 || code == 0x64; }

// Mavericks from the side at the engine of the moving train, as a player shoots them, until it is a wreck.
static void train(int id) {
  const MissionText *text = &menu.missions[id];
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  int engine = -1;
  for (int i = mission.units_from; i < combat.object_count; i++) if (combat_object(&combat, &state, i).code == 0x5f) engine = i;
  CHECK(engine >= 0);
  if (engine < 0) return;
  const Thing first = combat_object(&combat, &state, engine);
  int shots = 0, moved = 0;
  for (int k = 0; k < 4000 && !met(text); k++) {
    const Thing o = combat_object(&combat, &state, engine);
    if (o.x != first.x || o.z != first.z) moved = 1;
    const int x = (o.x - 1500) & 0xffff;
    const FlightState from = { .theatre = mission.theatre, .x = x, .z = o.z, .xExt = x & 0x8000 ? 255 : 0, .zExt = o.z & 0x8000 ? 255 : 0,
      .alt = 300, .pitch = 65536 - 2058, .heading = 49152, .speed = 3200 };
    state.weapon = WEAPON_MAVERICK;
    state.stores[WEAPON_MAVERICK] = 2;
    const bool fire = k > 200 && k % 40 == 0 && state.target >= 0;
    shots += fire;
    combat_advance(&combat, &state, &from, &(CombatControls){ .fire = fire, .search = k % 40 == 20 }, 5);
    state.damage = 0;
  }
  combat_view(&combat, &state, &view);
  printf("mission %d: the train's engine %s after %d Mavericks\n", id, met(text) ? "destroyed" : "still there", shots);
  CHECK(moved && met(text) && combat_object(&combat, &state, engine).wreck);
}

static void destroy(int id);
static FlightTables flight;

// A player's reports, 2027-01-01. Test range 9 asks for a runway: MRASM breaks it, and no other weapon does.
static void runway(void) {
  const MissionText *text = &menu.missions[52];
  for (int w = WEAPON_MAVERICK; w <= WEAPON_CANNON; w++) {
    mission_open(&mission, &data, 0, 52 - menu.campaign.theatres[0].stages[0].from + 1, &game.img, NULL);
    combat_arm(&combat, &state, &tables, &mission, 0, NULL);
    int at = -1;
    for (int i = 0; i < combat.object_count; i++) {
      const Thing o = combat_object(&combat, &state, i);
      for (int k = 0; k < text->goal_count; k++) if (o.code == 0x2a && text->goals[k].kind == GOAL_AT && o.x == text->goals[k].x && o.z == text->goals[k].z) at = i;
    }
    CHECK(at >= 0);
    if (at < 0) return;
    const Thing o = combat_object(&combat, &state, at);
    int shots = 0;
    for (int k = 0; k < 2000 && !met(text); k++) {
      const int z = (o.z - 3000) & 0xffff;
      const FlightState from = { .theatre = 0, .x = o.x, .z = z, .xExt = o.x & 0x8000 ? 255 : 0, .zExt = z & 0x8000 ? 255 : 0, .alt = 300, .pitch = 65536 - 1040, .speed = 3200 };
      state.weapon = w;
      state.stores[w] = 9;
      const bool fire = k % 50 == 30;
      shots += fire;
      combat_advance(&combat, &state, &from, &(CombatControls){ .fire = fire, .search = k % 50 == 10 }, 5);
      state.damage = 0;
    }
    if (met(text)) printf("test range 9: weapon %d breaks the runway after %d shots\n", w, shots);
    CHECK(met(text) == (w == WEAPON_MRASM));
    combat_free(&combat);
    mission_close(&mission);
  }
}

// Any storage tanks of the theatre count, but the hint names only the enemy's: "Plunge", "Crossfire" and "Flame".
// The sectors are those the original asks for from its manual (307Ah: mission, sector).
static void own_tanks(void) {
  static const struct { int theatre, id; const char *sector; } ASKED[] = { { 1, 57, "2E" }, { 2, 79, "1F" }, { 3, 34, NULL } };
  for (size_t k = 0; k < sizeof ASKED / sizeof ASKED[0]; k++) {
    const int t = ASKED[k].theatre;
    const MissionText *text = &menu.missions[ASKED[k].id];
    mission_open(&mission, &data, t, ASKED[k].id - menu.campaign.theatres[t].stages[0].from + 1, &game.img, menu.battles[t][FRONT_START]);
    combat_arm(&combat, &state, &tables, &mission, 0, NULL);
    Bases bases = { .count = menu.base_count[t] };
    char home[3], hint[120];
    for (int r = 0; r < bases.count; r++) {
      bases.at[r].x = (int16_t)flight.runways[t][r].x;
      bases.at[r].z = (int16_t)flight.runways[t][r].z;
      bases.at[r].enemy = menu.campaign.enemy_bases[t] >> r & 1;
    }
    for (int r = 0; r < bases.count; r++) if (!bases.at[r].enemy) {
      picture_sector_name(bases.at[r].x, bases.at[r].z, home);
      CHECK(mission_hint(&combat, &state, text->goals, text->goal_count, &bases, bases.at[r].x, bases.at[r].z, hint, sizeof hint));
      printf("%s from %s: %s\n", text->name, home, hint);
      CHECK(!strstr(hint, home) && (!ASKED[k].sector || strstr(hint, ASKED[k].sector)));
    }
    combat_free(&combat);
    mission_close(&mission);
  }
}

// Every pilot can go through every war from its first day to its last, whatever rank he begins with.
static void wars(void) {
  for (int t = 0; t < THEATRE_COUNT; t++) for (int first = 0; first < RANKS; first++) {
    const Theatre_ *th = &menu.campaign.theatres[t];
    Progress p = { .service = SERVICE_START, .luck = LUCK_START };
    int rank = first, ids[OFFERED_MAX];
    for (int turns = 0; turns < 200 && p.stage[t] < th->stage_count - 1; turns++) {
      while (campaign_promotes(&menu.campaign, t, &p, rank)) rank++;
      if (campaign_may_go_on(&menu.campaign, t, &p, rank)) { campaign_go_on(&menu.campaign, t, &p, rank); continue; }
      const int n = campaign_offered(&menu.campaign, t, &p, rank, ids);
      for (int i = 0; i < n; i++) if (!campaign_done(&p, ids[i])) { p.done[p.done_count++] = ids[i]; break; }
    }
    while (campaign_promotes(&menu.campaign, t, &p, rank)) rank++;
    CHECK_INT(p.stage[t], th->stage_count - 1);
    CHECK(rank < RANKS && campaign_offered(&menu.campaign, t, &p, rank, ids) > 0);
    if (!first) printf("theatre %d: a pilot of the lowest rank ends as rank %d\n", t, rank);
  }
}

// A tank battle is where the war update says it is: wherever the front stands, the tanks of a mission
// that has its places from the battle are in the sector named (a few over its edge), and every mission
// can still be completed. Returns how many missions fight there.
static int battles(int t) {
  const Theatre_ *th = &menu.campaign.theatres[t];
  int with = 0;
  for (int day = 1; day < th->stage_count; day++) for (int id = th->stages[day].from; id < th->stages[day].to; id++) {
    int tanks = 0, away = 0;
    bool there = false;
    for (int f = 0; f < FRONTS; f++) {
      mission_open(&mission, &data, t, id - th->stages[0].from + 1, &game.img, menu.battles[t][f]);
      combat_arm(&combat, &state, &tables, &mission, 0, NULL);
      for (int i = mission.units_from; i < combat.object_count; i++) {
        const Thing o = combat_object(&combat, &state, i);
        if (o.code != 0x54 && o.code != 0x55) continue;
        char at[3];
        picture_sector_name(o.x, o.z, at); // as the HUD names the plane's
        tanks++;
        away += strcmp(at, menu.words.battle_sectors[t][f]) != 0;
      }
      for (int i = 0; i < mission.moving_count; i++) there |= mission.moving[i].route->chosen;
      combat_free(&combat);
      CHECK(!unmet(&menu.missions[id]));
      if (!f || f == FRONTS - 1) destroy(id);
      mission_close(&mission);
    }
    if (!there) continue;
    printf("mission %d: %d of %d tanks outside the battle's sector\n", id, away, tanks);
    with += tanks > 0;
    CHECK(away * 10 < tanks || !tanks);
  }
  return with;
}

// Destroys what the goals name: they are met, and none of it is left on the radar. Then every other unit:
// the radar is empty, and flying over the wrecks brings no warning and no missile.
static void destroy(int id) {
  const MissionText *text = &menu.missions[id];
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  combat_view(&combat, &state, &view);
  const int before = view.contact_count;
  CHECK(!met(text));
  int struck = 0;
  for (int all = 0; all < 2; all++) {
    for (int i = all ? mission.units_from : 0; i < combat.object_count; i++) {
      const Thing o = combat_object(&combat, &state, i);
      bool wanted = all;
      for (int g = 0; g < text->goal_count; g++) wanted |= text->goals[g].code == o.code;
      if (!wanted || o.gone || o.wreck) continue;
      combat_wreck(&combat, &state, i);
      struck += i >= mission.units_from && !hidden(o.code);
    }
    for (int j = 0; j < state.aircraft_count; j++) {
      bool wanted = all;
      for (int g = 0; g < text->goal_count; g++) wanted |= text->goals[g].code == (state.aircraft[j].bomber ? 0x53 : 0x52);
      if (wanted && !state.aircraft[j].gone) { state.aircraft[j].gone = true; struck++; }
    }
    combat_view(&combat, &state, &view);
    if (!met(text) || view.contact_count != before - struck) printf("mission %d: done %d, %d of %d contacts left after %d\n", id, met(text), view.contact_count, before, struck);
    CHECK(met(text) && view.contact_count == before - struck);
  }
  CHECK(view.contact_count == 0);
  for (int i = mission.units_from; i < combat.object_count; i++) {
    const Thing o = combat_object(&combat, &state, i);
    const FlightState over = { .theatre = mission.theatre, .x = o.x, .z = (o.z - 1500) & 0xffff, .xExt = o.x & 0x8000 ? 255 : 0, .zExt = (o.z - 1500) & 0x8000 ? 255 : 0, .alt = 1500, .speed = 3200 };
    for (int k = 0; k < 8; k++) {
      combat_advance(&combat, &state, &over, NULL, 25);
      CHECK(!state.threat && !state.incoming_count);
    }
  }
}

// The cruise missile strikes at the end of its route, and that ends the flight. True if the mission has one.
static bool strikes(void) {
  const FlightState parked = { .theatre = mission.theatre, .alt = 20000, .x = 2000, .z = 2000 };
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  bool there = false;
  for (int i = 0; i < mission.moving_count; i++) for (int k = 0; k < mission.moving[i].route->count; k++) there |= mission.moving[i].route->ops[k].step == STEP_STRIKE;
  int ticks = 0;
  FlightState flight = parked;
  for (; there && !flight.ending && ticks < 40000; ticks += 10) { combat_advance(&combat, &state, &parked, NULL, 10); state.crashed = false; combat_hurt(&state, &flight, 10); }
  if (there) CHECK(flight.ending && flight.reason == REASON_NUKED && ticks > 15000 && ticks < 25000);
  combat_free(&combat);
  return there;
}

// The plane on the runway from outside, nothing asked for: how high its shadow and its wheels are.
// The original's shadow is just under the wheels; an enhanced look has both on the ground.
static void stand(const ClassicData *data, const VisibleLook *look, double *shadow, double *wheels) {
  static Scene scene;
  scene.theatre = 2;
  scene.external = true;
  scene.gear_out = GEAR_STEPS;
  scene.plane = (Body){ .altitude = 20 };
  scene.eye = (Body){ .z = -180, .altitude = 36 };
  Visible v;
  visible_build(&v, data, &scene, look);
  *shadow = *wheels = INFINITY;
  const List *lists[] = { &v.mesh.shadows, &v.mesh.solid, &v.mesh.lines };
  for (int l = 0; l < 3; l++) for (size_t i = 0; i < lists[l]->n; i += 7) {
    const double *p = lists[l]->v + i;
    double *low = l ? wheels : shadow;
    if (fabs(p[0]) < 70 && fabs(p[2]) < 70) *low = fmin(*low, p[1]);
  }
  visible_free(&v);
}

// The enemy's planes flown by the advanced model: in every group, none ever inside another and none near the ground, though
// many a mission has them begin on it, or several on one spot; hit, each still comes down.
// Planes that break: how a plane shot down over (x, z) ends. Everything it leaves, once all has come to rest.
typedef struct { int scars, wet, lying, flying, wings, early; } Left;
static Left shot_down(double x, double z, bool breaks) {
  Left left = { 0 };
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  combat_crew(&combat, &flight, PILOTS_FITTING);
  combat.breaks = breaks;
  FlightState player = flight_start(&flight, false, mission.theatre, -1);
  player.alt = 3000;
  state.aircraft_count = 1;
  Aircraft *a = &state.aircraft[0];
  a->m.x = (int32_t)((uint32_t)(int)x << 16);
  a->m.z = (int32_t)((uint32_t)(int)z << 16);
  a->m.y = -(600 << 16);
  combat_advance(&combat, &state, &player, NULL, 2);
  if (breaks) { // until something comes off
    for (int i = 0; i < 40 && !a->lost; i++) CHECK(breakup_hit(&combat, &state, a, false, true) == BREAK_DOWN);
    CHECK(a->lost);
  }
  a->falling = true;
  int steps = 0;
  while (!a->gone && steps++ < 3000) combat_advance(&combat, &state, &player, NULL, 2);
  CHECK(a->gone && state.kills == 1);
  CHECK(steps < 1000); // down in 20 s, whatever it lost
  for (int k = 0; k < MAX_PIECES; k++) left.early += state.pieces[k].set;
  for (int i = 0; i < 1500; i++) combat_advance(&combat, &state, &player, NULL, 2);
  for (int k = 0; k < MAX_PIECES; k++) if (state.pieces[k].set) (*(state.pieces[k].still ? &left.lying : &left.flying))++;
  left.scars = a->scar.set;
  left.wet = a->scar.wet;
  left.wings = a->lost;
  combat.breaks = false;
  return left;
}
// How far a plane rolls in the first second and a half of its fall, + to the left.
static int rolls(int lost) {
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  combat_crew(&combat, &flight, PILOTS_FITTING);
  FlightState player = flight_start(&flight, false, mission.theatre, -1);
  Aircraft *a = &state.aircraft[0];
  a->m.y = -(3000 << 16);
  combat_advance(&combat, &state, &player, NULL, 2);
  a->flight.bank = a->flight.pitch = 0;
  a->falling = true;
  a->lost = lost;
  for (int i = 0; i < 75; i++) combat_advance(&combat, &state, &player, NULL, 2);
  return (int16_t)(uint16_t)a->flight.bank;
}
// The lock on a plane that falls, straight ahead: kept until it is down, and T lets go of it.
static void lock_kept(bool all_planes) {
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  combat_crew(&combat, all_planes ? &flight : NULL, PILOTS_FITTING);
  combat.breaks = true;
  FlightState player = flight_start(&flight, false, mission.theatre, -1);
  player.alt = 1500;
  player.heading = player.pitch = player.bank = 0;
  state.aircraft_count = 1;
  Aircraft *a = &state.aircraft[0];
  a->m.x = (int32_t)((uint32_t)player.x << 16); a->m.z = (int32_t)((uint32_t)(player.z + 1500) << 16); a->m.y = -(1500 << 16);
  state.weapon = 3;
  const int it = combat.object_count;
  combat_advance(&combat, &state, &player, NULL, 2);
  CHECK(state.target == it);
  a->falling = true;
  a->hp = 0;
  for (int i = 0; i < 5; i++) combat_advance(&combat, &state, &player, NULL, 2);
  CHECK(state.target == (all_planes ? it : -1)); // the original's lets go
  const CombatControls search = { .search = true };
  combat_advance(&combat, &state, &player, &search, 2);
  CHECK(state.target == -1);
  combat_advance(&combat, &state, &player, NULL, 2);
  CHECK(state.target == -1);
  state.target = it;
  a->gone = true;
  combat_advance(&combat, &state, &player, NULL, 2);
  CHECK(state.target == -1);
  combat.breaks = false;
}
// The player's own plane, left by its pilot, into the ground or the sea: pieces and a patch, and they come to rest.
static void own_crash(bool wet) {
  for (int plane = 0; plane < 2; plane++) {
    combat_arm(&combat, &state, &tables, &mission, 0, NULL);
    FlightState player = flight_start(&flight, false, mission.theatre, -1);
    player.plane = plane;
    player.x = 2000; player.z = 3000; player.alt = 20;
    breakup_player(&combat, &state, &player, (const double[3]){ 0, -200, 600 });
    int set = 0, still = 0;
    for (int k = 0; k < MAX_PIECES; k++) set += state.pieces[k].set;
    CHECK(state.scar.set && state.scar.wet == wet && state.scar.x == 2000 && set > 40);
    for (int i = 0; i < 1500; i++) combat_advance(&combat, &state, &player, NULL, 2);
    for (int k = set = 0; k < MAX_PIECES; k++) set += state.pieces[k].set, still += state.pieces[k].set && state.pieces[k].still;
    CHECK(wet ? !set : set > 40 && still == set);
  }
}
// A hit of the cannon: a few small bits, soon gone, and nothing lies on the ground after it.
static void chipped(void) {
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  combat_crew(&combat, &flight, PILOTS_FITTING);
  combat.breaks = true;
  FlightState player = flight_start(&flight, false, mission.theatre, -1);
  Aircraft *a = &state.aircraft[0];
  combat_advance(&combat, &state, &player, NULL, 2);
  int hits = 0, bits = 0;
  while (!a->lost && hits < 100) { // until something bigger comes off
    breakup_hit(&combat, &state, a, false, false);
    hits += !a->lost;
  }
  for (int k = 0; k < MAX_PIECES; k++) bits += state.pieces[k].set && state.pieces[k].chip;
  CHECK(bits >= 2 * hits && bits <= 3 * (hits + 1) && bits > 0);
  for (int i = 0; i < 101; i++) combat_advance(&combat, &state, &player, NULL, 2);
  for (int k = bits = 0; k < MAX_PIECES; k++) bits += state.pieces[k].set && state.pieces[k].chip;
  CHECK(!bits);
  combat.breaks = false;
}
static void breaking(void) {
  CHECK(data.breaks[0].parts > 30 && data.breaks[1].parts > 30 && data.scorch >= 0 && data.foam.nf > 0);
  mission_open(&mission, &data, 2, 0, &game.img, NULL);
  CHECK(rolls(LOST_LEFT) > 5000 && rolls(LOST_RIGHT) < -5000); // over the side of the wing that is gone
  lock_kept(true);
  lock_kept(false);
  own_crash(false);
  chipped();
  Left land = shot_down(3000, 3000, true);
  CHECK(land.scars && !land.wet && land.lying > 30 && !land.flying && land.wings); // it stays there
  Left off = shot_down(3000, 3000, false);
  CHECK(!off.scars && !off.early && !off.lying && !off.wings); // turned off: nothing
  // A missile blows one plane in ten up at once, then nearly half, then most.
  int blown[3] = { 0 }, tries[3] = { 0 };
  for (int n = 0; n < 1000; n++) {
    Aircraft a = state.aircraft[0];
    a.hits = a.lost = 0;
    for (int i = 0; i < 3; i++) {
      tries[i]++;
      if (breakup_hit(&combat, &state, &a, true, true) == BREAK_BLOWN) { blown[i]++; break; }
    }
  }
  CHECK(blown[0] > 60 && blown[0] < 140);
  CHECK(blown[1] > tries[1] * 0.38 && blown[1] < tries[1] * 0.52);
  CHECK(blown[2] > tries[2] * 0.73 && blown[2] < tries[2] * 0.87);
  mission_close(&mission);
  mission_open(&mission, &data, 1, 0, &game.img, NULL); // the sea
  own_crash(true);
  Left sea = shot_down(2000, 3000, true);
  CHECK(sea.scars && sea.wet && sea.early > 30 && !sea.lying && !sea.flying); // sunk
  mission_close(&mission);
}

static int flown_on(int seconds) {
  int planes = 0, inside = 0, low = 0;
  combat_arm(&combat, &state, &tables, &mission, 0, NULL);
  combat_crew(&combat, &flight, PILOTS_FITTING);
  FlightState f = flight_start(&flight, false, mission.theatre, -1);
  const FlightControls pulling = { .stick = true, .pitch = 0.2 };
  planes = state.aircraft_count;
  for (int i = 0; i < seconds * 50; i++) {
    f.fuel = 9000;
    if (i % 100 < 50 && f.alt < 6000 && !f.ending) f = flight_advance_advanced(&flight, &f, &pulling, 2, 0);
    combat_advance(&combat, &state, &f, NULL, 2);
    state.damage = 0;
    for (int j = 0; j < planes; j++) {
      const Mover *a = &state.aircraft[j].m;
      const int *size = combat.shapes[state.aircraft[j].bomber ? combat.bomber_shape : combat.air_shape]->size;
      low += -(a->y / 65536) < 100;
      for (int k = 0; k < j; k++) {
        const Mover *b = &state.aircraft[k].m;
        inside += abs((int16_t)((a->x >> 16) - (b->x >> 16))) < 2 * size[0] && abs((a->y >> 16) - (b->y >> 16)) < 2 * size[1]
          && abs((int16_t)((a->z >> 16) - (b->z >> 16))) < 2 * size[2];
      }
    }
  }
  CHECK_INT(inside, 0);
  CHECK_INT(low, 0);
  // The choice may change in flight: they go on from where they are.
  const Aircraft was = state.aircraft[0];
  for (int back = 0; back < 2; back++) {
    combat_crew(&combat, back ? &flight : NULL, PILOTS_FITTING);
    combat_advance(&combat, &state, &f, NULL, 2);
    const Aircraft *a = &state.aircraft[0];
    CHECK(a->flown == back && abs((int16_t)((a->m.x >> 16) - (was.m.x >> 16))) < 60 && abs((a->m.y >> 16) - (was.m.y >> 16)) < 60);
  }
  for (int j = 0; j < planes; j++) state.aircraft[j].falling = true;
  for (int i = 0; i < 20 * 50 && state.kills < planes; i++) combat_advance(&combat, &state, &f, NULL, 2);
  CHECK_INT(state.kills, planes);
  combat_free(&combat);
  return planes;
}

// Wing to wing with an aircraft: the original's flies on, the player's plane being a point. With the planes' damage
// on it is broken by it, once, and the player's plane is damaged; whichever model flies it.
static void ramming(void) {
  for (int way = 0; way < 4; way++) { // flown by the advanced model: 1; breaking: 2
    combat_arm(&combat, &state, &tables, &mission, 1, NULL);
    combat_crew(&combat, way & 1 ? &flight : NULL, PILOTS_FITTING);
    combat.breaks = way >> 1;
    const FlightState far = { .theatre = mission.theatre, .alt = 20000, .x = 100, .z = 100 };
    combat_advance(&combat, &state, &far, NULL, 2);
    const Aircraft *a = &state.aircraft[0];
    int hurt = 0, before = state.damage;
    for (int k = 0; k < 40; k++) {
      const int x = (int)((uint32_t)a->m.x >> 16), z = (int)((uint32_t)a->m.z >> 16);
      const FlightState by = { .theatre = mission.theatre, .x = (x + 50) & 0xffff, .z = z, .xExt = x & 0x8000 ? 255 : 0, .zExt = z & 0x8000 ? 255 : 0, .alt = -(a->m.y >> 16), .speed = 3200 };
      state.has_last = false;
      combat_advance(&combat, &state, &by, NULL, 2);
      state.incoming_count = 0;
      hurt += state.damage != before;
      before = state.damage;
      if (a->gone) break;
    }
    CHECK_INT(a->falling || a->gone, way >> 1);
    CHECK_INT(hurt > 0, way >> 1);
    CHECK(hurt < 4);
    // As it comes down it leaves its patch and pieces, in both.
    combat.breaks = true;
    Aircraft *b = &state.aircraft[1];
    b->hp = 1;
    b->falling = true;
    for (int k = 0; k < 6000 && !b->gone; k++) combat_advance(&combat, &state, &far, NULL, 2);
    CHECK(b->gone && b->scar.set);
    combat_free(&combat);
  }
  combat.breaks = false;
}

int main(int argc, char **argv) {
  char error[700];
  if (argc != 2 || !files_open_game(argv[1], &game, &notes, error, sizeof error)) { puts("skipped: no game files"); return 0; }
  if (!load_classic_checked(&data, &game, error, sizeof error)) { puts(error); return 1; }
  // The F-29's back and sides leave two slivers open; they are closed as it loads, in the side's colour.
  const MeshModel *f29 = &data.models[data.own[1].plane.levels[OBJECT_LEVELS - 1].model];
  int closed = 0;
  for (int f = 0; f < f29->nf; f++) {
    const MeshFace *at = &f29->faces[f];
    double high = 0, side = 0;
    for (int k = 0; at->n == 3 && k < 3; k++) { high += f29->verts[at->v[k]][1]; side += f29->verts[at->v[k]][0]; }
    closed += at->n == 3 && fabs(side) == 12 && high == -13;
  }
  CHECK_INT(closed, 2);
  const VisibleLook enhanced = { .own_shadows = true };
  double shadow, wheels;
  stand(&data, NULL, &shadow, &wheels);
  printf("runway: shadow %g, wheels %g\n", shadow, wheels);
  CHECK(shadow >= 7 && shadow <= 8 && wheels >= shadow && wheels < shadow + 3);
  stand(&data, &enhanced, &shadow, &wheels);
  printf("enhanced: shadow %g, wheels %g\n", shadow, wheels);
  CHECK(fabs(shadow) <= 1 && fabs(wheels) <= 1);
  menu_load(&menu, &game, (Bytes){ 0 });
  combat_load_tables(&tables, game.exe);
  flight_load_tables(&flight, game.exe);
  runway();
  own_tanks();
  wars();

  // The quick mission: the original's places, or others with none near the plane.
  for (int scatter = 0; scatter < 200; scatter++) {
    mission_open(&mission, &data, scatter % 4, 0, &game.img, NULL);
    mission.scatter = scatter;
    mission.scatter_count = scatter ? 1 + scatter % MAX_AIRCRAFT : 0;
    combat_arm(&combat, &state, &tables, &mission, 0, NULL);
    CHECK(state.aircraft_count == (scatter ? 1 + scatter % MAX_AIRCRAFT : 23));
    for (int j = 0; j < state.aircraft_count; j++) {
      const int x = state.aircraft[j].m.x / 65536, y = state.aircraft[j].m.y / 65536, z = state.aircraft[j].m.z / 65536;
      CHECK(scatter ? abs(x) >= 5999 || abs(z + 2533) >= 5999 : y <= -519 && y >= -919);
    }
    if (!scatter) CHECK(state.aircraft[6].m.x / 65536 == 12160 && state.aircraft[6].m.z / 65536 == -1920);
    if (scatter) { // from the ground: none near the runway
      const FlightState f = flight_start(&flight, true, scatter % 4, -1);
      mission.from = true;
      mission.from_x = f.x, mission.from_z = f.z;
      combat_arm(&combat, &state, &tables, &mission, 0, NULL);
      for (int j = 0; j < state.aircraft_count; j++)
        CHECK(abs((int16_t)(state.aircraft[j].m.x / 65536 - f.x)) >= 5999 || abs((int16_t)(state.aircraft[j].m.z / 65536 - f.z)) >= 5999);
    }
    combat_free(&combat);
    mission_close(&mission);
  }

  mission_open(&mission, &data, 2, 0, &game.img, NULL);
  int others = flown_on(30);
  mission_close(&mission);
  breaking();
  // Pilots and flight models that do not go together: the model counts, with the pilots made for it.
  CHECK(combat_crew(&combat, &flight, PILOTS_OURS) && combat_crew(&combat, NULL, PILOTS_ORIGINAL));
  CHECK(!combat_crew(&combat, NULL, PILOTS_OURS) && !combat.flight && combat.pilots == PILOTS_ORIGINAL);
  CHECK(!combat_crew(&combat, &flight, PILOTS_ORIGINAL) && combat.flight && combat.pilots == PILOTS_OURS);
  mission_open(&mission, &data, 2, 0, &game.img, NULL);
  ramming();
  mission_close(&mission);
  mission_open(&mission, &data, 2, 0, &game.img, NULL);
  mission_close(&mission);
  int flown = 0, goals = 0, wrong_before = 0, trains = 0, missiles = 0;
  for (int t = 0; t < THEATRE_COUNT; t++) {
    const Theatre_ *th = &menu.campaign.theatres[t];
    const int first = th->stages[0].from, end = th->stages[th->stage_count - 1].to;
    CHECK(end - first <= mission_groups(&data, t));
    for (int id = first; id < end; id++) {
      MenuState s;
      menu_initial(&menu, &s);
      s.theatre = t; s.mission = id; s.screen = SCREEN_BRIEFING;
      const Fly fly = menu_press(&menu, &s, (MenuKey){ .kind = MK_OTHER });
      CHECK(fly.fly && fly.runway && fly.theatre == t && fly.mission == id);
      mission_open(&mission, &data, fly.theatre, fly.group, &game.img, NULL);
      const Group own = data.world.theatres[t].missions[id - first]; // the original's count (4450)
      const int fixed = data.world.theatres[t].scenery.count, units = mission.data.world.theatres[t].scenery.count - fixed + mission.plane_count;
      const int bad = unmet(&menu.missions[id]);
      if (units != own.count || bad) printf("mission %d: %d units of %d, %d goals cannot be met\n", id, units, own.count, bad);
      CHECK(units == own.count && !bad);
      // The hint names every target, for the top line of the picture.
      combat_arm(&combat, &state, &tables, &mission, 0, NULL);
      char hint[200];
      const MissionText *text = &menu.missions[id];
      CHECK(mission_hint(&combat, &state, text->goals, text->goal_count, &(Bases){ 0 }, 0, -2533, hint, sizeof hint));
      CHECK(strstr(hint, "SECTOR") && !strstr(hint, "OBJECT") && strlen(hint) <= 78);
      if (getenv("HINTS")) printf("%d %s: %s\n", id, text->name, hint);
      // Right over a target of the first goal, on the ground or flying, it is the nearest: the hint
      // names the sector the HUD shows there.
      static Tally tally[MAX_OBJECTS + MAX_AIRCRAFT];
      const int count = combat_tally(&combat, &state, tally, MAX_OBJECTS + MAX_AIRCRAFT);
      const Goal *first_goal = &text->goals[0];
      for (int i = 0; i < count; i++) {
        if (tally[i].code != first_goal->code || (first_goal->kind == GOAL_AT && (tally[i].x != first_goal->x || tally[i].z != first_goal->z))) continue;
        const Thing o = combat_object(&combat, &state, i);
        CHECK(mission_hint(&combat, &state, text->goals, text->goal_count, &(Bases){ 0 }, (int16_t)o.x, (int16_t)o.z, hint, sizeof hint));
        char shown[3];
        picture_sector_name((int16_t)o.x, (int16_t)o.z, shown);
        const char *said = strstr(hint, "SECTOR ");
        CHECK(said && !strncmp(said + 7, shown, 2));
      }
      combat_free(&combat);
      destroy(id);
      if (mission.aircraft) others += flown_on(20);
      bool there;
      if (units_of(0x5f, 0, 0, &there)) { train(id); trains++; }
      if (strikes()) { CHECK(units_of(0x96, 0, 0, &there) == 1); missiles++; }
      mission_close(&mission);
      // The same check has to notice a mission opened with its neighbour's units.
      if (fly.group > 1) {
        mission_open(&mission, &data, t, fly.group - 1, &game.img, NULL);
        wrong_before += unmet(&menu.missions[id]) > 0;
        mission_close(&mission);
      }
      flown++;
      goals += menu.missions[id].goal_count;
    }
  }
  printf("%d missions, %d goals; with the units of the one before, %d could not be completed\n", flown, goals, wrong_before);
  printf("%d planes flown by the advanced model\n", others);
  CHECK(others > 200);
  CHECK(battles(2) + battles(3) == 10);
  CHECK(missiles == 2 && trains == 3 && flown == MISSIONS - 1 && wrong_before > flown / 4);
  return failures != 0;
}
