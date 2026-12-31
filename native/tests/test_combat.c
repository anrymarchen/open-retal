// The tests of src/combat, src/classic (mission, outcome, radar) and src/menu/campaign, moved to C.
// Synthetic tables and shapes: nothing from the game. The check against the recordings of the
// original stays in the JavaScript (combat.test.js); native/tools/combat.js compares the two.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "assist.h"
#include "check.h"
#include "combat/combat.h"

#define CHECK(x) CHECK_INT(!!(x), 1)

static CombatTables T;
static ClassicData D;
static Object scenery[4], wrecks[1], weapons[10];
static Placed placed[4];
static Mission M;
static Combat C;
static CombatState S;

static void tables(void) {
  for (int i = 0; i < 1280; i++) T.sine[i] = (int16_t)lround(32767 * sin(i * 3.14159265358979323846 / 512));
  for (int k = 0; k < 0x140; k++) {
    const double v = round(32768 * tan(k * 3.14159265358979323846 / 512));
    T.arctan[k] = (uint16_t)(v < 0 ? 0 : v > 65535 ? 65535 : v);
  }
  static const int life[10] = { 400, 300, 300, 300, 200, 500, 500, 400, 400, 110 };
  static const int speed[10] = { 8000, 8000, 8000, 8000, -8000, 6000, 6000, 6000, 6000, 0 };
  static const int lock[10] = { 0, 0, 0, 0, 0, 1, 3, 1, 1, 2 };
  for (int i = 0; i < 10; i++) { T.life[i] = life[i]; T.speed[i] = speed[i]; T.lock_class[i] = lock[i]; T.range[i] = 3000; }
  T.eligible[5] = 1;
  for (int b = 0; b < 3; b++) { T.blasts[b].count = 2; T.blasts[b].at[1][0] = 100; }
}

static Object header(int code, int x, int y, int z, int points, int strength, int wreck) {
  Object o = { code, points, strength, wreck, { x, y, z }, { { 0 } } };
  for (int i = 0; i < OBJECT_LEVELS; i++) o.levels[i] = (Level){ 0, -1, 0 };
  return o;
}

typedef struct { int strength, ruin, damage, code, height, wreck, places, x, y, z; bool aircraft, original; int units_from; } World_;
static const World_ DEFAULT = { 300, 1000, 300, 5, 80, 0xff01, 1, 10000, -20, 12000, false, false, -1 };

static void world(World_ w) {
  memset(&D, 0, sizeof D);
  scenery[0] = header(w.code, 120, w.height, 120, 200, w.strength, w.wreck);
  wrecks[0] = header(0xff01, 120, 40, 120, 10, w.ruin, 0);
  for (int i = 0; i < 10; i++) weapons[i] = header(0, 1, 1, 1, 0, w.damage, 0);
  placed[0] = (Placed){ 0, { (int16_t)(w.x - 32768), (int16_t)w.y, (int16_t)(w.z - 32768) } };
  D.scenery = (Objects){ scenery, 1 };
  D.wrecks = (Objects){ wrecks, 1 };
  D.weapons = (Objects){ weapons, 10 };
  D.world.theatres[0].scenery = (Group){ placed, w.places };
  memset(&M, 0, sizeof M);
  M.units_from = w.units_from;
  M.aircraft = w.aircraft;
  M.data = D;
}

static void combat(World_ w) {
  combat_free(&C);
  world(w);
  combat_init(&C, &T, &M, w.original, false);
  combat_start(&C, &S);
}
static void air(World_ *w) { w->aircraft = true; w->places = 0; }

// Flying north, level, at a height.
static FlightState plane(int alt, int z) {
  FlightState f = { 0 };
  f.x = 10000; f.z = z; f.alt = alt;
  return f;
}
static const CombatControls NONE = { 0 }, FIRE = { .fire = true }, NEXT = { .next = true };
static void step(FlightState f, CombatControls c) { combat_advance(&C, &S, &f, &c, 2); }
// frames of the plane, the controls in the first one.
static void run(int frames, FlightState f, CombatControls c) { for (int i = 0; i < frames; i++) step(f, i ? NONE : c); }
static double units(int32_t v) { return v / 65536.0; }
static int rounds(void) { int n = 0; for (int i = 0; i < ROUND_SLOTS; i++) n += S.rounds[i].set; return n; }
static int blasts(void) { int n = 0; for (int i = 0; i < BLAST_SLOTS; i++) n += S.explosions[i].set; return n; }
#define START 40, 10000

static void cannon(void) {
  World_ w = DEFAULT; w.places = 0;
  combat(w);
  step(plane(START), FIRE);
  CombatView v;
  combat_view(&C, &S, &v);
  CHECK(rounds() == 1 && !S.rounds[0].moved); // not drawn until it has moved
  step(plane(START), FIRE);
  CHECK(rounds() == 1 && S.rounds[0].moved); // pressing again at once does nothing
  for (int i = 0; i < 80 && rounds() < 6; i++) step(plane(START), FIRE);
  CHECK(rounds() == 6);
  CHECK(S.cannon == 176); // not counted, as in the quick mission
  const Round a = S.rounds[0];
  step(plane(START), NONE);
  CHECK(fabs(units(S.rounds[0].z) - units(a.z) - 96) < 0.1 && S.rounds[0].x == a.x);
  run(70, plane(START), NONE);
  CHECK(rounds() == 0);
}

static void stores(void) {
  World_ w = DEFAULT; w.places = 0;
  for (int i = 0; i < WEAPON_CANNON; i++) {
    combat(w);
    S.weapon = i;
    const FlightState high = plane(3000, 10000);
    step(high, FIRE);
    const Missile m = S.missiles[0];
    CHECK(m.weapon == i && m.m.speed == abs(T.speed[i]) && m.expiry - S.clock == T.life[i]);
    CHECK(fabs(fabs(units(m.m.x) - 10000) - (i < 6 ? 42 : 0)) < 0.1);
    for (int k = 0; k < 10; k++) step(high, NONE);
    const double north = units(S.missiles[0].m.z) - 10000, expected = 20.0 * abs(T.speed[i]) / 512;
    CHECK(fabs(north - (i == 4 ? -expected : expected)) < 6);
    run(300, high, NONE);
    CHECK(S.missile_count == 0);
  }
  combat(w);
  S.weapon = 1;
  for (int i = 0; i < 10; i++) step(plane(3000, 10000), FIRE);
  CHECK(S.missile_count == 8);
  CHECK((units(S.missiles[0].m.x) - 10000) * (units(S.missiles[1].m.x) - 10000) < 0); // the sides alternate
}

static void scripted(void) {
  combat(DEFAULT);
  const FlightState f = plane(60, 10000);
  for (int i = 0; i < 6; i++) step(f, NEXT);
  CHECK(S.weapon == WEAPON_MAVERICK);
  step(f, NONE);
  CombatView v;
  combat_view(&C, &S, &v);
  CHECK(S.target == 0 && v.ready);
  step(f, FIRE);
  CHECK(S.missiles[0].target == 0);
  for (int i = 0; i < 200 && !S.scenery[0].set; i++) step(f, NONE);
  CHECK(S.scenery[0].shape == 1 && S.score == 200 && S.missile_count == 0 && blasts() > 0);
  run(40, f, NONE);
  CHECK(blasts() == 0 && S.scenery[0].shape == 1); // 63 ticks; the wreck stays
}

static void rules(void) {
  Mover m = { 10000 << 16, -300 * 65536, 10000 << 16, 0, 0, 0, 0, 0, 0, { 0, 0, 32767 }, 6000, 255 };
  Mover n = m;
  bool homing = true;
  const Aim target = { 10300, -300 & 0xffff, 12000, { 0 } };
  for (int t = 2; t < 60; t += 2) homing = combat_missile_step(&T, &n, 0, homing, 2, t, &target, 4);
  CHECK(n.heading > 0 && n.heading < 0x100 && homing);
  const Aim behind = { 12000, 0, 9000, { 0 } };
  CHECK(!combat_missile_step(&T, &m, 0, true, 2, 2, &behind, 4));
  const int box[3] = { 100, 0, 500 }, half[3] = { 50, 20, 50 };
#define CROSSES(a, b, c, d, e, f) combat_crosses(box, half, (const int[3]){ a, b, c }, (const int[3]){ d, e, f })
  CHECK(CROSSES(100, 0, 520, 100, 0, 400));
  CHECK(CROSSES(100, 0, 600, 100, 0, 400)); // stepped right over it
  CHECK(!CROSSES(160, 0, 500, 160, 0, 500));
  CHECK(!CROSSES(100, 30, 500, 100, 30, 500));
}

static void shoot(World_ w) { // a cannon burst at the object
  combat(w);
  for (int i = 0; i < 120; i++) step(plane(START), i ? NONE : FIRE);
}
static void damage(void) {
  World_ w = DEFAULT;
  w.damage = 25; shoot(w);
  CHECK(S.scenery[0].hp == 275 && S.scenery[0].shape == 0 && S.score == 0);
  w = DEFAULT; w.strength = -1; shoot(w);
  CHECK(S.scenery[0].hp == -1 && S.score == 0 && rounds() == 0);
  w = DEFAULT; w.height = 0; shoot(w);
  CHECK(!S.scenery[0].set);
  w = DEFAULT; w.wreck = 0; shoot(w);
  CHECK(S.scenery[0].removed && S.score == 200);
  w = DEFAULT; w.ruin = 10000; shoot(w);
  CHECK(S.score == 200 && S.scenery[0].hp == 10000);
  w.original = true; shoot(w);
  CHECK(S.score == 1400 && S.scenery[0].hp == 4464); // the sum wraps after 7 turns
}

// Only objects with their centre near the projectile are tested, however wide they are.
static void reach(void) {
  for (int off = 1024; off <= 1025; off++) {
    World_ w = DEFAULT;
    w.x += off;
    w.strength = -1;
    combat(w);
    scenery[0].size[0] = 1500;
    int left = 0;
    for (int i = 0; i < 120; i++) { step(plane(START), i ? NONE : FIRE); left += i == 20 ? rounds() : 0; }
    CHECK(off == 1024 ? left == 0 : left > 0);
  }
}

static int lock_after(World_ w, int weapon, FlightState f) {
  combat(w);
  S.weapon = weapon;
  step(f, NONE);
  return S.target;
}
static void locks(void) {
  World_ other = DEFAULT;
  other.code = 6;
  CHECK(lock_after(DEFAULT, WEAPON_MAVERICK, plane(60, 10000)) == 0);
  CHECK(lock_after(DEFAULT, WEAPON_CANNON, plane(60, 10000)) == -1);
  CHECK(lock_after(DEFAULT, 1, plane(60, 10000)) == -1); // air weapon
  CHECK(lock_after(other, WEAPON_MAVERICK, plane(60, 10000)) == -1);
  CHECK(lock_after(DEFAULT, WEAPON_MAVERICK, plane(400, 10000)) == -1); // too far below
  CHECK(lock_after(DEFAULT, WEAPON_MAVERICK, plane(60, 2000)) == -1);   // beyond 1.5 ranges
  // The cruise missile is a thing on the ground's list that only air weapons lock on.
  World_ cruise = DEFAULT;
  cruise.code = 0x96;
  CHECK(lock_after(cruise, 1, plane(60, 10000)) == 0);
  CHECK(lock_after(cruise, WEAPON_MAVERICK, plane(60, 10000)) == -1);
  cruise.code = 0x44;
  CHECK(lock_after(cruise, 1, plane(60, 10000)) == -1);
  lock_after(DEFAULT, WEAPON_MAVERICK, plane(60, 10000));
  step(plane(400, 10000), NONE);
  CHECK(S.target == 0); // kept while in view
  static CombatState held;
  held = S;
  step(plane(400, 10000), (CombatControls){ .search = true });
  CHECK(S.target == -1);
  S = held;
  FlightState away = plane(60, 10000);
  away.heading = 0x8000;
  step(away, NONE);
  CHECK(S.target == -1);
  S = held;
  step(plane(400, 10000), NEXT);
  CHECK(S.target == -1);
}

static void decoys_and_keys(void) {
  World_ w = DEFAULT; w.places = 0;
  combat(w);
  step(plane(3000, 10000), (CombatControls){ .chaff = true, .flare = true });
  CHECK(S.chaff == 8 && S.flare == 8 && S.decoy_count == 2);
  const int32_t y = S.decoys[0].y;
  step(plane(START), NONE);
  CHECK(units(S.decoys[0].y - y) == 2);
  run(130, plane(START), NONE);
  CHECK(S.decoy_count == 0);
  combat(DEFAULT);
  step(plane(START), (CombatControls){ .next = true, .radar = true });
  CombatView v;
  combat_view(&C, &S, &v);
  CHECK(S.weapon == 0 && v.range == 10);
}

// The same input gives the same result.
static void repeatable(void) {
  static CombatState first;
  for (int pass = 0; pass < 2; pass++) {
    combat(DEFAULT);
    S.weapon = WEAPON_MAVERICK;
    for (int i = 0; i < 150; i++) step(plane(60, 10000), (CombatControls){ .fire = i % 20 == 1, .chaff = i == 3 });
    if (!pass) first = S;
  }
  CHECK(!memcmp(&first, &S, sizeof S));
}

static bool meet(int x) {
  World_ w = DEFAULT; air(&w);
  memset(&D, 0, sizeof D);
  combat(w);
  M.data.aircraft = header(0x52, 38, 19, 56, 100, 80, 0);
  combat_start(&C, &S);
  S.aircraft_count = 1;
  Aircraft *a = &S.aircraft[0];
  a->m.x = x * 65536; a->m.y = -40 * 65536; a->m.z = 10000 * 65536; a->m.speed = 0;
  for (int i = 0; i < 4; i++) { a->route[i][0] = x; a->route[i][1] = -40; a->route[i][2] = 10000; }
  step(plane(40, 9800), NONE);
  step(plane(40, 10200), NONE);
  CHECK(!S.crashed); // an aircraft only damages the plane
  return S.damage != 0;
}

// An aircraft on its own, heading north ahead of the plane.
static void with_aircraft(int z, int patrol_z) {
  World_ w = DEFAULT; air(&w);
  combat_free(&C);
  world(w);
  M.data.aircraft = header(0x52, 60, 30, 60, 500, 80, 0);
  combat_init(&C, &T, &M, false, false);
  combat_start(&C, &S);
  S.weapon = 0;
  S.aircraft_count = 1;
  Aircraft *a = &S.aircraft[0];
  a->m.x = 10000 * 65536; a->m.y = -40 * 65536; a->m.z = z * 65536; a->m.heading = 0; a->m.ha = 0; a->m.limit = 0xff;
  combat_patrol(10000, -40, patrol_z, a->route);
}

static void aircraft(void) {
  CHECK(meet(10000));
  CHECK(!meet(10200));
  with_aircraft(0, 30000);
  run(100, plane(START), NONE);
  CHECK(abs((int)((uint32_t)S.aircraft[0].m.z >> 16) - 4000 * 200 / 512) < 40);

  with_aircraft(10500, 10500);
  step(plane(START), NONE);
  CHECK(S.target >= 0);
  run(200, plane(START), FIRE);
  CHECK(S.score == 500 && S.target == -1 && S.aircraft[0].falling && !S.aircraft[0].gone);
  { // hit again as it falls: the hit shows, the points do not come twice
    const CombatState kept = S;
    with_aircraft(10200, 12000);
    S.aircraft[0].falling = true;
    S.aircraft[0].fall[0] = 10000; S.aircraft[0].fall[1] = -40; S.aircraft[0].fall[2] = 12000; // kept level, to be hit
    S.weapon = WEAPON_CANNON;
    bool shown = false;
    for (int i = 0; i < 60 && !shown && !S.aircraft[0].gone; i++) {
      run(1, plane(START), FIRE);
      for (int k = 0; k < BLAST_SLOTS; k++) shown |= S.explosions[k].set && !S.aircraft[0].gone;
    }
    CHECK(shown && !S.score && !S.kills);
    S = kept;
  }
  run(600, plane(START), NONE);
  CombatView v;
  combat_view(&C, &S, &v);
  CHECK(S.aircraft[0].gone && v.kills == 1 && v.contact_count == 0);

  // Fired at, it drops chaff and flares, and its chaff draws the missile off.
  with_aircraft(11900, 11900);
  S.aircraft[0].hp = 30000;
  step(plane(START), NONE);
  step(plane(START), FIRE);
  CHECK(S.aircraft[0].hunted);
  bool chaff = false, flare = false;
  for (int i = 0; i < 3000; i++) {
    step(plane(START), i % 100 == 50 && S.target >= 0 ? FIRE : NONE);
    for (int k = 0; k < S.decoy_count; k++) { if (S.decoys[k].flare) flare = true; else chaff = true; }
  }
  CHECK(chaff && flare);
  with_aircraft(11500, 11500);
  S.weapon = WEAPON_MAVERICK;
  step(plane(START), NONE);
  CHECK(S.target == -1); // a ground weapon does not lock an aircraft

  // A minute of 23 aircraft: well under one change of roll direction a second each.
  World_ w = DEFAULT; air(&w);
  combat_free(&C);
  world(w);
  M.data.aircraft = header(0x52, 60, 30, 60, 500, 80, 0);
  M.scatter = 3;
  combat_init(&C, &T, &M, false, false);
  combat_start(&C, &S);
  int way[MAX_AIRCRAFT] = { 0 }, reversals = 0;
  for (int i = 0; i < 3000; i++) {
    int bank[MAX_AIRCRAFT];
    for (int k = 0; k < S.aircraft_count; k++) bank[k] = S.aircraft[k].m.bank;
    step(plane(START), NONE);
    for (int k = 0; k < S.aircraft_count; k++) {
      const int d = ((S.aircraft[k].m.bank - bank[k] + 1024) & 2047) - 1024, turned = (d > 0) - (d < 0);
      if (turned && way[k] && turned != way[k]) reversals++;
      if (turned) way[k] = turned;
    }
  }
  CHECK(S.aircraft_count == 23 && reversals < 23 * 60);
}

static void wrecks_and_crashes(void) {
  World_ w = DEFAULT; w.y = -80;
  combat(w);
  S.weapon = WEAPON_MAVERICK;
  step(plane(80, 10000), NONE);
  CHECK(S.target == 0);
  run(200, plane(80, 10000), FIRE);
  CHECK(S.scenery[0].y == (-40 & 0xffff) && S.target == -1); // the ruin is 40 high from its middle
  for (int high = 0; high < 2; high++) {
    combat(DEFAULT);
    for (int z = 11700; z <= 12100; z += 200) step(plane(high ? 500 : 50, z), NONE);
    CHECK(S.crashed == !high);
  }
  w = DEFAULT; w.units_from = 0;
  combat(w);
  CombatView v;
  combat_view(&C, &S, &v);
  CHECK(v.contact_count == 1);
  S.scenery[0] = (Changed){ true, true, false, 0, 0, 0 };
  combat_view(&C, &S, &v);
  CHECK(v.contact_count == 0);
}

// ---- the enemy ----------------------------------------------------------------
static void no_explosion(CombatState *s, int32_t x, int32_t y, int32_t z) { (void)s; (void)x; (void)y; (void)z; }
static int explosions_counted;
static void count_explosion(CombatState *s, int32_t x, int32_t y, int32_t z) { no_explosion(s, x, y, z); explosions_counted++; }
static void enemy_start(void) { memset(&S, 0, sizeof S); S.clock = 2000; S.seed = 1; S.level = 1; }
static Plane3 enemy_plane(int y) {
  Plane3 p = { .x = 10000 << 16, .y = y * 65536, .z = 10000 << 16 };
  combat_forward(&T, 0, 0, p.v);
  return p;
}
static const Unit SAM = { 0x64, 10000, -10 & 0xffff, 11500, 0, false };
static void fly_missiles(const Plane3 *p, int frames) { for (int i = 0; i < frames; i++) { S.clock += 2; threat_fly(&T, &S, p, 2, no_explosion); } }

static void enemy(void) {
  CombatTables saved = T;
  for (int i = 0; i < 10; i++) { T.life[i] = 400; T.speed[i] = 12000; }
  const Plane3 high = enemy_plane(-300), low = enemy_plane(-50);
  Unit far = SAM, other = SAM;
  far.z = 14000;
  other.code = 0x54;
  enemy_start(); CHECK(!threat_launch(&T, &S, &high, &far, 1));
  CHECK(!threat_launch(&T, &S, &low, &SAM, 1));
  S.clock = 100; CHECK(!threat_launch(&T, &S, &high, &SAM, 1));
  enemy_start(); CHECK(!threat_launch(&T, &S, &high, &other, 1));
  const Unit *left = threat_launch(&T, &S, &high, &SAM, 1);
  CHECK(left && left->z == 11500 && S.incoming_count == 1);
  // Its missile reaches a plane that stays and breaks something, not fatally the first time.
  fly_missiles(&high, 200);
  CHECK(S.incoming_count == 0 && (S.damage & 0xff & ~0x7e) == 0);
  // A decoy draws the missile off and the plane is not hit.
  enemy_start();
  threat_launch(&T, &S, &high, &SAM, 1);
  S.decoys[0] = (Decoy){ 1, true, 13000 << 16, -300 * 65536, 11000 << 16, 0 };
  S.decoy_count = 1;
  threat_decoyed(&S, &S.decoys[0]);
  fly_missiles(&high, 200);
  CHECK(S.damage == 0);
  // An aircraft near the plane turns on it and fires once it is dead ahead.
  enemy_start();
  const Plane3 player = { .x = 10000 << 16, .y = -900 * 65536, .z = 12000 << 16, .speed = 4000 };
  Aircraft a = { .m = { 10000 << 16, -900 * 65536, 9000 << 16, 0, 0, 0, 0, 0, 0, { 0 }, 4000, 0xff }, .left = 2 };
  CHECK(threat_attack(&T, &S, &a, &player, 2, false, NULL) && !a.attacking);
  threat_attack(&T, &S, &a, &player, 2, true, NULL);
  CHECK(a.attacking && a.firing && S.warning == WARN_CLOSING);
  S.clock += 2;
  threat_attack(&T, &S, &a, &player, 2, false, NULL);
  CHECK(a.left == 1 && S.incoming[0].seeker == SEEKER_RADAR);
  const Decoy flare = { 1, true, 0, 0, 0, 0 }, chaff = { 2, false, 0, 0, 0, 0 };
  threat_decoyed(&S, &flare);
  CHECK(S.incoming[0].decoy == 0);
  threat_decoyed(&S, &chaff);
  CHECK(S.incoming[0].decoy == 2);
  // A later hit can be fatal.
  enemy_start();
  for (int i = 0; i < 20; i++) threat_damaged(&S);
  CHECK((S.damage & DAMAGE_FATAL) && S.warning == WARN_EJECT);
  // A burning plane loses its systems.
  enemy_start();
  S.fire_at = 0x600;
  explosions_counted = 0;
#define BURN(ticks) for (int t = 0; t < (ticks); t += 4) { S.clock += 4; threat_burn(&S, &high, count_explosion); }
  BURN(40);
  S.damage = 0x20;
  BURN(0x500);
  CHECK(explosions_counted > 0 && !S.gutted && S.damage == 0x20);
  BURN(0x1000);
  CHECK(S.damage == 0xff && S.gutted && S.broken == 7 && S.fire_lamps == 3 && S.warning == WARN_EJECT);
  T = saved;
}

// ---- routes -------------------------------------------------------------------
static void routes(void) {
  const RouteOp round_trip[] = { { .is_speed = true, .speed = 8 }, { .to = { 100, 0 } }, { .to = { 0, 0 } } };
  Vehicle u = vehicle_start(1000, 500);
#define AFTER(n) for (int i = 0; i < (n); i++) vehicle_advance(&u, round_trip, 3, 2)
  AFTER(1); CHECK(u.x == 1002 && u.z == 500);
  AFTER(49); CHECK(u.x == 1100 && u.z == 500);
  AFTER(50); CHECK(u.x == 1000);
  AFTER(1); CHECK(u.x == 1002);
  const RouteOp place[] = { { .is_speed = true, .speed = 8 }, { .is_place = true, .to = { 10, 0 } } };
  u = vehicle_start(65530, 0);
  vehicle_advance(&u, place, 2, 2);
  CHECK(u.x == 65532);
  // Trucks turn round on the way back while trains back up.
  const RouteOp ops[] = { { .is_speed = true, .speed = 8 }, { .to = { 10, 0 } }, { .to = { 0, 0 } }, { .is_speed = true, .speed = -8 }, { .to = { 0, 10 } } };
  u = vehicle_start(0, 0);
  int faces[15], seen[3], n = 0;
  for (int i = 0; i < 15; i++) { vehicle_advance(&u, ops, 5, 2); faces[i] = u.face; }
  for (int i = 0; i < 15 && n < 3; i++) {
    bool known = false;
    for (int k = 0; k < n; k++) known = known || seen[k] == faces[i];
    if (!known) seen[n++] = faces[i];
  }
  CHECK(n == 3 && seen[0] == FACES / 4 && seen[1] == FACES * 3 / 4 && seen[2] == FACES / 2);
  // Straight on for a time, a turn, standing still, a repeat, a height, and a fight.
  const RouteOp all[] = { { .step = STEP_REPEAT, .times = 2 }, { .step = STEP_TURN, .turn = 512 }, { .step = STEP_RUN, .speed = 8, .ticks = 10 }, { .step = STEP_NEXT },
    { .step = STEP_RUN, .speed = STAND, .ticks = 6 }, { .step = STEP_FIGHT, .against = TANK }, { .is_speed = true, .speed = 8 }, { .to = { 0, -10 }, .has_height = true, .height = -50 } };
  u = vehicle_start(0, 0);
#define ALL(n) for (int i = 0; i < (n); i++) CHECK(vehicle_advance(&u, all, 8, 2) == 0)
  ALL(5); CHECK(fabs(u.x - 10) < 1e-9 && fabs(u.z) < 1e-9 && u.face == FACES / 4);
  ALL(5); CHECK(fabs(u.x - 10) < 1e-9 && fabs(u.z + 10) < 1e-9 && u.face == FACES / 2);
  ALL(3); CHECK(fabs(u.x - 10) < 1e-9);
  CHECK(vehicle_advance(&u, all, 8, 2) == TANK);
  ALL(5); CHECK(fabs(u.x) < 1e-9 && fabs(u.z + 10) < 1e-9 && u.y == -50);
}

// Two tanks of a kind and three of the other shoot at each other on their rounds: in time some are
// lost, for no score, and they count as destroyed.
static void battle(void) {
  static ClassicData data;
  static Object base[1], types[2];
  static Placed group[5];
  static Group missions[1] = { { group, 5 } };
  static Routes ways;
  base[0] = header(1, 1, 1, 1, 0, 0, 0);
  types[0] = header(TANK, 1, 1, 1, 50, 10, 0);
  types[1] = header(TANK_TOO, 1, 1, 1, 50, 10, 0);
  for (int i = 0; i < 5; i++) group[i] = (Placed){ (uint16_t)(i > 1), { (int16_t)(100 * i), 0, 0 } };
  for (int i = 0; i < 2; i++) ways.routes[i] = (Route){ i ? TANK_TOO : TANK, 4, true, { { .is_speed = true, .speed = 8 }, { .to = { 0, 20 } }, { .step = STEP_FIGHT, .against = i ? TANK : TANK_TOO }, { .to = { 0, 0 } } } };
  ways.count = 2;
  data.scenery = (Objects){ base, 1 };
  data.units = (Objects){ types, 2 };
  data.weapons = (Objects){ weapons, 10 };
  data.world.theatres[0] = (Placement3){ .missions = missions, .mission_count = 1 };
  static Mission m;
  mission_open_routes(&m, &data, 0, 1, &ways, (const int[2]){ 128, 128 });
  CHECK(m.moving_count == 5 && m.data.world.theatres[0].scenery.records[0].pos[0] == 128);
  combat_free(&C);
  combat_init(&C, &T, &m, false, false);
  combat_start(&C, &S);
  for (int i = 0; i < 20000; i++) { step(plane(9000, 0), NONE); S.crashed = false; }
  // Everything out and on fire: the flight goes on.
  S.damage = 0xffff;
  FlightState flying = plane(9000, 0);
  for (int i = 0; i < 20000; i++) { step(flying, NONE); combat_hurt(&S, &flying, 2); }
  CHECK(!S.crashed && !flying.ending);
  // The check of itself brings back what was only hit.
  S.damage = 0x0402;
  CHECK(threat_repaired(&S) && S.damage == 2 && S.warning == WARN_REPAIRED && !threat_repaired(&S));
  S.damage = 0;
  // The panel: a damage message gives way to the mission's own, a threat does not.
  static CombatView said;
  S.warn = S.clock + 100;
  for (int w = WARN_EJECT; w <= WARN_REPAIRED; w++) {
    S.warning = (Warning)w;
    combat_view(&C, &S, &said);
    CHECK(said.message_yields == (w == WARN_STRUCTURE || w == WARN_REPAIRED));
  }
  S.warning = WARN_NONE;
  static Tally all[8];
  const int n = combat_tally(&C, &S, all, 8);
  int lost = 0;
  for (int i = 0; i < n; i++) lost += all[i].destroyed;
  CHECK(n == 5 && lost > 0 && S.score == 0);
  combat_free(&C);
  mission_close(&m);
}

// ---- missions and progress ------------------------------------------------------
static void mission(void) {
  static ClassicData data;
  static Object base[2], units_[2];
  static Placed own[1] = { { 0, { 1, 2, 3 } } }, group[2] = { { 0, { 1, 0, 2 } }, { 1, { 3, -400, 4 } } };
  static Group missions[1] = { { group, 2 } };
  base[0] = base[1] = header(1, 1, 1, 1, 0, 0, 0);
  units_[0] = header(1, 1, 1, 1, 0, 0, 0);
  units_[1] = header(0x52, 1, 1, 1, 0, 0, 0);
  data.scenery = (Objects){ base, 2 };
  data.units = (Objects){ units_, 2 };
  data.world.theatres[0] = (Placement3){ .scenery = { own, 1 }, .missions = missions, .mission_count = 1 };
  static Mission m;
  mission_open(&m, &data, 0, 1, NULL, NULL);
  CHECK(m.aircraft && m.plane_count == 1 && m.planes[0][0] == 3 && m.planes[0][1] == -400 && m.planes[0][2] == 4);
  CHECK(m.data.world.theatres[0].scenery.count == 2 && m.units_from == 1);
  const Placed *added = &m.data.world.theatres[0].scenery.records[1];
  CHECK(m.data.scenery.items[added->type].code == 1 && added->pos[0] == 1 && added->pos[2] == 2);
  CHECK(data.world.theatres[0].scenery.count == 1);
  mission_close(&m);
  units_[1].code = 0x53; // the bombers fly too
  mission_open(&m, &data, 0, 1, NULL, NULL);
  CHECK(m.aircraft && m.plane_count == 1 && m.bombers[0]);
  mission_close(&m);
  group[1] = group[0];
  mission_open(&m, &data, 0, 1, NULL, NULL);
  CHECK(!m.aircraft && m.data.world.theatres[0].scenery.count == 3);
  mission_close(&m);
  mission_open(&m, &data, 0, 0, NULL, NULL);
  CHECK(m.aircraft && m.units_from == -1 && m.data.world.theatres[0].scenery.records == own);
  mission_close(&m);
}

static void campaign(void) {
  static Campaign c;
  for (int t = 0; t < 2; t++) c.theatres[t] = (Theatre_){ { { 1, 4, 2 }, { 4, 5, 128 } }, 2 };
  c.missions[1].exists = c.missions[2].exists = c.missions[3].exists = c.missions[4].exists = true;
  c.missions[3].level = 2;
  c.missions[1].value = 2;
  c.rank_factor[0] = 25;
  Progress p = { .service = SERVICE_START, .luck = LUCK_START };
  int ids[OFFERED_MAX];
  CHECK(campaign_offered(&c, 0, &p, 0, ids) == 2 && ids[0] == 1 && ids[1] == 2);
  CHECK(campaign_offered(&c, 0, &p, 2, ids) == 3 && ids[2] == 3);
#define FLOWN(p, th, id_, score_, done, end) campaign_record(&c, &p, &(FlightResult){ th, id_, score_, 0, done, end, 0, false, false }, 0)
#define FLIGHT(p, th, id_, score_, end) FLOWN(p, th, id_, score_, true, end)
  CHECK(FLIGHT(p, 0, 1, 200, ENDING_LANDED).line == 5);
  CHECK(p.score == 110 && p.service == SERVICE_START + 1 && p.luck == LUCK_START + 1); // 2 x 25 x 2, and a twentieth
  FLIGHT(p, 0, 1, 90000, ENDING_LANDED); // no more than 50000 count
  CHECK(p.stage[0] == 0); // the same mission twice is one
  CHECK(!campaign_may_go_on(&c, 0, &p, 0));
  campaign_go_on(&c, 0, &p, 0); // too early: nothing happens
  CHECK(p.stage[0] == 0 && !p.gain[0] && !p.news[0]);
  FLIGHT(p, 0, 2, 0, ENDING_LANDED);
  CHECK(p.stage[0] == 0 && campaign_may_go_on(&c, 0, &p, 0)); // the war waits to be told
  campaign_go_on(&c, 0, &p, 0);
  // All done: the front is pushed on, and the report says so.
  CHECK(campaign_front(&p, 0) == FRONT_START + 1 && p.news[0] >= 17 && p.news[0] < 25);
  CHECK(p.stage[0] == 1 && p.completed == 3 && p.score == 110 + 2600);
  CHECK(campaign_offered(&c, 0, &p, 0, ids) == 1 && ids[0] == 4);

  Progress q = { .service = SERVICE_START, .luck = LUCK_START };
  Verdict v = FLOWN(q, 1, 1, 0, false, ENDING_LANDED);
  CHECK(v.line == 4 && !v.closed && q.completed == 0 && q.luck == LUCK_START);
  v = FLIGHT(q, 1, 1, 0, ENDING_EJECTED); // done all the same, but the plane is held against the pilot
  CHECK(v.line == 1 && !v.closed && q.completed == 1 && q.service == SERVICE_START - 7);
  v = FLOWN(q, 1, 1, -10, false, ENDING_LANDED); // own side hit once too often
  CHECK(v.warned && v.court && v.closed && !v.killed && q.service == SERVICE_START);
  v = FLIGHT(q, 0, 2, 0, ENDING_CRASHED); // a new pilot does not survive it, in Arizona either
  CHECK(v.line == 7 && v.killed && v.closed && q.completed == 1 && q.award_count == 1 && q.awards[0] == 0 && q.luck == LUCK_START);
  FLIGHT(q, 1, 1, 0, ENDING_LANDED);
  v = FLOWN(q, 1, 2, 0, false, ENDING_CRASHED); // one good landing buys one crash
  CHECK(v.line == 6 && v.spared && !v.closed && q.luck == 0);
  CHECK(FLOWN(q, 1, 2, 0, false, ENDING_NOT_FLOWN).line == 15);
  FLIGHT(q, 1, 2, 0, ENDING_LANDED);
  campaign_go_on(&c, 1, &q, 0);
  CHECK(q.award_count == 2 && q.awards[1] == 1);

  // One of four done, where one is enough: the front falls back. It never leaves the map.
  static Campaign war;
  war.theatres[2] = (Theatre_){ { { 1, 5, 1 }, { 5, 6, 128 } }, 2 };
  for (int i = 1; i < 5; i++) war.missions[i].exists = true;
  Progress r = { .done = { 1 }, .done_count = 1 };
  campaign_go_on(&war, 2, &r, 0);
  CHECK(r.stage[2] == 1 && campaign_front(&r, 2) == FRONT_START - 1 && r.news[2] >= 1 && r.news[2] < 9);
  CHECK(!campaign_may_go_on(&war, 2, &r, 0)); // no day after the last
  r.stage[2] = 0, r.gain[2] = -FRONT_START;
  campaign_go_on(&war, 2, &r, 0);
  CHECK(campaign_front(&r, 2) == 0 && r.news[2] >= 9 && r.news[2] < 17); // nowhere to go: unchanged
  r.stage[2] = 0, r.gain[2] = FRONTS - 1 - FRONT_START, r.done_count = 4;
  for (int i = 0; i < 4; i++) r.done[i] = i + 1;
  campaign_go_on(&war, 2, &r, 0);
  CHECK(campaign_front(&r, 2) == FRONTS - 1 && r.news[2] >= 9 && r.news[2] < 17);

  const Tally objects[2] = { { 7, 1, 2, true }, { 7, 3, 4, false } };
  const Goal both[2] = { { GOAL_COUNT, 7, 1, 0, 0 }, { GOAL_AT, 7, 0, 1, 2 } };
  const Goal two = { GOAL_COUNT, 7, 2, 0, 0 }, all = { GOAL_ALL, 7, 0, 0, 0 }, other = { GOAL_AT, 7, 0, 3, 4 };
  CHECK(campaign_goals_met(both, 2, objects, 2));
  CHECK(!campaign_goals_met(&two, 1, objects, 2));
  CHECK(!campaign_goals_met(&all, 1, objects, 2));
  CHECK(!campaign_goals_met(&other, 1, objects, 2));

  Progress bad = { .stage = { 1, -1, 99, 0 }, .done = { 3, 3, -7 }, .done_count = 3, .score = -5, .kills = 2 };
  campaign_check(&bad);
  CHECK(bad.stage[0] == 1 && bad.stage[1] == 0 && bad.stage[2] == 0 && bad.done_count == 1 && bad.done[0] == 3 && bad.score == 0 && bad.kills == 2);
}

// At 1st Lt the plane carries every weapon and nothing runs out, whatever was armed.
static void arming(void) {
  const int armed[9] = { 0, 2, 0, 0, 0, 1, 0, 0, 0 };
  World_ w = DEFAULT; w.places = 0;
  for (int rank = 0; rank < 2; rank++) {
    combat_free(&C);
    world(w);
    combat_arm(&C, &S, &T, &M, rank, armed);
    for (int i = 0; i < 9; i++) CHECK(S.stores[i] == (rank ? armed[i] : 99));
    S.weapon = 1;
    for (int i = 0; i < 3; i++) step(plane(3000, 10000), FIRE);
    CHECK(S.stores[1] == (rank ? 0 : 99) && S.missile_count == (rank ? 2 : 3));
    S.weapon = WEAPON_CANNON;
    step(plane(3000, 10000), FIRE);
    CHECK(S.cannon == (rank ? 175 : 176));
    CHECK(S.cannon == 176 || rank);
    step(plane(3000, 10000), NEXT);
    CHECK(S.weapon == (rank ? 1 + 4 : 0)); // the next one that has any
  }
}

static void outcome(void) {
  static ClassicData data;
  for (int c = 0; c < 128; c++) { data.font.has[c] = 1; for (int r = 0; r < FONT_ROWS; r++) data.font.rows[c][r] = 7; }
  strcpy(data.text.outcome, "A:"); strcpy(data.text.crashed, "CRASH"); strcpy(data.text.score, "S:"); strcpy(data.text.kills, "K:");
  static uint8_t px[SCREEN_PIXELS];
  picture_outcome(&data, OUTCOME_CRASHED, 1234, 2, px);
#define LIT(x, y) (px[(y) * 320 + (x)] != 0)
  CHECK(LIT(16, 23) && LIT(72, 86) && LIT(93, 86) && LIT(72, 95));
  CHECK(!LIT(100, 86) && !LIT(79, 95) && !LIT(0, 0));

  // An aircraft ahead of the plane is plotted above the radar centre.
  static const Contact ahead = { 1000 * 65536, -900 * 65536, 7120 * 65536 };
  const Scene scene = { .eye = { 1000, 2000, 500, 0, 0, 0 } };
  memset(px, 0, sizeof px);
  picture_contacts(&scene, &ahead, 1, 20, px);
  int painted = 0;
  for (int i = 0; i < SCREEN_PIXELS; i++) painted += px[i] != 0;
  CHECK(px[168 * 320 + 64] == 15 && painted == 1);
}

static void testing_aids(void) {
  static CombatState s;
  s.damage = s.broken = s.fire_lamps = 3;
  s.gutted = s.crashed = true;
  s.warning = WARN_EJECT;
  assist_fight(&s, false, false);
  CHECK(s.damage == 3 && s.crashed && s.chaff == 0);
  assist_fight(&s, true, false);
  CHECK(!s.damage && !s.broken && !s.fire_lamps && !s.gutted && !s.crashed && s.warning == WARN_NONE && s.chaff == 0);
  FlightState hit = { .alt = 900 };
  s.nuked = true; // a cruise missile that gets through is not the plane's damage
  assist_fight(&s, true, false);
  combat_hurt(&s, &hit, 2);
  assist_flight(&hit, &(FlightState){ .alt = 900 });
  CHECK(hit.ending && hit.reason == REASON_NUKED);
  s.nuked = false;
  assist_fight(&s, false, true);
  CHECK(s.stores[0] == LOAD_STORES && s.stores[8] == LOAD_STORES && s.cannon == LOAD_CANNON && s.chaff == LOAD_CHAFF && s.flare == LOAD_FLARE);
  const FlightState before = { .alt = 5, .pitch = 900, .bank = 40, .speed = 300 };
  FlightState now = { .ending = 1, .reason = REASON_RUNWAY };
  assist_flight(&now, &before);
  CHECK(!now.ending && now.reason == REASON_NONE && now.alt == 200 && !now.pitch && !now.bank && now.speed == 300);
  for (int reason = REASON_BANK; reason <= REASON_OVERSPEED; reason++) { // on a runway it stays down
    FlightState down = { .ending = 1, .reason = reason, .alt = 20, .bank = 900, .speed = 700 };
    assist_flight(&down, &before);
    CHECK(!down.ending && down.reason == REASON_NONE && down.alt == 20 && !down.bank && down.devices == 0x200 && down.speed == 700);
  }
  FlightState flying = { .alt = 7 };
  assist_flight(&flying, &before);
  CHECK(flying.alt == 7);
}

static void jammer_and_stealth(void) {
  static CombatState s = { .level = 1 };
  Aircraft a = { .m = { .y = -(2000 << 16) } };
  const Plane3 player = { .x = 8000 << 16, .y = -(2000 << 16) }; // about 976 in the squared measure
  s.clock = 1000;
  threat_attack(&T, &s, &a, &player, 2, true, NULL);
  CHECK(!a.attacking); // too far
  a.m.x = 4000 << 16;  // 244: out of reach, but not of the jammer's
  s.ecm = true;
  threat_attack(&T, &s, &a, &player, 2, true, NULL);
  CHECK(a.attacking);
  Aircraft b = { .m = { .x = 5000 << 16, .y = -(2000 << 16) } }; // 137: seen, unless in stealth
  s.ecm = false;
  s.stealth = true;
  threat_attack(&T, &s, &b, &player, 2, true, NULL);
  CHECK(!b.attacking);
  s.stealth = false;
  threat_attack(&T, &s, &b, &player, 2, true, NULL);
  CHECK(b.attacking);
  s.stealth = false;
  s.far_theatre = true; // 15Ch: 244 is within it
  Aircraft c = { .m = { .x = 4000 << 16, .y = -(2000 << 16) } };
  threat_attack(&T, &s, &c, &player, 2, true, NULL);
  CHECK(c.attacking);
  // A launch: under ECM the missile homes later and turns less hard; stealth leaves it alone.
  for (int ecm = 0; ecm < 2; ecm++) {
    s.ecm = ecm;
    s.incoming_count = 0;
    Aircraft d = { .m = { .y = -(2000 << 16) }, .attacking = true, .firing = true, .left = 1 };
    threat_attack(&T, &s, &d, &player, 2, true, NULL);
    CHECK_INT(s.incoming_count, 1);
    CHECK_INT(s.incoming[0].m.limit, ecm ? 0x7f : 0xff);
    CHECK_INT(s.incoming[0].start - s.clock, ecm ? 0x14 : 0);
    CHECK_INT(s.launch_until - s.clock, 0x50);
  }
  s.aircraft_count = 2;
  // The first patrol point of the recorded quick mission's last aircraft: 425 pieces of scenery, 23 aircraft.
  static Mission seen = { .units_from = -1 };
  static const Combat place = { .m = &seen, .object_count = 425 };
  s.aircraft_count = 23;
  combat_level(&place, &s, 1);
  CHECK_INT(s.aircraft[22].route[0][0] & 0xffff, 0x8f7c);
  CHECK_INT(s.aircraft[22].route[0][0] - s.aircraft[21].route[0][0], 493);
  CHECK_INT(s.aircraft[0].route[0][0], 0);
  combat_level(&place, &s, 0);
  CHECK_INT(s.aircraft[1].left, 1);
  combat_level(&place, &s, 9);
  CHECK_INT(s.level, 4);
  CHECK_INT(s.aircraft[0].left, 4);
}

int main(void) {
  testing_aids();
  tables();
  cannon();
  stores();
  scripted();
  rules();
  damage();
  reach();
  locks();
  decoys_and_keys();
  repeatable();
  aircraft();
  wrecks_and_crashes();
  enemy();
  routes();
  battle();
  mission();
  campaign();
  arming();
  outcome();
  jammer_and_stealth();
  return failures != 0;
}
