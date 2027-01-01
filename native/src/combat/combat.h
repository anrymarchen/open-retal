// Combat and missions (port of src/combat, src/classic/mission.js and src/menu/campaign.js). No
// SDL, files, timers or randomness of its own: state goes in, the same state comes out changed.
// Game axes: x east, y down, z north. Positions in the air are 16.16 and the game's own, half a
// map off the placed objects' file positions.
#ifndef ORT_COMBAT_H
#define ORT_COMBAT_H
#include "../flight_advanced.h"
#include "../picture.h"

// ---- the original's weapon arithmetic (docs/combat.md), rules.c --------------------------------
typedef struct {
  int16_t sine[1280];
  uint16_t arctan[0x140];
  int life[10], speed[10], lock_class[10], range[10];
  uint8_t eligible[0x69];
  // Offsets (east, north) of the blasts of the heavy weapons 6, 7 and 8.
  struct { int count; int16_t at[8][2]; } blasts[3];
  int16_t quick[23][3]; // where the quick mission's aircraft appear, as the files place units
} CombatTables;
enum { ARCTAN_AT = 0x80 };

void combat_load_tables(CombatTables *t, Bytes exe); // fails through ort_fail

static inline int s16(int64_t v) { return (int16_t)(uint16_t)v; }
static inline int32_t add32(int32_t a, int64_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }
static inline int word16(int32_t v) { return (int)((uint32_t)v >> 16); } // whole units of 16.16

// What missiles and aircraft share. pitch, heading, bank: sine table offsets.
typedef struct {
  int32_t x, y, z;
  int pitch, heading, bank, pa, ha, ra;
  int v[3];
  int speed, limit;
} Mover;

void combat_forward(const CombatTables *t, int pitch, int heading, int out[3]);
void combat_cannon_direction(const CombatTables *t, int pitch, int heading, int out[3]);
int combat_cannon_step(int dt);
int combat_atan2(const CombatTables *t, int east, int north);
typedef struct { int x, y, z; int lead[3]; } Aim;
// One guided or straight step of a missile. homing: it still has a target. target: where that is,
// or NULL. Returns whether it goes on homing.
// shift: how much the bank turns it, 4; an enemy's under ECM 3.
bool combat_missile_step(const CombatTables *t, Mover *m, int start, bool homing, int dt, int tick, const Aim *target, int shift);
// The hard turn's chance change draws two random numbers, only when the turn is hard.
typedef struct { int (*random)(void *context); void *context; int level; } Jink;
void combat_steer(const CombatTables *t, Mover *a, int dt, const int point[3], int lean_shift, const Jink *jink);
void combat_jink(Mover *a, int low, int high, int level);
void combat_patrol(int x, int y, int z, int out[4][3]);
bool combat_reached(const Mover *a, const int p[3]);
bool combat_crosses(const int obj[3], const int half[3], const int cur[3], const int prev[3]);
// wreck: the strength of the shape the object turns into; has_wreck false: none.
typedef struct { int hp, score; bool destroyed; } Strike;
Strike combat_strike(int hp, int damage, int points, bool has_wreck, int wreck, bool original);

// ---- routes of a mission's vehicles, routes.c ---------------------------------------------------
enum { ROUTE_OPS = 64, ROUTES_PER_MISSION = 32, FACES = 32 };
// STEP_GO: a speed, a place, or `to` from the start. STEP_RUN: straight on at `speed` (STAND: not
// at all) for `ticks`. STEP_TURN: by `turn`, 2048 a circle. STEP_REPEAT: the steps up to STEP_NEXT
// `times` times. STEP_STRIKE: a cruise missile has reached its target. STEP_FIGHT: two sides' tanks meet (against: the type code that shoots).
typedef enum { STEP_GO, STEP_RUN, STEP_TURN, STEP_REPEAT, STEP_NEXT, STEP_FIGHT, STEP_STRIKE } RouteStep;
enum { STRUCK = -1 }; // from vehicle_advance, at STEP_STRIKE; at STEP_FIGHT the code that shoots, else 0
enum { STAND = -128, TANK = 0x54, TANK_TOO = 0x55 };
typedef struct { bool is_speed, is_place; int speed, to[2]; bool has_height; int height; RouteStep step; int ticks, turn, times, against; } RouteOp;
typedef struct { int code, count; bool chosen; RouteOp ops[ROUTE_OPS]; } Route; // chosen: one of several for its type
typedef struct { Route routes[ROUTES_PER_MISSION]; int count; } Routes;
// img: X.EXE without its header. The route of each unit type in a mission.
void routes_of(Bytes img, int mission, Routes *out);
// y down, as placed. heading: degrees from north to the east. face: the nearest of FACES ways.
typedef struct { double x, z, from[2]; int op, speed, face; double y, from_y, heading; int left, loop, times; } Vehicle;
Vehicle vehicle_start(double x, double z);
// Returns 0, or, before it has moved, the type code of the side that shoots at it now: call again to go on.
int vehicle_advance(Vehicle *v, const RouteOp *ops, int count, int dt);

// ---- a mission, mission.c -----------------------------------------------------------------------
enum { MAX_UNITS = 128, MAX_PLANES = 64 };
typedef struct { int object; const Route *route; bool turns; int faces[FACES]; } Moving;
typedef struct {
  ClassicData data; // the game's data with the mission's units in its theatre
  int theatre;
  int scatter;      // the quick mission's aircraft: 0 at the original's places, else the seed of random ones
  int scatter_count; // how many of those, 1 to MAX_AIRCRAFT
  bool from;        // the player starts not in the air as usual, but there: random ones keep off
  int from_x, from_z;
  int units_from;   // where the units start in the theatre, or -1: the quick mission
  bool aircraft;    // enemy aircraft fly
  bool placed;      // from where the group puts them
  int planes[MAX_PLANES][3], plane_count;
  int before[MAX_PLANES];   // the original's memory taken by the group's other units before each, see squadron
  bool bombers[MAX_PLANES]; // which of them are the other kind, type code 53h
  Moving moving[MAX_UNITS];
  int moving_count;
  Routes routes;
  void *own[40];    // what mission_close frees
  int own_count;
} Mission;
// group 0 is the quick mission. img: X.EXE without its header for the vehicles' routes, or NULL.
// battle: where the war's tank battle is, or NULL.
void mission_open(Mission *m, const ClassicData *data, int theatre, int group, const Bytes *img, const int battle[2]);
// The same with the routes given.
void mission_open_routes(Mission *m, const ClassicData *data, int theatre, int group, const Routes *routes, const int battle[2]);
void mission_close(Mission *m);
int mission_groups(const ClassicData *data, int theatre); // how many of the theatre's groups have units, from 1

// ---- the fight, core.c ---------------------------------------------------------------------------
enum { WEAPON_CANNON = 9, WEAPON_MAVERICK = 5, WEAPON_MRASM = 7, ROUND_SLOTS = 6, MISSILE_SLOTS = 8, BLAST_SLOTS = 8,
  MAX_OBJECTS = 2048, MAX_AIRCRAFT = 64, MAX_DECOYS = 192, MAX_INCOMING = 192 };
enum { LOAD_STORES = 99, LOAD_CANNON = 176, LOAD_CHAFF = 9, LOAD_FLARE = 9 };
enum { BLAST_HIT = 0, BLAST_CANNON = 1 };

typedef struct { bool set; int32_t x, y, z; int v[3], prev[3], expiry; bool moved; } Round;
// Where a plane came down (map units), and when. wet: in water.
typedef struct { bool set, wet; int x, z, at; } Scar;
typedef struct {
  Mover m;
  int weapon, target; // target: an object's number, -1: none
  int expiry, start, lure, prev[3], aim[3]; // lure: the decoy that drew it off, or 0; aim: 16.16
  bool grounded;
} Missile;
typedef struct { bool set; int32_t x, y, z; int kind, expiry; bool silent; } Blast;
typedef struct { int id; bool flare; int32_t x, y, z; int expiry; } Decoy;
enum { SEEKER_NONE, SEEKER_RADAR, SEEKER_INFRARED };
typedef struct { Mover m; bool homing; int decoy, aim[3], expiry, start, seeker, prev[3]; } Incoming;
typedef struct {
  Mover m;
  int route[4][3];
  int left, drops, leg, hp;
  bool bomber; // type code 53h, with a shape of its own
  bool hunted, dropped, falling, gone, attacking, firing, infrared;
  int fall[3];
  // Flown by the advanced model (ai.c): its flight, and what its pilot is about.
  bool flown, evading;
  int side, until, alert, ready; // of a turn away: which way and how long; how long in danger; when the next missile may go
  FlightState flight;
  // What is broken (breakup.c): LOST_ bits, how many missiles have hit it, and where it came down and when.
  int lost, hits;
  int rammed; // flown into by the player: not again before this
  Scar scar;
} Aircraft;
typedef struct { bool set, removed, has_y; int shape, hp, y; } Changed;
typedef struct { bool set; int shape; Vehicle v; } Moved; // shape -1: as placed

typedef enum { WARN_NONE, WARN_EJECT, WARN_INFRARED, WARN_RADAR, WARN_CLOSING, WARN_STRUCTURE, WARN_REPAIRED } Warning;

// A piece of a plane: which one (data.breaks), its place (map units, height up), its way (a second), and how it lies: the rows
// are where its right, down and nose point; it turns by `rate` radians a second round `axis` until it lies still.
enum { MAX_PIECES = 1200, SINKING = 600, FOAMING = 1500 }; // ticks: a piece fades away in water, the foam does
// gone_at: when it has sunk, 0 on land.
typedef struct { bool set, still, chip; int kind, part, gone_at; double at[3], v[3], rows[3][3], axis[3], rate; } Piece;

typedef struct {
  int theatre, clock, weapon, stores[9], cannon, chaff, flare, side;
  Round rounds[ROUND_SLOTS];
  Missile missiles[MISSILE_SLOTS];
  int missile_count, tracked; // tracked: when the last of them was still flying, or 0
  Decoy decoys[MAX_DECOYS];
  int decoy_count;
  Blast explosions[BLAST_SLOTS];
  int next;
  Changed scenery[MAX_OBJECTS]; // changed objects only
  Moved moved[MAX_OBJECTS];     // vehicles on their routes: where each is now
  int target;                   // -1: none
  bool near, launch_ready, threat, crashed, gutted;
  bool repaired; // in this step
  bool nuked;    // the cruise missile got through
  bool ecm, stealth; // E and S: jammer on, own radar off
  int level;         // how hard the enemy fights (EDC5): the pilot's rank, 1 in the quick mission
  bool far_theatre;  // Middle East or Europe: aircraft attack from farther off (378B)
  int lock_until, launch_until; // the LOK and LCH lamps stay lit until then
  int score, range, gun_ready;
  Aircraft aircraft[MAX_AIRCRAFT];
  int aircraft_count, kills, splash;
  Warning warning;
  bool has_last;
  int last[3];
  Incoming incoming[MAX_INCOMING];
  int incoming_count;
  Piece pieces[MAX_PIECES]; // the oldest go when there are more
  Scar scar;                // where the player's own plane came down
  int next_piece, chips;    // chips: the random numbers of the pieces, which nothing else depends on
  int damage, broken, fire_lamps, fire_at, blast_at, warn, seed, decoy_id;
} CombatState;

typedef struct {
  const CombatTables *t;
  const Mission *m;
  bool original_scoring, counting;
  // The shapes: the mission's scenery, the wrecks, then the aircraft.
  const Object **shapes;
  // Three parts that know nothing of each other: how the aircraft move, who flies them, and what breaks. The first two are set
  // only by combat_crew, which knows what goes together. All may change in flight.
  const FlightTables *flight; // set: they move by the advanced model; NULL: by the original's rules
  int pilots;
  bool breaks; // ours, a choice: they lose parts and leave pieces (breakup.c)
  int shape_count, air_shape, bomber_shape, first_wreck, object_count; // placed objects of the theatre
} Combat;

// Who flies the aircraft. The original's pilots (threat.c) move the aircraft's record themselves, so they go only with the
// original's motion. Ours (ai.c) only move stick and throttle, as a player does, so they need a model that takes those.
enum { PILOTS_ORIGINAL, PILOTS_OURS, PILOTS_FITTING = -1 }; // the last: the ones made for the model
bool combat_fits(bool advanced, int pilots);
// The model and the pilots. Two that do not go together: the model stays, with the pilots made for it, and it returns false.
bool combat_crew(Combat *c, const FlightTables *flight, int pilots);

void combat_init(Combat *c, const CombatTables *t, const Mission *m, bool original_scoring, bool counting);
void combat_free(Combat *c);
void combat_start(const Combat *c, CombatState *s);
// As the original (3B08, EFA1): at the lowest rank (0, 1st Lt) the arming screen is ignored, the
// plane carries 99 of everything and nothing is counted, on every mission. Above it, stores (the
// nine weapons) are what was armed, and they run out. Call instead of combat_init + combat_start.
void combat_arm(Combat *c, CombatState *s, const CombatTables *t, const Mission *m, int rank, const int stores[9]);

typedef struct { bool fire, next, chaff, flare, search, radar; } CombatControls; // presses in this frame
// One frame. flight: the flight state after its step.
void combat_advance(const Combat *c, CombatState *s, const FlightState *flight, const CombatControls *controls, int ticks);

// What combat damage does to the flight: a dead engine or a fuel leak; flying into an object ends it.
void combat_hurt(const CombatState *s, FlightState *flight, int ticks);

// ---- what is drawn ------------------------------------------------------------------------------
typedef struct { bool set; int x, y, z; } HudTarget;
typedef enum { SIGHT_GUN, SIGHT_AIR, SIGHT_CROSS } SightKind;
typedef struct CombatView {
  const CombatState *s;
  int clock, weapon, score, kills;
  int damage, broken, fire_lamps;
  bool crashed, threat, hud_dead;
  const char *message;
  bool message_yields; // to the mission's own messages: a lower place in the original's list (B248) // or NULL
  SightKind sight;
  char count[16];
  HudTarget target;
  bool ready, near, arm;
  bool ecm, stealth, lok, lch;
  int cannon, chaff, flare, range;
  Contact contacts[MAX_AIRCRAFT + MAX_INCOMING + MAX_UNITS];
  int contact_count;
} CombatView;
void combat_view(const Combat *c, const CombatState *s, CombatView *out);

// Where a thing of the theatre is now (file position), and in what shape.
typedef struct { int x, y, z, code, shape; bool gone, wreck, moving, falling; int v[3]; } Thing; // falling: shot down but still in the air, gone for all but what hits it
Thing combat_object(const Combat *c, const CombatState *s, int i);
// Destroys one without anybody scoring.
void combat_wreck(const Combat *c, CombatState *s, int i);

// ---- the enemy, threat.c ------------------------------------------------------------------------
enum { DAMAGE_CANNON_ONLY = 0x02, DAMAGE_NO_TARGET_INFO = 0x04, DAMAGE_ENGINE = 0x08, DAMAGE_FUEL_LEAK = 0x20, DAMAGE_FATAL = 0x80 };
enum { DISPLAY_RADAR = 1, DISPLAY_WEAPONS = 2, DISPLAY_MAP = 4 };
enum { AIRCRAFT_MISSILES = 2 }; // at level 1
// Sets the enemy's level, 0 to 4, at the start of a flight.
void combat_level(const Combat *c, CombatState *s, int level);
// The plane as the enemy sees it.
typedef struct { int32_t x, y, z; int flight_pitch, flight_heading, pitch, heading, bank, v[3], speed; bool outside; } Plane3;
typedef void (*Explode)(CombatState *s, int32_t x, int32_t y, int32_t z);
typedef struct { int code, x, y, z, i; bool gone; } Unit;

int combat_random(CombatState *s);
void threat_damaged(CombatState *s);
void threat_rammed(CombatState *s);   // flown into an aircraft
bool threat_repaired(CombatState *s); // the plane's check of itself; true when it brought something back
void threat_burn(CombatState *s, const Plane3 *plane, Explode explode);
// For ai.c: how near an aircraft must be to attack (squared distance / 65536), its missile leaves, the warning of its attack.
int threat_reach(const CombatState *s);
void threat_shoot(const CombatTables *t, CombatState *s, const Aircraft *a, bool infrared);
void threat_closing(CombatState *s);
// One frame of an aircraft that attacks or may start to. Returns whether it still has to fly its patrol.
bool threat_attack(const CombatTables *t, CombatState *s, Aircraft *a, const Plane3 *player, int dt, bool beat, const Jink *jink);
bool threat_threatened(const CombatState *s, const Plane3 *plane, const Unit *units, int count);
// At most one launch a frame; returns the unit that left as the missile, or NULL.
const Unit *threat_launch(const CombatTables *t, CombatState *s, const Plane3 *plane, const Unit *units, int count);
void threat_fly(const CombatTables *t, CombatState *s, const Plane3 *plane, int dt, Explode explode);
void threat_decoyed(CombatState *s, const Decoy *decoy);

// ---- the enemy's aircraft in the advanced model, ai.c and breakup.c -------------------------------
enum { LOWEST = 200 }; // units of height (4 feet each) the planes of our pilots go down to
void ai_begins(CombatState *s, int j); // a pilot of ours takes over aircraft j
// One frame of a pilot of ours: stick, throttle, brakes and missiles. Falling: nobody has the stick.
FlightControls ai_decides(const Combat *c, CombatState *s, int j, const Plane3 *player, int dt);
// One frame of an aircraft with a pilot of ours: he decides, the plane does it (planes.c).
void planes_fly(const Combat *c, CombatState *s, int j, const Plane3 *player, int dt);
// A hit on an aircraft that the advanced model flies. What it does to it: nothing to see, something breaks off, or it is
// blown to pieces in the air. down: it cannot fly any more, by its strength or for what it lost.
typedef enum { BREAK_NONE, BREAK_DOWN, BREAK_BLOWN } Broken;
Broken breakup_hit(const Combat *c, CombatState *s, Aircraft *a, bool missile, bool down);
void breakup_blown(const Combat *c, CombatState *s, const Aircraft *a);   // to pieces in the air
void breakup_crashed(const Combat *c, CombatState *s, Aircraft *a);       // on the ground: a black patch, pieces all over
void breakup_player(const Combat *c, CombatState *s, const FlightState *f, const double v[3]); // the player's, there and at that speed
void breakup_fly(const Combat *c, CombatState *s, int dt);                // the pieces

// ---- outcomes and progress, campaign.c ----------------------------------------------------------
typedef struct { int code, x, z; bool destroyed; } Tally;
// Every object of the theatre with whether the flight destroyed it, for the mission's goals.
int combat_tally(const Combat *c, const CombatState *s, Tally *out, int room);
typedef enum { GOAL_ALL, GOAL_COUNT, GOAL_AT } GoalKind;
typedef struct { GoalKind kind; int code, count, x, z; } Goal;
bool campaign_goals_met(const Goal *goals, int goal_count, const Tally *objects, int object_count);

enum { MISSIONS = 98, STAGES = 20, AWARDS = 6, OFFERED_MAX = 10, RANKS = 5 };
typedef struct { int from, to, need; } Stage;
typedef struct { Stage stages[STAGES]; int stage_count; } Theatre_;
typedef struct {
  Theatre_ theatres[THEATRE_COUNT];
  struct { bool exists; int level, value; } missions[MISSIONS]; // value: of its goals, in the score
  int rank_factor[5];               // of that value
  int enemy_bases[THEATRE_COUNT];   // a bit for each base
} Campaign;
typedef struct {
  int stage[THEATRE_COUNT];
  int gain[THEATRE_COUNT]; // how far the front has moved from where it began: above 0 the war is being won
  int news[THEATRE_COUNT]; // which of the war's reports is out
  int done[MISSIONS], done_count;
  int completed, kills, score;
  int awards[AWARDS], award_count; // 0 the Purple Heart, 1-5 one for each war update got through
  int service, luck; // the original's EDD6 and EDD7: used up, the pilot is court-martialled or killed
  bool barred;       // ours: flew with the launcher's Extras, so never among the best pilots
} Progress;
enum { SERVICE_START = 8, LUCK_START = 6 };
typedef enum {
  ENDING_LANDED, ENDING_CRASHED, ENDING_EJECTED,
  ENDING_FORCED_OUT, // ejected from a damaged plane
  ENDING_COLLIDED, ENDING_DAMAGED,
  ENDING_NUKED,      // the cruise missile got through
  ENDING_NOT_FLOWN,  // crashed before leaving the ground
  ENDING_DEFECTED,   // landed on a base of the enemy's
  ENDING_NO_LANDING  // ended in the air, with the mission done
} Ending;
// id: the mission, or 0 for the quick one. chance: the original's throw of 0 to 255.
typedef struct { int theatre, id, score, kills; bool success; Ending ending; int chance;
  bool extras; // ours: flown with one of the launcher's Extras on, so it earns no score
  bool god;    // ours: a pilot killed by the cruise missile may try again
} FlightResult;
// What the original says of a flight: which of its outcome lines, then what became of the pilot.
enum { OUTCOME_LINES = 17 };
typedef struct { int line; bool killed, spared, warned, court, closed; } Verdict;

// Mission numbers of a theatre's war stage that a pilot of this rank is offered.
int campaign_offered(const Campaign *c, int theatre, const Progress *p, int rank, int out[OFFERED_MAX]);
// Whether enough of the stage's missions are done for the war's next day; and going on to it.
bool campaign_may_go_on(const Campaign *c, int theatre, const Progress *p, int rank);
bool campaign_done(const Progress *p, int id);
// Whether a pilot who opens the list of missions goes up a rank first: otherwise the war could not go on for him.
bool campaign_promotes(const Campaign *c, int theatre, const Progress *p, int rank);
void campaign_go_on(const Campaign *c, int theatre, Progress *p, int rank);
enum { FRONTS = 15, FRONT_START = 7 };
int campaign_front(const Progress *p, int theatre); // 0 to FRONTS - 1, EDE8h
// Records a mission flown by a pilot of this rank.
Verdict campaign_record(const Campaign *c, Progress *p, const FlightResult *r, int rank);
int campaign_flight_points(int score); // what a flight's own score adds to the pilot's
int campaign_outcome_line(const FlightResult *r);
// Stored progress may be old or damaged.
void campaign_check(Progress *p);

#endif
