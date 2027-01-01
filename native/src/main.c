// OpenRetal: the window, the keys, the menu, the flight and the fight, in the original
// picture or the enhanced ones; Follows tools/trial/classic-page.html.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assist.h"
#include "combat/combat.h"
#include "files.h"
#include "flight.h"
#include "flight_advanced.h"
#include "gl/gfx.h"
#include "highres/shared.h"
#include "hint.h"
#include "jsmath.h"
#include "launcher/window.h"
#include "menu/front.h"
#include "sound/audio.h"
#include "stick.h"
#include "views.h"
#include "sound/watch.h"
#include "menubar.h"
#include "pace.h"
#include "picture.h"
#include "replaced.h"
#include "scale.h"

// The simulation runs in steps of 2 ticks (1/50 s); pictures are drawn between the last two
// states. The original flight steps at about the frame rate of the original in DOSBox (40 a
// second), turns once a step and draws no pictures in between.
enum { TICKS = 2, STEP_MS = 10 * TICKS, CATCH_UP_MS = 250 };
// The original's wind: clouds drift by this many units a second.
static const double WIND_WEST = 130, WIND_SOUTH = 177;
// Ejecting: units a second the pilot comes down; and of the plane left behind.
static const double FALL = 55, DROP = 30, TERMINAL = 500, DIVE = 100;

// Weapon keys: ticks between shots while Space is held, and before the first.
enum { REPEAT = 10, FIRST_REPEAT = 25 };
typedef enum { PRESS_FIRE, PRESS_NEXT, PRESS_CHAFF, PRESS_FLARE, PRESS_SEARCH, PRESS_RADAR, PRESS_KINDS } Press;
// An enhanced picture's enemy fades out on leaving the war zone, and in on coming back, over this.
static const double FADE = 750;
enum { GEAR_TICKS = 160 }; // the landing gear takes this long to come out or go in; ours, the original has no movement
// The outcome screen takes over this long after the flight ends.
enum { OUTCOME_MS = 2000 };
// How long the panel says so when the mission's goals are met, and then to go back (F27C, F284); how often
// they are looked at.
enum { WELL_DONE_TICKS = 400, GO_BACK_TICKS = 30000, GOALS_TICKS = 64 };
enum { HINT_TICKS = 500 }; // the mission hint shows for 5 seconds
enum { ARMED_TICKS = 256 }; // then the ejection stands down by itself (A12A, 9E5F)

typedef struct { Body body; double vx, vz, vy; } Plane;

typedef struct {
  int theatre;
  bool runway, original_flight;
  bool vanilla_flight; // this flight has nothing of ours (SET_VANILLA)
  FlightState before, now;
  Blackout blackout;
  FlightEvent events[16];
  int event_count;
  bool blank; // P pressed again while paused: a black screen
  int armed_at;    // ticks_flown when Esc armed the ejection
  bool odd, paused, arming, chute, plane_flying, wrecked;
  int wreck_clock;
  double chute_altitude, waiting, clock; // ms not yet simulated; seconds flown
  int ticks_flown;
  int gear_ticks; // how far the landing gear is out, to GEAR_TICKS
  Plane plane;
  int picture;  // PICTURE_IDS; Tab goes round
  int look;     // of the random picture: a new one for each flight
  Preset chosen; // what the command line sets for every picture; -1 where it does not
  int group;     // of the mission; 0 is the quick one
  bool menu, quit; // the menu bar is shown; Quit was chosen in it
  // The original's menus: whether the game has them (not when started straight into a flight),
  // whether they are on the screen, and the flight they sent us on.
  bool menus, in_menu;
  const char *question; // waiting for an answer, or NULL
  int asked_for;        // what yes does: an id of the menu bar
  Fly fly;
  // The launcher's choices, kept when it was shown; what the command line set stays over them.
  bool launched, keep; // keep: they came from the player's file and go back to it
  Settings settings;
  Preset asked;
  int asked_clouds_shadows;
  bool asked_edges, asked_plane_shadows;
  // The free camera (O): ours. It goes along with the plane;
  // the flight goes on.
  struct { bool on; double east, up, north, heading, pitch; } camera;
  Views views; // the original's, F1-F9
  bool hud_off; // H
  uint8_t page[3]; // 1, 2, 3
  bool target_camera; // parked: camera.c
  bool god, ammo; // the Extras (assist.h)
  bool extras;    // one of them was on in this flight: no score
  char hint[200]; // the mission's targets, shown until hint_until in ticks flown
  int hint_until;
  bool no_clutter, classic_clutter, classic_gear;
  bool edges, plane_shadows, tinted_shadows; // experiments: the edge treatment and plane shadows, from the menu
  int cloud_shadows;         // of the clouds: -1 as the picture has it, or 0 or 1
  int presses[PRESS_KINDS], trigger;
  int done_at;  // when the mission's goals were met, in ticks flown; 0 not yet (then it stays so)
  bool plain_water;
  bool flown;      // it has left the ground
  bool no_landing; // the mission was ended in the air
  double ended_ms, enemy_shade; // since the flight ended; how much of the enemy shows, 1 is all
  double lever, pushed; // the joystick's throttle where it was last, less than 0 for not known; what its triggers still owe
} Game_;

// The three of Enhanced+ are what "random" draws from (LOOKS).
enum { RANDOM_FIRST = 1, RANDOM_COUNT = 3 };
static void draw_look(Game_ *g) { g->look = RANDOM_FIRST + SDL_rand(RANDOM_COUNT); }
static bool is_random(const Game_ *g) { return !strcmp(PICTURE_IDS[g->picture], "random"); }

// The picture's settings (src/menu/menu.js): its preset, and over it what was asked for. The
// original has no soft things to switch.
static bool original_steps(const Game_ *g);
static Preset settings_of(const Game_ *g) {
  Preset s = PRESETS[g->picture];
  const Preset *c = &g->chosen;
  if (c->full >= 0) s.full = c->full;
  if (c->unlimited >= 0) s.unlimited = c->unlimited;
  if (c->turn >= 0) s.turn = c->turn;
  if (g->picture) {
    if (c->shadows >= 0) s.shadows = c->shadows;
    if (c->shallows >= 0) s.shallows = c->shallows;
    if (c->ground >= 0) s.ground = c->ground;
    if (c->clouds >= 0) s.clouds = c->clouds;
  }
  if (original_steps(g)) s.turn = 0;
  return s;
}

// The original's picture with nothing of ours (SET_VANILLA): the settings that add something do not count.
static bool vanilla(const Game_ *g) { return g->launched && !g->picture && g->settings.value[SET_VANILLA]; }
// How the plane flies and the enemy fights stays through a flight: Tab changes only the picture. (The menu changes it at once.)
static int set_of(const Game_ *g, int key) { return g->vanilla_flight && settings_original(key) >= 0 ? settings_original(key) : g->settings.value[key]; }
static bool original_steps(const Game_ *g) { return g->original_flight || g->vanilla_flight; }

// A picture takes the settings the launcher has for its look.
static void apply_look(Game_ *g) {
  if (!g->launched) return;
  const LookSettings s = settings_look(&g->settings, g->picture);
  const Preset *a = &g->asked;
  g->chosen = (Preset){ a->full >= 0 ? a->full : s.full, a->unlimited >= 0 ? a->unlimited : s.unlimited,
    a->shadows >= 0 ? a->shadows : s.shadows, a->shallows >= 0 ? a->shallows : s.shallows,
    a->ground >= 0 ? a->ground : s.ground, a->clouds >= 0 ? a->clouds : s.clouds, a->turn >= 0 ? a->turn : s.turn };
  g->cloud_shadows = g->asked_clouds_shadows >= 0 ? g->asked_clouds_shadows : s.cloud_shadows;
  g->edges = g->asked_edges || s.edges;
  g->plane_shadows = g->asked_plane_shadows || s.plane_shadows;
  g->plain_water = !s.water;
  g->no_clutter = !s.clutter;
  g->classic_clutter = s.clutter == 1;
  g->classic_gear = !s.gear;
}

// Soft shadows of the clouds, part of every enhanced picture but the sunset ride, whose low sun
// lights the clouds from the side (owner, 2026-12-29).
static bool cloud_shadows_of(const Game_ *g) {
  if (!g->picture) return false;
  if (g->cloud_shadows >= 0) return g->cloud_shadows != 0;
  return strcmp(PICTURE_IDS[g->picture], "evening") != 0;
}

static GfxOptions options_of(const Game_ *g) {
  const Preset s = settings_of(g);
  return (GfxOptions){ .look = is_random(g) ? g->look : g->picture - 1, .full = s.full, .shadows = s.shadows,
    .shallows = s.shallows, .ground = s.ground, .clouds = s.clouds, .time = g->clock, .plain_water = g->plain_water,
    .smooth = g->edges, .corners = g->edges, .edge_lines = g->edges, .cloud_shadows = cloud_shadows_of(g), .tinted_shadows = g->tinted_shadows };
}

static const char *picture_name(const Game_ *g) {
  if (!g->picture) return settings_of(g).full ? "Original, full resolution" : "Original";
  return is_random(g) ? LOOKS[g->look].name : LOOKS[g->picture - 1].name;
}

static ClassicData data;
static FlightTables tables;

// The fight: the game's tables, the mission as data with its units in, and what happens in it.
static CombatTables combat_tables;
static Bytes exe_image; // X.EXE without its header, for the vehicles' routes
static Mission mission;
static Combat combat;
static CombatState fight;
static CombatView view; // of fight, taken for each picture

static const char *const ENDINGS[] = { "",
  "Crashed: you touched the ground away from a runway.", "Crashed: the wings were not level on the ground.",
  "Crashed: the nose was too high or too low on the ground.", "Crashed: you touched down too slowly.",
  "Crashed: the landing gear was not down.", "Damaged: brakes on with the engine at full.", "Damaged: too fast on the ground.",
  "Crashed: you flew into an object." };

static Game game;          // the player's files
static Sound *sound;       // NULL: no sound, and every call does nothing
static SoundWatch watch;   // of the flight
static int song = -1;      // that plays

static void report(void *context, const SoundEvent *event) { sound_event(context, event); }

// What is to be heard of the flight as it stands.
static void hear(const Game_ *g, const CombatControls *controls) {
  if (!sound) return;
  SoundFrame frame;
  sound_watch(&watch, &fight, &g->now, controls, g->chute, g->camera.on || view_outside(g->views.kind) ? HEARD_OUTSIDE : HEARD_COCKPIT,
              report, sound, &frame);
  sound_frame(sound, &frame);
}

// The original's songs on its screens (docs/sound.md, "Songs").
static void play_music(const Game_ *g) {
  static int loudness;
  const MenuScreen screen = front_state()->screen;
  const int want = g->in_menu ? menu_song(screen, song) : -1, level = SDL_max(menu_loudness(screen), loudness);
  if (want >= 0 && level != loudness) sound_loudness(sound, level);
  if (want >= 0) loudness = want == 0 ? 0 : level; // it only rises, once the logo is gone
  if (want == song) return;
  song = want;
  sound_music(sound, want);
}

// The launcher's mission hint: what is left to destroy, and where.
static void show_hint(Game_ *g) {
  if (!set_of(g, SET_HINTS) || !g->fly.mission || !g->menus) return;
  const MissionText *text = front_mission(g->fly.mission);
  const Pose p = flight_pose(&g->now);
  Bases bases = { .count = front_base_count(g->theatre) };
  for (int r = 0; r < bases.count; r++) {
    bases.at[r].x = (int16_t)tables.runways[g->theatre][r].x;
    bases.at[r].z = (int16_t)tables.runways[g->theatre][r].z;
    bases.at[r].enemy = front_enemy_base(g->theatre, r);
  }
  if (mission_hint(&combat, &fight, text->goals, text->goal_count, &bases, p.x, p.z, g->hint, sizeof g->hint)) g->hint_until = g->ticks_flown + HINT_TICKS;
}

static bool zulu_ammo(const Game_ *g) { return mission.scatter && !g->group && g->settings.value[SET_ZULU_AMMO]; }

static void restart(Game_ *g) {
  sound_quiet(sound);
  memset(&watch, 0, sizeof watch);
  g->arming = g->chute = g->paused = g->blank = g->plane_flying = g->wrecked = false;
  g->event_count = 0;
  g->waiting = 0;
  draw_look(g);
  classic_choose_plane(&data, g->fly.plane);
  g->vanilla_flight = vanilla(g);
  // Zulu Alert at random places may begin on the ground, at the theatre's first base.
  const bool scatter = g->launched && set_of(g, SET_SCATTER), ground = g->runway || (scatter && !g->fly.mission && !g->group && set_of(g, SET_GROUND));
  g->now = flight_start(&tables, ground, g->theatre, g->fly.runway ? g->fly.base : -1);
  g->now.plane = g->fly.plane;
  g->before = g->now;
  g->blackout = (Blackout){ 0 };
  memset(g->presses, 0, sizeof g->presses);
  memset(g->page, 0, sizeof g->page);
  g->trigger = 0;
  g->ended_ms = 0;
  g->done_at = 0;
  g->no_landing = g->extras = false;
  g->hint_until = 0;
  g->gear_ticks = ground ? GEAR_TICKS : 0;
  g->flown = !ground;
  combat_free(&combat); // its shapes are the mission's
  mission_close(&mission);
  mission_open(&mission, &data, g->theatre, g->group, &exe_image, g->fly.battle);
  if (scatter) {
    mission.from = true;
    mission.from_x = g->now.x, mission.from_z = g->now.z;
    mission.scatter = 1 + (int)(SDL_GetTicks() % 65000); // other places each time
    mission.scatter_count = g->settings.value[SET_ENEMIES] + 1;
  }
  play_music(g); // the menu's song stops before the flight's first sound
  // Without menus the pilot is a 1st Lt, who carries everything.
  const int rank = g->menus ? front_state()->rank : 0;
  combat_arm(&combat, &fight, &combat_tables, &mission, rank, rank > 0 && g->fly.mission ? g->fly.stores : NULL);
  combat_level(&combat, &fight, g->menus && g->fly.mission ? rank : 1);
  show_hint(g);
}

// The menu sends the plane off.
static void take_off(Game_ *g, Fly fly) {
  g->fly = fly;
  g->theatre = fly.theatre;
  g->group = fly.group;
  g->runway = fly.runway;
  g->in_menu = g->camera.on = false;
  g->views = VIEWS_START;
  restart(g);
}

static bool goals_met(const Game_ *g) {
  static Tally tally[MAX_OBJECTS];
  if (!g->fly.mission) return false;
  const MissionText *text = front_mission(g->fly.mission);
  return campaign_goals_met(text->goals, text->goal_count, tally, combat_tally(&combat, &fight, tally, MAX_OBJECTS));
}

// Which base the plane stands on, -1 none.
static int base_under(const FlightState *f) {
  for (int r = 0; r < 5; r++) {
    const int dx = (int16_t)(uint16_t)(f->x - tables.runways[f->theatre][r].x), dz = (int16_t)(uint16_t)(f->z - tables.runways[f->theatre][r].z);
    if (abs(dx) <= 150 && dz >= -2550 && dz <= 50) return r;
  }
  return -1;
}

static Ending ending_of(const Game_ *g) {
  if (g->no_landing) return ENDING_NO_LANDING;
  if (g->chute) return fight.damage ? ENDING_FORCED_OUT : ENDING_EJECTED;
  if (!g->now.ending) return front_enemy_base(g->theatre, base_under(&g->now)) ? ENDING_DEFECTED : ENDING_LANDED;
  if (g->now.reason == REASON_NUKED) return ENDING_NUKED;
  if (g->now.reason == REASON_OBJECT) return ENDING_COLLIDED;
  if (g->now.reason == REASON_BRAKE || g->now.reason == REASON_OVERSPEED) return ENDING_DAMAGED;
  return g->flown ? ENDING_CRASHED : ENDING_NOT_FLOWN;
}

// Out of the flight, to its debriefing.
static void land(Game_ *g) {
  combat_view(&combat, &fight, &view);
  const FlightResult result = { .id = g->fly.mission, .score = view.score, .kills = view.kills,
    .success = g->done_at || goals_met(g), .ending = ending_of(g), .chance = combat_random(&fight), .extras = g->extras, .god = g->god };
  front_debrief(&result);
  g->fly.mission = 0;
  g->in_menu = true;
  g->camera.on = false;
  sound_quiet(sound);
}

// The cockpit's font has no question mark or comma. Questions are drawn in the picture: over a full screen, Windows' own box can be there unseen, with the keys.
// What the menu bar's lines and the questions do. A setting's line has the id of the key and the value it would get.
enum { ID_RESTART = 1, ID_PAUSE, ID_QUIT, ID_FULLSCREEN, ID_SETTING = 1000, ID_VALUES = 100, MENU_ITEMS = 96 };
static void ask(Game_ *g, const char *question, int choice) { g->question = question; g->asked_for = choice; }

static void menu_input(Game_ *g, MenuKey key) {
  const Fly fly = front_press(key);
  if (fly.fly) take_off(g, fly);
  if (fly.quit) g->quit = true;
}

static bool standing(const Game_ *g) {
  const Pose p = flight_pose(&g->now);
  return !g->now.ending && !g->chute && p.speed == 0 && p.altitude <= 30; // a runway is at 20
}

// As the original (9662): the lowest rank may end a mission in the air once it is done, with no fuel leak,
// sound landing gear and nobody after the plane.
static bool may_skip_landing(const Game_ *g) {
  if (!g->fly.mission || !g->done_at || front_state()->rank || g->now.ending || g->chute || g->now.alt <= 20) return false;
  if ((fight.damage & DAMAGE_FUEL_LEAK) || (g->now.devices >> 8 & 1) || fight.incoming_count) return false;
  for (int i = 0; i < fight.aircraft_count; i++) {
    const Aircraft *a = &fight.aircraft[i];
    if (a->attacking && !a->gone && !a->falling) return false;
  }
  return true;
}

// Out of a flight with Esc while standing on the ground; one that ended leaves by itself.
static bool leaving(Game_ *g, SDL_Scancode code) {
  if (!g->menus) return false;
  if (code != SDL_SCANCODE_ESCAPE || g->arming || !standing(g)) return false;
  land(g);
  return true;
}

static void set_title(SDL_Window *window, const Game_ *g) {
  char title[256];
  const char *end = !g->now.ending ? NULL : g->chute ? "You ejected; the plane is lost." : ENDINGS[g->now.reason];
  if (g->in_menu) { SDL_SetWindowTitle(window, "OpenRetal"); return; }
  char what[320] = "quick mission";
  if (g->group) snprintf(what, sizeof what, "ground units %d", g->group);
  if (g->god) strcat(what, ", god mode");
  if (g->ammo) strcat(what, ", unlimited ammo");
  if (g->edges) strcat(what, ", edge treatment");
  if (g->plane_shadows) strcat(what, ", plane shadows");
  if (g->camera.on) strcat(what, ", free camera (drag to look, number pad to move)");
  if (g->tinted_shadows) strcat(what, ", coloured shadows");
  // Say why an option shows nothing.
  if (!g->picture && g->edges) strcat(what, " (more in the enhanced pictures: press Tab)");
  if (g->edges && !settings_of(g).full) strcat(what, " (edges are smoothed at full resolution only: the ` key)");
  snprintf(title, sizeof title, "OpenRetal: %s, %s, %s%s%s%s", THEATRE_NAMES[g->theatre], what, picture_name(g),
    end ? "  -  " : g->paused ? "  -  Paused (P)" : "", end ? end : "", end ? "  (F10: Game, Restart)" : "");
  SDL_SetWindowTitle(window, title);
}

// The plane flies on without its pilot, at the speed and heading it had, nose dropping and
// rolling, until it meets the ground.
static void fall(Plane *p, double dt) {
  p->vy = fmax(-TERMINAL, p->vy - DROP * dt);
  p->body.x += p->vx * dt;
  p->body.z += p->vz * dt;
  p->body.altitude = fmax(0, p->body.altitude + p->vy * dt);
  p->body.pitch = atan2(p->vy, js_hypot2(p->vx, p->vz)) * 180 / JS_PI;
  p->body.bank += 40 * dt;
}

static void eject(Game_ *g) {
  const Pose from = flight_pose(&g->before), at = flight_pose(&g->now);
  const double per = 1000.0 / STEP_MS;
  g->before = g->now; // the flight stops here: nothing to draw between
  const double vx = (at.x - from.x) * per, vz = (at.z - from.z) * per;
  g->plane = (Plane){ { at.x, at.z, at.altitude - 15, at.heading, at.pitch, at.bank }, vx, vz,
    js_hypot2(vx, vz) * tan(at.pitch * JS_PI / 180) - DIVE };
  g->chute_altitude = at.altitude;
  g->chute = g->plane_flying = true;
}

// What the player is doing, whatever it comes from. Roll (+ right) and pitch (+ nose up, pulling) are amounts
// from -1 to 1; a key gives the whole amount. more: Ctrl, the stronger command; fire: held; stick: the joystick.
typedef struct { double roll, pitch; bool more, fire; StickState stick; } Actions;

static Actions read_actions(void) {
  const bool *keys = SDL_GetKeyboardState(NULL);
  return (Actions){ keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT], keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP],
    keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL], keys[SDL_SCANCODE_SPACE], stick_read() };
}

// The original's outcome screen.
static Outcome outcome_of(const Game_ *g) {
  if (g->chute) return OUTCOME_EJECTED;
  if (g->now.reason == REASON_NUKED) return OUTCOME_NUKED;
  if (g->now.reason == REASON_OBJECT) return OUTCOME_OBJECT;
  return g->now.reason >= REASON_RUNWAY && g->now.reason <= REASON_GEAR ? OUTCOME_CRASHED : OUTCOME_DAMAGED;
}

static void simulate(Game_ *g, double ms, Actions act) {
  combat_crew(&combat, set_of(g, SET_MODEL) ? &tables : NULL, PILOTS_FITTING); // one flight model for all planes
  combat.breaks = set_of(g, SET_DAMAGE);
  g->waiting += ms;
  while (g->waiting >= STEP_MS && !g->now.ending) {
    const int ticks = original_steps(g) ? ((g->odd = !g->odd) ? 3 : 2) : TICKS, step = 10 * ticks;
    g->ticks_flown += ticks;
    const int moved = g->classic_gear ? GEAR_TICKS : ticks; // at once in the original
    g->gear_ticks = SDL_clamp(g->gear_ticks + (flight_pose(&g->now).gear ? moved : -moved), 0, GEAR_TICKS);
    // Under the parachute there is 1 g.
    (set_of(g, SET_MODEL) ? flight_strain : flight_blackout)(&g->blackout, g->chute ? 10 : (int8_t)g->now.g, g->ticks_flown / 2 - (g->ticks_flown - ticks) / 2);
    if (g->arming && g->ticks_flown - g->armed_at > ARMED_TICKS) g->arming = false;
    if (g->chute) {
      g->event_count = 0;
      memset(g->presses, 0, sizeof g->presses);
      const CombatControls none = { 0 };
      // The others fly on, and what burns is the plane, where it is now: the original's fire (42CC) stays on it.
      FlightState left = g->now;
      const int x = (int)lround(g->plane.body.x), z = (int)lround(g->plane.body.z);
      left.x = x & 0xffff, left.z = z & 0xffff, left.xLo = left.zLo = left.altFrac = 0;
      left.xExt = (x >> 16) & 0xff, left.zExt = (z >> 16) & 0xff;
      left.alt = (int)fmax(0, g->plane.body.altitude);
      combat_advance(&combat, &fight, &left, &none, ticks);
      g->chute_altitude = fmax(0, g->chute_altitude - FALL * step / 1000);
      if (g->plane_flying) {
        fall(&g->plane, step / 1000.0);
        if (g->plane.body.altitude <= 0) { // it comes down and explodes
          g->plane_flying = false;
          g->wrecked = true;
          g->wreck_clock = fight.clock;
          if (combat.breaks) {
            left.plane = g->fly.plane == 1 ? PLANE_F29 : PLANE_F22;
            left.alt = 2;
            left.pitch = (int)lround(g->plane.body.pitch * 65536 / 360) & 0xffff;
            left.heading = (int)lround(-g->plane.body.heading * 65536 / 360) & 0xffff;
            left.bank = (int)lround(-g->plane.body.bank * 65536 / 360) & 0xffff;
            breakup_player(&combat, &fight, &left, (const double[3]){ g->plane.vx, g->plane.vy, g->plane.vz });
          }
          fight.blast_at = INT_MAX; // nothing is left to burn
          const Body *at = &g->plane.body;
          sound_event(sound, &(SoundEvent){ .kind = SOUND_PLAYER_BLOWN, .x = (int)at->x, .z = (int)at->z });
        }
      }
      if (g->chute_altitude <= 0) g->now.ending = 1;
      hear(g, &none);
      g->waiting -= step;
      continue;
    }
    // The classic flight takes keys, held or not, and a joystick in its own way; the advanced one how far.
    const double roll = stick_centred(act.stick.roll), pitch = stick_centred(act.stick.pitch);
    const FlightControls controls = {
      .left = act.roll < 0, .right = act.roll > 0, .up = act.pitch < 0, .down = act.pitch > 0, .shift = act.more,
      .stick = true, .roll = roll != 0 ? roll : act.roll, .pitch = pitch != 0 ? pitch : act.pitch,
      .joystick = act.stick.there, .joy_roll = act.stick.roll, .joy_pitch = act.stick.pitch,
      .events = g->events, .event_count = g->event_count };
    g->before = g->now;
    if (set_of(g, SET_MODEL)) g->now = flight_advance_advanced(&tables, &g->now, &controls, ticks, settings_of(g).turn);
    else {
      g->now.air = (FlightAir){ 0 }; // the model may be changed in the air
      g->now = flight_advance(&tables, &g->now, &controls, ticks, settings_of(g).turn);
    }
    g->event_count = 0;
    bool pressed[PRESS_KINDS];
    for (int i = 0; i < PRESS_KINDS; i++) if ((pressed[i] = g->presses[i] > 0)) g->presses[i]--; // one of each a step
    bool fire = pressed[PRESS_FIRE];
    CombatControls weapons = { 0 };
    // In the original a button held down fires once (9E82).
    if ((act.fire || (act.stick.fire && !g->vanilla_flight)) && (g->trigger -= ticks) <= 0) fire = true;
    if (fire) g->trigger = pressed[PRESS_FIRE] ? FIRST_REPEAT : REPEAT;
    if (!g->now.ending) {
      weapons = (CombatControls){ fire, pressed[PRESS_NEXT], pressed[PRESS_CHAFF], pressed[PRESS_FLARE],
        pressed[PRESS_SEARCH], pressed[PRESS_RADAR] };
      combat_advance(&combat, &fight, &g->now, &weapons, ticks);
      assist_fight(&fight, g->god, g->ammo || zulu_ammo(g));
      combat_hurt(&fight, &g->now, ticks);
      if (fight.repaired) sound_event(sound, &(SoundEvent){ .kind = SOUND_BEEP }); // B2DB
    }
    if (g->god || g->ammo || (g->fly.mission && g->settings.value[SET_UNLOCK])) g->extras = true;
    if (g->god && g->now.ending && g->now.reason == REASON_RUNWAY) {
      snprintf(g->hint, sizeof g->hint, "GOD MODE: NOT ON A RUNWAY, BACK INTO THE AIR");
      g->hint_until = g->ticks_flown + HINT_TICKS;
    }
    if (g->god) assist_flight(&g->now, &g->before);
    if (g->now.alt > 20) g->flown = true; // 953D
    if (!g->done_at && g->ticks_flown / GOALS_TICKS != (g->ticks_flown - ticks) / GOALS_TICKS && goals_met(g)) {
      g->done_at = g->ticks_flown;
      sound_event(sound, &(SoundEvent){ .kind = SOUND_BEEP }); // with the panel's message (F289)
    }
    hear(g, &weapons);
    g->waiting -= step;
  }
}

static double turn_by(double d) { return fmod(fmod(d + 180, 360) + 360, 360) - 180; }

// The pose a part t of the way from a to b.
static Pose between(Pose a, Pose b, double t) {
  // Passing the vertical flips heading and bank at once; do not sweep through it.
  if (fabs(turn_by(b.heading - a.heading)) > 90) return b;
  Pose p = b;
  p.x = a.x + (b.x - a.x) * t;
  p.z = a.z + (b.z - a.z) * t;
  p.altitude = a.altitude + (b.altitude - a.altitude) * t;
  p.heading = fmod(a.heading + turn_by(b.heading - a.heading) * t + 360, 360);
  p.pitch = a.pitch + turn_by(b.pitch - a.pitch) * t;
  p.bank = turn_by(a.bank + turn_by(b.bank - a.bank) * t);
  return p;
}

// How far the plane is into a cloud, 0 to 1: from the nearest one's middle, where the picture has it (visible.c).
static double in_cloud(const Game_ *g, const Pose *p) {
  enum { WIDE = 1500, HIGH = 400 };
  const Placement3 *place = &data.world.theatres[g->theatre];
  double most = 0;
  for (int i = 0; i < place->cloud_count; i++) {
    const double x = place->clouds[i][0] - WIND_WEST * g->clock - (p->x - 32768), z = place->clouds[i][2] - WIND_SOUTH * g->clock - (p->z - 32768);
    const double y = place->clouds[i][1] + p->altitude; // theirs is down
    most = fmax(most, 1 - sqrt((x * x + z * z) / (WIDE * WIDE) + y * y / (HIGH * HIGH)));
  }
  return most;
}

// The pose for the picture: the advanced flight's rough air shakes it.
static Pose shaken(const Game_ *g, const FlightState *s) {
  Pose p = flight_pose(s);
  if (!set_of(g, SET_MODEL) || g->chute) return p;
  const Bumps b = flight_bumps(s, in_cloud(g, &p));
  p.bank += b.bank; p.pitch += b.pitch; p.heading += b.heading;
  return p;
}

static Scene scene_of(const Game_ *g) {
  const Pose p = g->now.ending ? flight_pose(&g->now)
    : between(shaken(g, &g->before), shaken(g, &g->now), original_steps(g) ? 1 : fmin(1, g->waiting / STEP_MS));
  Scene s = {
    .theatre = p.theatre, .eye = { p.x, p.z, p.altitude, p.heading, p.pitch, p.bank }, .speed = p.speed, .g = p.g,
    .throttle = p.throttle, .fuel = p.fuel, .fuel_left = p.fuel_left, .stall = p.stall, .gear = p.gear, .gear_out = (g->gear_ticks * GEAR_STEPS + GEAR_TICKS - 1) / GEAR_TICKS, .flaps = p.flaps,
    .brakes = p.brakes, .autopilot = p.autopilot, .wind_west = WIND_WEST * g->clock, .wind_south = WIND_SOUTH * g->clock,
    .unlimited = settings_of(g).unlimited, .eject_armed = g->arming, .clock = g->ticks_flown,
    .plane_shadows = g->plane_shadows, .no_clutter = g->no_clutter, .classic_clutter = g->classic_clutter, .hud_off = g->hud_off, .page = { g->page[0], g->page[1], g->page[2] }, .target_camera = g->target_camera, .combat = &view, .enemy_fade = 1 - g->enemy_shade };
  combat_view(&combat, &fight, &view);
  // What the original says of the mission, on the panel and on the glass.
  const Texts *text = &mission.data.text;
  if (g->menus && g->fly.mission && standing(g)) s.advice = g->done_at ? text->end : text->quit;
  if (g->ticks_flown < g->hint_until) s.hint = g->hint;
  s.question = g->question;
  if (g->done_at) {
    const int since = g->ticks_flown - g->done_at;
    s.message = since < WELL_DONE_TICKS ? text->done : text->no_landing[0] && may_skip_landing(g) ? text->no_landing : since < GO_BACK_TICKS ? text->go_back : NULL;
  }
  if (g->chute) {
    s.eye.altitude = g->chute_altitude;
    s.eye.pitch = s.eye.bank = 0;
    s.ejected = true;
    s.has_abandoned = g->plane_flying;
    s.abandoned = g->plane.body;
    s.has_wreck = g->wrecked;
    s.wreck_x = g->plane.body.x;
    s.wreck_z = g->plane.body.z;
    s.wreck_clock = g->wreck_clock;
  }
  if (!g->camera.on && !g->chute) views_apply(&g->views, &s);
  if (g->camera.on && !g->chute) {
    s.external = true;
    s.plane = s.eye;
    s.eye = (Body){ s.plane.x + g->camera.east, s.plane.z + g->camera.north, fmax(2, s.plane.altitude + g->camera.up),
      g->camera.heading, g->camera.pitch, 0 };
  }
  return s;
}

#define RADIANS (3.14159265358979323846 / 180)

static void click(void) { sound_event(sound, &(SoundEvent){ .kind = SOUND_VIEW }); }
static void view_click(const Game_ *g) { if (!set_of(g, SET_VIEW_SOUND)) click(); } // the original's other switches keep theirs

// On: behind the plane and a little above it, looking the way it flies.
static void camera_toggle(Game_ *g) {
  g->camera.on = !g->camera.on;
  view_click(g);
  if (!g->camera.on) return;
  const double h = flight_pose(&g->now).heading;
  g->camera.heading = h;
  g->camera.pitch = -12;
  g->camera.east = -220 * sin(h * RADIANS);
  g->camera.north = -220 * cos(h * RADIANS);
  g->camera.up = 55;
}

// forward, right and up in units, along the way the camera looks (level for right and up).
static void camera_shift(Game_ *g, double forward, double right, double up) {
  const double h = g->camera.heading * RADIANS, p = g->camera.pitch * RADIANS;
  g->camera.east += forward * cos(p) * sin(h) + right * cos(h);
  g->camera.north += forward * cos(p) * cos(h) - right * sin(h);
  g->camera.up += forward * sin(p) + up;
}

static void camera_look(Game_ *g, double heading, double pitch) {
  g->camera.heading = fmod(g->camera.heading + heading + 360, 360);
  g->camera.pitch = fmax(-89, fmin(89, g->camera.pitch + pitch));
}

// The number pad, free of the original's keys: 8 2 4 6 move it, 9 and 3 raise and lower it, 0 faster.
static void camera_move(Game_ *g, double ms) {
  if (!g->camera.on) return;
  const bool *k = SDL_GetKeyboardState(NULL);
  if (SDL_GetModState() & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) return;
  const double step = fmin(100, ms) / 1000 * (k[SDL_SCANCODE_KP_0] ? 500 : 100);
  camera_shift(g, step * (k[SDL_SCANCODE_KP_8] - k[SDL_SCANCODE_KP_2]), step * (k[SDL_SCANCODE_KP_6] - k[SDL_SCANCODE_KP_4]),
    step * (k[SDL_SCANCODE_KP_9] - k[SDL_SCANCODE_KP_3]));
}

// ---- The window ------------------------------------------------------------
// gfx draws with the graphics card; where that cannot be done, renderer draws the original at
// 320x200.
typedef struct {
  SDL_Window *window;
  Gfx *gfx;
  GfxArt gfx_art;
  SDL_Renderer *renderer;
  SDL_Texture *picture, *art; // art: the player's cockpit picture, or NULL
  SDL_FRect art_rows;         // the panel part of it
  bool shot;                  // hidden, to save one picture
} Screen;

static bool fail(const char *what) {
  SDL_Log("%s: %s", what, SDL_GetError());
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenRetal", SDL_GetError(), NULL);
  return false;
}

static void load_art(Screen *screen, const Overrides *overrides) {
  const Override *o = files_override(overrides, "cockpit");
  if (!o) return;
  SDL_Surface *surface = SDL_LoadPNG_IO(SDL_IOFromConstMem(o->png.data, o->png.size), true);
  const int rows = 88 * o->scale_y; // the panel is the top of the sheet
  if (surface && screen->gfx) screen->gfx_art = gfx_art(screen->gfx, surface, rows);
  else if (surface) screen->art = SDL_CreateTextureFromSurface(screen->renderer, surface);
  SDL_DestroySurface(surface);
  if (!screen->art && !screen->gfx_art.texture) { SDL_Log("%s could not be read as a picture, the original is shown.", o->file); return; }
  if (screen->gfx) return;
  SDL_SetTextureScaleMode(screen->art, SDL_SCALEMODE_NEAREST);
  screen->art_rows = (SDL_FRect){ 0, 0, (float)o->width, (float)rows };
}


// ms: since the last picture.
static bool draw(Screen *screen, Game_ *g, double ms) {
  static uint8_t pixels[SCREEN_PIXELS];
  static uint32_t colours[SCREEN_PIXELS];
  const Pose at = flight_pose(&g->now);
  const double step = fmin(100, ms) / FADE;
  g->enemy_shade = fmax(0, fmin(1, g->enemy_shade + (outside_zone(at.x, at.z) ? -step : step)));
  const Scene scene = scene_of(g);
  g->ended_ms = g->now.ending ? g->ended_ms + ms : 0;
  // The debriefing comes by itself.
  if (!g->in_menu && g->menus && g->ended_ms > OUTCOME_MS) land(g);
  const Palette *menu_palette = NULL;
  static const Palette black;
  // Without the menus there is a plain outcome screen, in the original at 320x200 only.
  const bool over = g->ended_ms > OUTCOME_MS && !g->in_menu && !g->menus && !((screen->gfx) && (g->picture || settings_of(g).full));
  // The pilot dies at once: black until the outcome (owner, 2026-12-31), or the picture stands still on the crash.
  const bool dead = set_of(g, SET_BLACK) && g->now.ending && !g->chute && !over && outcome_of(g) != OUTCOME_DAMAGED;
  const bool blank = ((g->paused && g->blank) || dead) && !g->in_menu, flat = g->in_menu || blank;
  if (g->in_menu) front_draw(pixels, &menu_palette);
  else if (blank) memset(pixels, 0, sizeof pixels), menu_palette = &black;
  if (g->in_menu && g->question) { // each screen has colours of its own: its darkest and its lightest
    int dark = 0, light = 0;
    for (int i = 1; i < 16; i++) {
#define SUM(c) (menu_palette->rgb[c][0] + menu_palette->rgb[c][1] + menu_palette->rgb[c][2])
      if (SUM(i) < SUM(dark)) dark = i;
      if (SUM(i) > SUM(light)) light = i;
#undef SUM
    }
    picture_question(&data.font, g->question, dark, light, pixels);
  }
  if (screen->gfx) {
    int w, h;
    if (!SDL_GetWindowSizeInPixels(screen->window, &w, &h)) return false;
    GfxOptions options = options_of(g);
    if (flat) options = (GfxOptions){ .look = -1, .flat = pixels, .flat_palette = menu_palette };
    else if (over) {
      picture_outcome(&mission.data, outcome_of(g), view.score, view.kills, pixels);
      options.flat = pixels;
    } else flight_tint(&g->blackout, options.tint);
    if (!gfx_picture(screen->gfx, &mission.data, &scene, &options, &screen->gfx_art, w, h)) return SDL_SetError("the graphics card cannot hold the picture");
    return true;
  }
  if (!flat && over) picture_outcome(&mission.data, outcome_of(g), view.score, view.kills, pixels);
  else if (!flat) picture_render(&mission.data, &scene, pixels);
  const Palette *palette = flat ? menu_palette : &data.palettes[scene.theatre];
  const bool art = screen->art && !scene.ejected && !scene.external && !scene.bare && !over && !flat;
  Palette seen = *palette;
  int tint[3] = { 0 };
  if (!flat && !over) flight_tint(&g->blackout, tint);
  for (int i = 0; i < 16; i++) for (int c = 0; c < 3; c++) seen.rgb[i][c] = (uint8_t)SDL_clamp(seen.rgb[i][c] + tint[c], 0, 255);
  // A replacement cockpit picture is only dimmed: here there is no adding and taking away.
  if (screen->art) SDL_SetTextureColorMod(screen->art, (uint8_t)(255 + SDL_min(tint[0], 0)), (uint8_t)(255 + tint[1]), (uint8_t)(255 + tint[2]));
  for (int i = 0; i < SCREEN_PIXELS; i++) {
    const uint8_t *c = seen.rgb[pixels[i] & 15];
    colours[i] = art && replaced_shows_art(pixels, data.cockpit.px, i) ? 0 : 0xff000000u | ((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2];
  }
  if (!SDL_UpdateTexture(screen->picture, NULL, colours, SCREEN_W * 4)) return false;
  int w, h;
  if (!SDL_GetRenderOutputSize(screen->renderer, &w, &h)) return false;
  const Placement p = place_picture(w, h);
  const SDL_FRect to = { (float)p.x, (float)p.y, (float)p.w, (float)p.h };
  if (!SDL_SetRenderDrawColor(screen->renderer, 0, 0, 0, 255) || !SDL_RenderClear(screen->renderer)) return false;
  if (art) {
    const SDL_FRect panel = { to.x, (float)(p.y + PANEL_TOP * p.sy), to.w, (float)((SCREEN_H - PANEL_TOP) * p.sy) };
    if (!SDL_RenderTexture(screen->renderer, screen->art, &screen->art_rows, &panel)) return false;
  }
  return SDL_RenderTexture(screen->renderer, screen->picture, NULL, &to);
}

// For checks: saves one frame and leaves; a name ending in .png gives a PNG, else a BMP.
static bool save_frame(Screen *screen, const char *file) {
  SDL_Surface *shot = NULL;
  if (screen->gfx) {
    int w, h;
    if (SDL_GetWindowSizeInPixels(screen->window, &w, &h)) shot = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (shot && !gfx_read(screen->gfx, shot->pixels)) { SDL_DestroySurface(shot); shot = NULL; } // no padding in RGBA rows
  } else shot = SDL_RenderReadPixels(screen->renderer, NULL);
  const size_t n = strlen(file);
  const bool ok = shot && (n > 4 && !strcmp(file + n - 4, ".png") ? SDL_SavePNG(shot, file) : SDL_SaveBMP(shot, file));
  SDL_DestroySurface(shot);
  return ok;
}

// Our settings file; NULL when the system gives no folder for it.
static const char *settings_path(void) {
  static char path[1200];
  const char *given = SDL_getenv("ORT_SETTINGS"); // for checks
  if (given) return given;
  return front_file("settings.txt", path, sizeof path);
}

static void settings_keep(const Game_ *g) {
  if (!g->keep) return;
  char text[4096];
  const char *path = settings_path();
  const size_t n = settings_save(&g->settings, text, sizeof text);
  if (!path || !SDL_SaveFile(path, text, n)) SDL_Log("The settings could not be saved: %s", SDL_GetError());
}

// Keys and the command line change some things past the settings: brings those in line with the game.
static void settings_match(Game_ *g) {
  int *v = g->settings.value;
  const int look = v[SET_LOOK], scenery = v[SET_SCENERY];
  for (int l = 0; l < LOOK_GROUPS && settings_picture(&g->settings) != g->picture; l++)
    for (int i = 0; i < 4 && settings_picture(&g->settings) != g->picture; i++) v[SET_LOOK] = l, v[SET_SCENERY] = i;
  if (settings_picture(&g->settings) != g->picture) v[SET_LOOK] = look, v[SET_SCENERY] = scenery;
  v[SET_GOD] = g->god;
  v[SET_AMMO] = g->ammo;
  v[SET_ORIGINAL_FLIGHT] = g->original_flight;
}

// The game takes one of the settings on.
static void settings_use(Game_ *g, int key) {
  g->launched = true;
  g->asked = (Preset){ -1, -1, -1, -1, -1, -1, -1 };
  g->asked_clouds_shadows = -1;
  g->asked_edges = g->asked_plane_shadows = false;
  if (key == SET_LOOK || key == SET_SCENERY) {
    g->picture = settings_picture(&g->settings);
    if (is_random(g)) draw_look(g);
  }
  if (key == SET_LOOK || key == SET_VANILLA) g->vanilla_flight = vanilla(g);
  g->god = g->settings.value[SET_GOD] != 0;
  g->ammo = g->settings.value[SET_AMMO] != 0;
  g->original_flight = g->settings.value[SET_ORIGINAL_FLIGHT] != 0;
  if (g->menus) front_unlock(g->settings.value[SET_UNLOCK] != 0, g->settings.value[SET_PHASE], g->settings.value[SET_FINALE]);
  apply_look(g);
}

static void add_event(Game_ *g, EventKind kind, int amount) {
  if (g->event_count < (int)(sizeof g->events / sizeof g->events[0])) g->events[g->event_count++] = (FlightEvent){ kind, amount };
}

// The joystick's throttle: a lever sets the engine when it is moved, so that the keys work too; triggers push it.
static void stick_throttle(Game_ *g, const StickState *s, double ms) {
  enum { FULL = 500, PUSH_MS = 2000 };
  if (s->power >= 0 && fabs(s->power - g->lever) > 0.01) {
    const bool known = g->lever >= 0;
    g->lever = s->power;
    if (known && !g->in_menu && !g->paused && !g->now.ending) add_event(g, EVENT_THROTTLE, (int)lround(s->power * FULL) - g->now.throttle);
  }
  if (fabs(s->push) < 0.1 || g->in_menu || g->paused || g->now.ending) { g->pushed = 0; return; }
  g->pushed += s->push * ms * FULL / PUSH_MS;
  const int whole = (int)g->pushed;
  if (whole) add_event(g, EVENT_THROTTLE, whole);
  g->pushed -= whole;
}

static void toggle_menu(Game_ *g, SDL_Window *window) {
  g->menu = !g->menu;
  if (!g->menu) menubar_hide(window);
}

static void menu_choice(Game_ *g, Screen *screen, int id, bool sure);

// A key goes down. The keys of the trial page, plus the original's views.
static void key_down(Game_ *g, Screen *screen, const SDL_KeyboardEvent *event) {
  SDL_KeyboardEvent now = *event;
  now.mod = menubar_real_mods(now.mod);
  const SDL_KeyboardEvent *k = &now;
  const SDL_Scancode code = k->scancode;
  const bool shift = (k->mod & SDL_KMOD_SHIFT) != 0, stopped = g->paused || g->now.ending;
  const bool enter = code == SDL_SCANCODE_RETURN || code == SDL_SCANCODE_KP_ENTER;
  if (enter && (k->mod & SDL_KMOD_ALT)) {
    if (!k->repeat) SDL_SetWindowFullscreen(screen->window, !(SDL_GetWindowFlags(screen->window) & SDL_WINDOW_FULLSCREEN));
    return;
  }
  if (g->question) {
    if (k->repeat) return;
    const bool yes = code == SDL_SCANCODE_Y || enter;
    if (yes || code == SDL_SCANCODE_N || code == SDL_SCANCODE_ESCAPE) g->question = NULL;
    if (yes) menu_choice(g, screen, g->asked_for, true);
    return;
  }
  if (g->in_menu && code != SDL_SCANCODE_F10 && code != SDL_SCANCODE_GRAVE) {
    MenuKey key;
    if (front_key(k, &key)) menu_input(g, key);
    return;
  }
  // Ctrl is the original's stronger stick and throttle: the trigger and throttle keys work with it.
  const bool ctrl = (k->mod & SDL_KMOD_CTRL) != 0;
  if (ctrl && code == SDL_SCANCODE_Z && !k->repeat && !g->in_menu && !g->paused && may_skip_landing(g)) { g->no_landing = true; land(g); return; }
  if (k->mod & (SDL_KMOD_ALT | SDL_KMOD_GUI)) return;
  if (ctrl && code != SDL_SCANCODE_SPACE && code != SDL_SCANCODE_EQUALS && code != SDL_SCANCODE_MINUS) return;
  if (!k->repeat && leaving(g, code)) return;
  // The menu chose where this flight goes.

  if (code == SDL_SCANCODE_EQUALS) { if (!stopped) add_event(g, EVENT_THROTTLE, shift || ctrl ? 20 : 5); return; }
  if (code == SDL_SCANCODE_MINUS) { if (!stopped) add_event(g, EVENT_THROTTLE, shift || ctrl ? -20 : -5); return; }
  if (code == SDL_SCANCODE_KP_PLUS) { if (!stopped) add_event(g, EVENT_THROTTLE, 20); return; }
  if (code == SDL_SCANCODE_KP_MINUS) { if (!stopped) add_event(g, EVENT_THROTTLE, -5); return; }
  if (k->repeat) return;
  if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F9) {
    g->camera.on = false;
    g->views.kind = (ViewKind)((int)code - (int)SDL_SCANCODE_F1);
    view_click(g);
    return;
  }
  if (code == SDL_SCANCODE_PAGEUP || code == SDL_SCANCODE_PAGEDOWN) { views_zoom(&g->views, code == SDL_SCANCODE_PAGEUP ? -1 : 1); return; }
  if (code == SDL_SCANCODE_Q) { sound_cycle(sound); return; }
  if (code == SDL_SCANCODE_TAB) { // the next picture, with Shift the one before
    if (!screen->gfx) return;
    g->picture = (g->picture + (shift ? PICTURE_COUNT - 1 : 1)) % PICTURE_COUNT;
    if (is_random(g)) draw_look(g);
    apply_look(g);
    return;
  }
  if (code == SDL_SCANCODE_F10) toggle_menu(g, screen->window); // the menu bar, as in any Windows program
  else if (code == SDL_SCANCODE_GRAVE) { // 320x200 or full resolution; the key above Tab, unused by the original
    if (!screen->gfx) return;
    if (vanilla(g)) { // the sharper picture is ours
      snprintf(g->hint, sizeof g->hint, "100%% VANILLA IS ON: PICTURE MENU, F10");
      g->hint_until = g->ticks_flown + HINT_TICKS;
      return;
    }
    settings_match(g);
    const int key = !g->picture ? SET_ORIGINAL_FULL : (g->picture == 1 ? SET_ENHANCED : SET_PLUS) + ADV_FULL;
    g->settings.value[key] = !settings_of(g).full;
    if (g->launched) g->asked.full = -1, apply_look(g);
    else g->chosen.full = g->settings.value[key];
  }

  else if (code == SDL_SCANCODE_ESCAPE) { // arm, then eject; again while hanging: end the flight
    if (stopped) return;
    if (g->chute) g->now.ending = 1;
    else if (g->arming) { g->arming = false; eject(g); }
    else g->arming = true, g->armed_at = g->ticks_flown, click();
  }
  else if (code == SDL_SCANCODE_P) { // pause, then a black screen, then back
    if (g->now.ending) return;
    if (!g->paused) g->paused = true, g->blank = false;
    else if (!g->blank) g->blank = true;
    else g->paused = g->blank = false;
  }
  else if (!stopped) {
    if (code == SDL_SCANCODE_SPACE) { g->arming = false; g->presses[PRESS_FIRE]++; }
    else if (enter) g->presses[PRESS_NEXT]++;
    else if (code == SDL_SCANCODE_C) g->presses[PRESS_CHAFF]++;
    else if (code == SDL_SCANCODE_V) g->presses[PRESS_FLARE]++;
    else if (code == SDL_SCANCODE_T) g->presses[PRESS_SEARCH]++;
    else if (code == SDL_SCANCODE_R) g->presses[PRESS_RADAR]++;
    else if (code == SDL_SCANCODE_E) fight.ecm = !fight.ecm;
    else if (code == SDL_SCANCODE_S) fight.stealth = !fight.stealth;
    else if (code == SDL_SCANCODE_H) { g->hud_off = !g->hud_off; click(); }
    else if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_3) { // the next page of a display: 1, 3, 2, 1
      uint8_t *page = &g->page[code - SDL_SCANCODE_1];
      *page = (uint8_t)((*page + 2) % 3);
      click();
    }
    else if (code == SDL_SCANCODE_O) show_hint(g); // free in the original
    else if (code == SDL_SCANCODE_G) add_event(g, EVENT_GEAR, 0);
    else if (code == SDL_SCANCODE_F) add_event(g, EVENT_FLAPS, 0);
    else if (code == SDL_SCANCODE_B) add_event(g, EVENT_BRAKE, 0);
    else if (code == SDL_SCANCODE_Z) add_event(g, EVENT_FULL, 0);
    else if (code == SDL_SCANCODE_A) add_event(g, EVENT_AUTOPILOT, 0);
    else if (code == SDL_SCANCODE_L) add_event(g, EVENT_LEVEL, 0);
  }
}

// ---- The menu bar (F10) --------------------------------------------------------
// The launcher's options, with its words.

static void item(MenuItem *list, int *count, const char *menu, const char *label, int id, bool checked, bool greyed) {
  if (*count >= MENU_ITEMS) return;
  MenuItem *m = &list[(*count)++];
  *m = (MenuItem){ .menu = menu, .id = id, .checked = checked, .greyed = greyed };
  snprintf(m->label, sizeof m->label, "%s", label);
}

// The bar as things are now.
static void show_menu(Screen *screen, Game_ *g, bool print) {
  static MenuItem list[MENU_ITEMS];
  int n = 0;
  settings_match(g);
  Settings counts = g->settings;
  for (int i = 0; i < SET_COUNT; i++) counts.value[i] = settings_value(&g->settings, i);
  const int *now = counts.value;
  const bool alone = now[SET_LOOK] == LOOK_ORIGINAL && now[SET_VANILLA]; // then what adds to it is grey
  const bool card = screen->gfx != NULL;
#define LINE(menu) item(list, &n, menu, "", 0, false, false)
#define CHOICE(menu, label, key, to, greyed) item(list, &n, menu, label, ID_SETTING + (key) * ID_VALUES + (to), now[key] == (to), greyed)
#define SWITCH(menu, label, key, greyed) item(list, &n, menu, label, ID_SETTING + (key) * ID_VALUES + !now[key], now[key] != 0, greyed)
  item(list, &n, "Game", "Restart", ID_RESTART, false, g->in_menu);
  item(list, &n, "Game", "Pause\tP", ID_PAUSE, g->paused, g->in_menu || g->now.ending != 0);
  item(list, &n, "Game", "Full screen\tAlt+Enter", ID_FULLSCREEN, (SDL_GetWindowFlags(screen->window) & SDL_WINDOW_FULLSCREEN) != 0, false);
  LINE("Game");
  item(list, &n, "Game", "Quit", ID_QUIT, false, false);

  CHOICE("Picture", "Original", SET_LOOK, LOOK_ORIGINAL, false);
  CHOICE("Picture", "Enhanced", SET_LOOK, LOOK_ENHANCED, !card);
  CHOICE("Picture", "Enhanced+", SET_LOOK, LOOK_PLUS, !card);
  LINE("Picture");
  if (now[SET_LOOK] == LOOK_ORIGINAL) {
    SWITCH("Picture", "100% vanilla: disable all enhancements", SET_VANILLA, false);
    LINE("Picture");
    SWITCH("Picture", "Full resolution\t`", SET_ORIGINAL_FULL, !card || alone);
    SWITCH("Picture", "Maximum view distance", SET_ORIGINAL_FAR, alone);
    SWITCH("Picture", "Plane shadows", SET_PLANE_SHADOWS, alone);
    SWITCH("Picture", "Ground clutter", SET_ORIGINAL_CLUTTER, alone);
    SWITCH("Picture", "Animated landing gear", SET_ORIGINAL_GEAR, alone);
  } else {
    if (now[SET_LOOK] == LOOK_PLUS) {
      static const char *const scenery[4] = { "Random each sortie", "Misty morning", "Sunset ride", "Clear skies" };
      for (int i = 0; i < 4; i++) CHOICE("Picture", scenery[i], SET_SCENERY, i, !card);
      LINE("Picture");
    }
    static const char *const names[ADV_CLUTTER] = { "Full resolution\t`", "Maximum view distance", "Soft shadows", "Soft shallows", "Soft ground",
      "Soft clouds", "Soft cloud shadows", "Edge treatment (experimental)" };
    const int from = now[SET_LOOK] == LOOK_ENHANCED ? SET_ENHANCED : SET_PLUS;
    for (int i = 0; i < ADV_CLUTTER; i++) SWITCH("Picture", names[i], from + i, !card);
    if (from == SET_ENHANCED) SWITCH("Picture", "Textured water", SET_ENHANCED_WATER, !card);
    LINE("Picture");
    static const char *const clutter[3] = { "No ground clutter", "Classic ground clutter", "Fading ground clutter" };
    for (int i = 0; i < 3; i++) CHOICE("Picture", clutter[i], from + ADV_CLUTTER, i, !card);
    LINE("Picture");
    SWITCH("Picture", "Animated landing gear", from + ADV_GEAR, !card);
  }

  CHOICE("Gameplay", "Smooth steps", SET_ORIGINAL_FLIGHT, 0, alone);
  CHOICE("Gameplay", "Original steps", SET_ORIGINAL_FLIGHT, 1, alone);
  LINE("Gameplay");
  static const char *const turns[4] = { "Turn speed: 40 frames a second", "Turn speed: 20 frames a second", "Turn speed: 12 frames a second", "Turn speed: once a frame" };
  for (int i = 0; i < 4; i++) CHOICE("Gameplay", turns[i], SET_TURN, i, original_steps(g));
  LINE("Gameplay");
  CHOICE("Gameplay", "Zulu Alert: fixed places (original)", SET_SCATTER, 0, alone);
  CHOICE("Gameplay", "Zulu Alert: random places", SET_SCATTER, 1, alone);
  SWITCH("Gameplay", "Zulu Alert: unlimited ammunition", SET_ZULU_AMMO, !now[SET_SCATTER]);
  SWITCH("Gameplay", "Zulu Alert: start on the ground", SET_GROUND, !now[SET_SCATTER]);
  LINE("Gameplay");
  CHOICE("Gameplay", "Flight model: Classic", SET_MODEL, 0, alone);
  CHOICE("Gameplay", "Flight model: Advanced", SET_MODEL, 1, alone);
  SWITCH("Gameplay", "Plane damage and debris", SET_DAMAGE, alone);
  SWITCH("Gameplay", "Black screen after a crash", SET_BLACK, alone);
  LINE("Gameplay");
  SWITCH("Gameplay", "Mission hints\tO", SET_HINTS, alone);

  SWITCH("Extras", "Unlock all missions", SET_UNLOCK, false);
  if (now[SET_UNLOCK]) {
    LINE("Extras");
    static const char *const phases[8] = { "Phase 1", "Phase 2", "Phase 3", "Phase 4", "Phase 5", "Phase 6", "Phase 7 (final)", "After the war (Europe)" };
    for (int i = 0; i < 8; i++) CHOICE("Extras", phases[i], SET_PHASE, i, false);
    if (now[SET_PHASE] >= 6) {
      LINE("Extras");
      CHOICE("Extras", "The war ends in victory", SET_FINALE, 0, false);
      CHOICE("Extras", "The war ends in a draw", SET_FINALE, 1, false);
      CHOICE("Extras", "The war ends in defeat", SET_FINALE, 2, false);
    }
    LINE("Extras");
  }
  SWITCH("Extras", "God mode", SET_GOD, false);
  SWITCH("Extras", "Unlimited ammo", SET_AMMO, false);
#undef LINE
#undef CHOICE
#undef SWITCH
  for (int i = 0; print && i < n; i++) printf("%s: %s%s%s\n", list[i].menu, list[i].id ? list[i].label : "---", list[i].checked ? " [on]" : "", list[i].greyed ? " (grey)" : "");
  menubar_show(screen->window, list, n);
}

// sure: the question about it was answered.
static void menu_choice(Game_ *g, Screen *screen, int id, bool sure) {
  if (id >= ID_SETTING) {
    const int key = (id - ID_SETTING) / ID_VALUES, to = (id - ID_SETTING) % ID_VALUES;
    if (key >= SET_COUNT) return;
    if (to && settings_is_extra(key) && !sure) { ask(g, "NO SCORE AND NO PLACE AMONG THE TOP PILOTS - TURN ON", id); return; }
    settings_match(g);
    g->settings.value[key] = to;
    settings_use(g, key);
    settings_keep(g);
  } else if (id == ID_RESTART) { if (!g->in_menu) restart(g); }
  else if (id == ID_PAUSE) { if (!g->in_menu && !g->now.ending) g->paused = !g->paused, g->blank = false; }
  else if (id == ID_QUIT) g->quit = true;
  else if (id == ID_FULLSCREEN) SDL_SetWindowFullscreen(screen->window, !(SDL_GetWindowFlags(screen->window) & SDL_WINDOW_FULLSCREEN));
}

// The original at 320x200 through SDL's own renderer, for a computer whose graphics card cannot
// draw the rest.
static bool plain_screen(Screen *screen, int w, int h, SDL_WindowFlags flags) {
  if (!SDL_CreateWindowAndRenderer("OpenRetal", w, h, flags, &screen->window, &screen->renderer)) return fail("window");
  screen->picture = SDL_CreateTexture(screen->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
  return (screen->picture && SDL_SetTextureScaleMode(screen->picture, SDL_SCALEMODE_NEAREST)
    && SDL_SetTextureBlendMode(screen->picture, SDL_BLENDMODE_BLEND)) || fail("picture");
}

static void close_screen(Screen *screen) {
  gfx_close(screen->gfx);
  SDL_DestroyRenderer(screen->renderer);
  SDL_DestroyWindow(screen->window);
  *screen = (Screen){ .shot = screen->shot };
}

static const char NO_CARD[] = "This computer's graphics card cannot draw the enhanced and high resolution pictures. "
  "The original picture at 320x200 is shown.";

static bool open_screen(Screen *screen, Game_ *g, int w, int h) {
  const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (screen->shot ? SDL_WINDOW_HIDDEN : 0);
  char error[500];
  screen->gfx = gfx_open("OpenRetal", w, h, flags, &screen->window, error, sizeof error);
  if (screen->gfx) {
    SDL_Log("%s", gfx_describe(screen->gfx));
    return true;
  }
  const bool wanted = g->picture || settings_of(g).full;
  g->picture = 0;
  g->chosen.full = 0;
  SDL_Log("%s (%s)", NO_CARD, error);
  if (wanted && !screen->shot) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "OpenRetal", NO_CARD, NULL);
  return plain_screen(screen, w, h, flags);
}

// For checks: plays a file of lines "key NAME" (SDL's name of the key), "wait MILLISECONDS" and
// "shot FILE" in a hidden window, telling after each key where the game is.
static bool play(Screen *screen, Game_ *g, const char *file) {
  FILE *in = ort_fopen(file, "r");
  if (!in) return SDL_SetError("cannot read %s", file);
  char line[1200];
  bool ok = true;
  while (ok && fgets(line, sizeof line, in)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "key ", 4)) {
      const SDL_Scancode code = SDL_GetScancodeFromName(line + 4);
      const SDL_KeyboardEvent k = { .scancode = code, .key = SDL_GetKeyFromScancode(code, SDL_KMOD_NONE, false) };
      key_down(g, screen, &k);
      ok = draw(screen, g, 0);
      printf("%s: %s %d, flight %d s, ending %d, reason %d\n", line + 4, g->in_menu ? "menu screen" : "flying mission",
        g->in_menu ? (int)front_state()->screen : g->fly.mission, g->ticks_flown / 100, g->now.ending, (int)g->now.reason);
    } else if (!strncmp(line, "wait ", 5)) {
      for (int ms = atoi(line + 5); ms > 0 && !g->in_menu; ms -= STEP_MS) {
        simulate(g, STEP_MS, (Actions){ 0 });
        if (g->now.ending) ok = draw(screen, g, STEP_MS); // the outcome waits its time
      }
    } else if (!strncmp(line, "hold ", 5)) { // the stick, as the arrows have it: roll and pitch, -1 to 1, for so many ms; then 1 for Ctrl
      double roll = 0, pitch = 0;
      int ms = 0, more = 0;
      sscanf(line + 5, "%lf %lf %d %d", &roll, &pitch, &ms, &more);
      for (; ms > 0 && !g->in_menu && !g->now.ending; ms -= STEP_MS) simulate(g, STEP_MS, (Actions){ .roll = roll, .pitch = pitch, .more = more != 0 });
      const Pose p = flight_pose(&g->now);
      printf("altitude %.1f, speed %.0f, heading %.1f, pitch %.2f, bank %.2f, g %.1f, blackout %d\n", p.altitude, p.speed, p.heading, p.pitch, p.bank, p.g, g->blackout.way);
    } else if (!strncmp(line, "set ", 4)) { // a setting by its number, as the menu bar sets it
      int key = 0, value = 0;
      if (sscanf(line + 4, "%d %d", &key, &value) == 2 && key >= 0 && key < SET_COUNT) settings_match(g), g->settings.value[key] = value, settings_use(g, key);
    } else if (!strcmp(line, "menu")) show_menu(screen, g, true);
    else if (!strcmp(line, "nuke")) fight.nuked = true;
    else if (!strcmp(line, "burn")) fight.damage |= DAMAGE_FUEL_LEAK | DAMAGE_FATAL;
    else if (!strcmp(line, "win") && g->fly.mission) { // everything the goals name is destroyed
      const MissionText *text = front_mission(g->fly.mission);
      for (int i = 0; i < combat.object_count; i++) for (int k = 0; k < text->goal_count; k++)
        if (combat_object(&combat, &fight, i).code == text->goals[k].code && !combat_object(&combat, &fight, i).wreck) combat_wreck(&combat, &fight, i);
    } else if (!strncmp(line, "turn ", 5)) { // the plane's heading and bank, in 65536ths of a circle
      int heading, bank;
      if (sscanf(line + 5, "%d %d", &heading, &bank) == 2) g->now.heading = heading, g->now.bank = bank, g->before = g->now;
    } else if (!strcmp(line, "full")) { // as on a Full HD screen; the window itself stays hidden
      ok = SDL_SetWindowSize(screen->window, 1920, 1080) && SDL_SyncWindow(screen->window);
      scale_fill(true);
    } else if (!strncmp(line, "shot ", 5)) ok = draw(screen, g, 0) && save_frame(screen, line + 5);
  }
  fclose(in);
  return ok;
}

static bool run(Screen *screen, Game_ *g, const char *shot) {
  if (shot) return (draw(screen, g, 0) && save_frame(screen, shot)) || fail("frame");
  if (screen->gfx) SDL_GL_SetSwapInterval(1);
  else SDL_SetRenderVSync(screen->renderer, 1);
  Uint64 last = SDL_GetTicksNS();
  bool menu_click = false; // a press that nothing else took: let go in place, it shows the menu bar
  float click_x = 0, click_y = 0;
  set_title(screen->window, g);
  Pace pace = { 0 };
  for (;;) {
    SDL_Event e;
    bool changed = false;
    scale_fill((SDL_GetWindowFlags(screen->window) & SDL_WINDOW_FULLSCREEN) != 0);
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) return true;
      if (e.type == SDL_EVENT_KEY_DOWN) { key_down(g, screen, &e.key); changed = true; }
      SDL_Scancode button;
      if (stick_event(&e, g->in_menu || g->question, &button)) { key_down(g, screen, &(SDL_KeyboardEvent){ .scancode = button }); changed = true; }
      if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        MenuKey key;
        bool taken = false;
        if (g->question) taken = true;
        else if (g->menus && g->in_menu) { if ((taken = front_click(screen->window, &e.button, &key))) { menu_input(g, key); changed = true; } }
        menu_click = !taken && e.button.button == SDL_BUTTON_LEFT;
        click_x = e.button.x, click_y = e.button.y;
      }
      // Not a drag: that turns the free camera.
      if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT && menu_click) {
        menu_click = false;
        if (fabsf(e.button.x - click_x) < 4 && fabsf(e.button.y - click_y) < 4) { toggle_menu(g, screen->window); changed = true; }
      }
      if (e.type == SDL_EVENT_MOUSE_MOTION && g->camera.on && (e.motion.state & SDL_BUTTON_LMASK))
        camera_look(g, e.motion.xrel * 0.25, -e.motion.yrel * 0.25);
      if (e.type == SDL_EVENT_MOUSE_WHEEL && g->camera.on) camera_shift(g, e.wheel.y * 20, 0, 0);
      if (e.type == SDL_EVENT_WINDOW_RESTORED || e.type == SDL_EVENT_WINDOW_SHOWN) last = SDL_GetTicksNS();
    }
    menubar_keep_keys(screen->window);
    const int choice = menubar_take();
    if (choice) { menu_choice(g, screen, choice, false); changed = true; }
    if (g->quit) return true;
    const Uint64 now = SDL_GetTicksNS();
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(screen->window));
    const double ms = pace_step(&pace, fmin(CATCH_UP_MS, (double)(now - last) / 1e6), mode && mode->refresh_rate > 0 ? 1000.0 / (double)mode->refresh_rate : 0);
    camera_move(g, ms); // paused or not
    last = now;
    const bool hidden = (SDL_GetWindowFlags(screen->window) & SDL_WINDOW_MINIMIZED) != 0;
    const bool ended = g->now.ending != 0;
    const Actions act = read_actions();
    stick_throttle(g, &act.stick, ms);
    if (!hidden && !g->paused && !g->in_menu && !g->question) {
      g->clock += ms / 1000;
      simulate(g, ms, act);
    }
    if (!g->in_menu) hear(g, &(CombatControls){ 0 }); // a key may have ended the flight
    if (g->in_menu && !hidden && !g->question) front_wait(ms);
    // An ended flight goes on to the menu by itself; a key goes at once.
    play_music(g);
    sound_pause(sound, hidden || g->paused || (g->question && !g->in_menu));
    if (changed || ended != (g->now.ending != 0)) {
      set_title(screen->window, g);
      if (g->menu) show_menu(screen, g, false); // its ticks follow the keys too
    }
    const bool flying = !g->in_menu;
    if (!draw(screen, g, hidden || g->paused ? 0 : ms)) return fail("frame");
    if (flying && g->in_menu) set_title(screen->window, g);
    if (!(screen->gfx ? gfx_present(screen->gfx, screen->window) : SDL_RenderPresent(screen->renderer))) return fail("frame");
    if (hidden) SDL_Delay(50);
  }
}

// The folder with game/ and override/: the one given, else the first of the current folder, the
// program's and those above it (the program is built into build/native/).
static void find_root(const char *given, char *root, size_t size) {
  if (given) { snprintf(root, size, "%s", given); return; }
  const char *base = SDL_GetBasePath();
  const char *const up[] = { "", "..", "../.." };
  Found found;
  snprintf(root, size, ".");
  if (files_locate(".", &found, NULL) || !base) return;
  for (int i = 0; i < 3; i++) {
    char candidate[1024];
    snprintf(candidate, sizeof candidate, "%s%s", base, up[i]);
    if (files_locate(candidate, &found, NULL)) { snprintf(root, size, "%s", candidate); return; }
  }
}

static bool load(const char *root, Overrides *overrides, bool menus) {
  static Notes notes;
  char error[700];
  if (!files_open_game(root, &game, &notes, error, sizeof error) || !load_classic_checked(&data, &game, error, sizeof error)) {
    SDL_Log("%s", error);
    for (int i = 0; i < notes.count; i++) SDL_Log("%s", notes.text[i]);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenRetal", error, NULL);
    return false;
  }
  flight_load_tables(&tables, game.exe); // checked when the game was opened
  combat_load_tables(&combat_tables, game.exe);
  exe_image = (Bytes){ game.exe.data + 512, game.exe.size - 512 };
  files_load_overrides(root, overrides);
  if (menus && !front_open(&game, root, error, sizeof error)) {
    SDL_Log("%s", error);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenRetal", error, NULL);
    return false;
  }
  for (int i = 0; i < notes.count; i++) SDL_Log("%s", notes.text[i]);
  for (int i = 0; i < overrides->notes.count; i++) SDL_Log("%s", overrides->notes.text[i]);
  return true;
}

// Shows the launcher and takes its choices; false: the player chose to quit.
enum { SETS_MAX = 64 };
static const char *asked_sets[SETS_MAX][2]; // --set NAME VALUE
static int asked_set_count;

static bool launch(Game_ *g, const char *root, bool picture_asked, const char *shot) {
  const char *path = settings_path();
  char *kept = path ? SDL_LoadFile(path, NULL) : NULL;
  settings_restore(&g->settings, kept);
  SDL_free(kept);
  for (int i = 0; i < asked_set_count; i++) settings_set(&g->settings, asked_sets[i][0], asked_sets[i][1]);
  if (!launcher_show(&g->settings, root, shot)) return false;
  if (shot) return false;
  g->launched = g->keep = true;
  settings_keep(g);
  if (g->menus) front_unlock(g->settings.value[SET_UNLOCK] != 0, g->settings.value[SET_PHASE], g->settings.value[SET_FINALE]);
  if (!picture_asked) g->picture = settings_picture(&g->settings);
  g->original_flight |= g->settings.value[SET_ORIGINAL_FLIGHT] != 0;
  g->god |= g->settings.value[SET_GOD] != 0;
  g->ammo |= g->settings.value[SET_AMMO] != 0;
  apply_look(g);
  return true;
}

static const char HELP[] =
  "openretal [options]\n"
  "Started with none of --area, --runway, --mission, --shot, --free-camera and --fly, the game\n"
  "opens in the original's menus.\n"
  "  --fly              straight into a flight, without the menus\n"
  "  --no-launcher      the menus without the launcher's window before them\n"
  "  --set NAME VALUE   one of the launcher's settings, kept for next time but for the extras; may be\n"
  "                     given several times. --set list 0 names them all. Only when starting in the menus\n"
  "  --area 1-4         Arizona, Pacific, Middle East (default), Europe\n"
  "  --runway           start on the runway instead of in the air\n"
  "  --god              for testing: nothing damages or crashes the plane\n"
  "  --unlimited-ammo   for testing: weapons, cannon, chaff and flares stay full\n"
  "  --mission N        0 the quick mission (enemy aircraft, default), else a group of ground units\n"
  "  --set advanced-flight 0  the Classic flight model, the original's; 1, the default, is Advanced\n"
  "  --set plane-damage 0  planes lose no wings and leave no debris, in either flight model\n"
  "  --original-flight  the original's step and turn rate, not the smooth flight\n"
  "  --picture NAME     original, clear (Enhanced), evening, rich, rich2 or random (the menus' default);\n"
  "                     Tab and Shift+Tab change it in flight\n"
  "  --resolution R     original (320x200) or full, instead of the picture's own\n"
  "  --distance D       original or unlimited view distance\n"
  "  --soft-shadows on|off, and --soft-shallows, --soft-ground, --soft-clouds\n"
  "  --turn-speed N     40 (default), 20 or 12 frames a second, or 0: once a frame\n"
  "  --root FOLDER      where game/ and override/ are\n"
  "  --shot FILE        save one picture (.png or .bmp) and leave\n"
  "Rough options to try, off unless asked for, also in the menu bar:\n"
  "  --edge-treatment       experimental: smoother edges at full resolution; in enhanced pictures\n"
  "                         also darker inner corners and light along near edges\n"
  "  --soft-cloud-shadows on|off  the clouds' shade; on in enhanced pictures but the sunset ride\n"
  "  --tinted-shadows       shadows of things keep the colour under them, enhanced pictures only\n"
  "  --plane-shadows        flat shadows under planes, in the original picture\n"
  "  --target-camera        parked: the middle display's camera watches the target, not from the missile\n"
  "In flight: Space fire, Enter next weapon, T find target, R radar range, C chaff, V flare,\n"
  "E jammer, S stealth, H HUD on or off, 1 2 3 the next page of the left, middle, right display.\n"
  "Views: F1 front, F2 rear, F3 left, F4 right, F5 front without the cockpit, F6 behind, F7 facing north,\n"
  "F8 facing south, F9 satellite; PgUp and PgDn zoom outside. ` or ~ (above Tab) 320x200 or full resolution.\n"
  "Free camera (View menu): drag to look, number pad 8 2 4 6 to move, 9 3 up and down, 0 faster, wheel to come closer.\n"
  "Q sound: everything, no engine, no effects.\n"
  "A click on the picture or F10 shows or hides the menu bar, with every setting (Windows).\n";

// One of the advanced settings or the picture; false when it is not one, or its value is not.
static bool picture_option(Game_ *g, const char *name, const char *value) {
  if (!strcmp(name, "--picture")) {
    for (int i = 0; i < PICTURE_COUNT; i++) if (!strcmp(value, PICTURE_IDS[i])) { g->picture = i; return true; }
    return false;
  }
  const struct { const char *name, *off, *on; int *to; } pairs[] = {
    { "--resolution", "original", "full", &g->chosen.full }, { "--distance", "original", "unlimited", &g->chosen.unlimited },
    { "--soft-shadows", "off", "on", &g->chosen.shadows }, { "--soft-shallows", "off", "on", &g->chosen.shallows },
    { "--soft-ground", "off", "on", &g->chosen.ground }, { "--soft-clouds", "off", "on", &g->chosen.clouds },
    { "--soft-cloud-shadows", "off", "on", &g->cloud_shadows } };
  for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++) if (!strcmp(name, pairs[i].name)) {
    if (strcmp(value, pairs[i].off) && strcmp(value, pairs[i].on)) return false;
    *pairs[i].to = !strcmp(value, pairs[i].on);
    return true;
  }
  if (strcmp(name, "--turn-speed")) return false;
  const char *const speeds[] = { "0", "12", "20", "40" };
  for (size_t i = 0; i < 4; i++) if (!strcmp(value, speeds[i])) { g->chosen.turn = atoi(value); return true; }
  return false;
}

int main(int argc, char **argv) {
  static Game_ g = { .theatre = 2, .enemy_shade = 1, .cloud_shadows = -1, .chosen = { -1, -1, -1, -1, -1, -1, -1 } };
  g.views = VIEWS_START;
  settings_defaults(&g.settings);
  const char *shot = NULL, *given = NULL, *script = NULL;
  bool straight = false, windowless = false, picture_asked = false;
  const char *launcher_shot = NULL;
  for (int i = 1; i < argc; i++) {
    straight |= !strcmp(argv[i], "--shot") || !strcmp(argv[i], "--area") || !strcmp(argv[i], "--runway") ||
      !strcmp(argv[i], "--mission") || !strcmp(argv[i], "--free-camera");
    picture_asked |= !strcmp(argv[i], "--picture");
    if (!strcmp(argv[i], "--fly")) straight = true;
    else if (!strcmp(argv[i], "--no-launcher")) windowless = true;
    else if (!strcmp(argv[i], "--launcher-shot") && i + 1 < argc) launcher_shot = argv[++i]; // for checks
    else if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
    else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
    else if (!strcmp(argv[i], "--root") && i + 1 < argc) given = argv[++i];
    else if (!strcmp(argv[i], "--area") && i + 1 < argc) g.theatre = atoi(argv[++i]) - 1;
    else if (!strcmp(argv[i], "--runway")) g.runway = true;
    else if (!strcmp(argv[i], "--god")) g.god = true;
    else if (!strcmp(argv[i], "--edge-treatment")) g.edges = true;
    else if (!strcmp(argv[i], "--free-camera")) g.camera.on = true;
    else if (!strcmp(argv[i], "--target-camera")) g.target_camera = true;
    else if (!strcmp(argv[i], "--tinted-shadows")) g.tinted_shadows = true;
    else if (!strcmp(argv[i], "--plane-shadows")) g.plane_shadows = true;
    else if (!strcmp(argv[i], "--unlimited-ammo")) g.ammo = true;
    else if (!strcmp(argv[i], "--mission") && i + 1 < argc) g.group = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--original-flight")) g.original_flight = true;
    else if (!strcmp(argv[i], "--unlimited")) g.chosen.unlimited = 1;
    else if (!strcmp(argv[i], "--set") && i + 2 < argc && asked_set_count < SETS_MAX) {
      const char *name = argv[++i], *value = argv[++i];
      if (!settings_set(&g.settings, name, value)) {
        char names[8192];
        settings_names(names, sizeof names);
        printf("--set NAME VALUE, with one of these:\n%s", names);
        return strcmp(name, "list") != 0;
      }
      asked_sets[asked_set_count][0] = name;
      asked_sets[asked_set_count++][1] = value;
    }
    else if (i + 1 < argc && picture_option(&g, argv[i], argv[i + 1])) i++;
    else { fputs(HELP, stderr); return 1; }
  }
  if (g.theatre < 0 || g.theatre >= THEATRE_COUNT) { fputs(HELP, stderr); return 1; }
  if (!SDL_Init(SDL_INIT_VIDEO)) { fail("SDL"); return 1; }

  static Overrides overrides;
  char root[1024];
  find_root(given, root, sizeof root);
  front_home(root);
  g.menus = g.in_menu = !straight;
  g.asked = g.chosen;
  g.asked_clouds_shadows = g.cloud_shadows;
  g.asked_edges = g.edges;
  g.asked_plane_shadows = g.plane_shadows;
  bool ok = load(root, &overrides, g.menus);
  // The launcher comes first, unless the command line says where to go.
  if (ok && (launcher_shot || (g.menus && !windowless && !script)) && !launch(&g, root, picture_asked, launcher_shot)) {
    SDL_Quit();
    return 0;
  }
  Screen screen = { .shot = shot != NULL || script != NULL };
  if (ok) {
    // As large as fits on the screen.
    int w = 1280, h = 1000;
    SDL_Rect usable;
    const SDL_DisplayID display = SDL_GetPrimaryDisplay();
    const bool fit = !shot && SDL_GetDisplayUsableBounds(display, &usable);
    // Title bar and lower edge: 1280x1000 just fits above the taskbar on Full HD.
    const int frame = (int)SDL_ceilf(32 * SDL_max(SDL_GetDisplayContentScale(display), 1.0f));
    if (fit && (usable.w < w || usable.h - frame < h)) {
      const Placement p = place_picture(usable.w, usable.h - frame);
      w = p.w; h = p.h;
    }
    ok = open_screen(&screen, &g, w, h);
    // SDL centres it on the whole screen, partly behind the taskbar.
    if (ok && fit) SDL_SetWindowPosition(screen.window, usable.x + (usable.w - w) / 2, usable.y + frame - 1 + SDL_max(usable.h - frame - h, 0) / 2);
    if (ok && g.launched && g.settings.value[SET_FULLSCREEN]) SDL_SetWindowFullscreen(screen.window, true);
    if (ok && g.launched) SDL_RaiseWindow(screen.window); // the launcher's window was in front until now
  }
  if (ok && (g.group < 0 || g.group > mission_groups(&data, g.theatre))) { fputs(HELP, stderr); ok = false; }
  if (ok) {
    load_art(&screen, &overrides);
    g.lever = -1;
    if (!shot && !script && g.settings.value[SET_DEVICE]) {
      const int axis = g.settings.value[SET_LEVER];
      stick_start((StickOptions){ .lever = axis ? axis + 2 : 0, // the third is the first after the stick's two
        .inverted = g.settings.value[SET_INVERT], .glance = g.settings.value[SET_HAT], .response = (StickResponse)g.settings.value[SET_RESPONSE] });
    }
    if (!shot && !script) { // checks run without a sound device
      char folder[1100], roms[1100];
      snprintf(folder, sizeof folder, "%s/override", root);
      const Bytes driver = retal_resource(&game, 0, 15);
      g.vanilla_flight = vanilla(&g);
      const char *const own = set_of(&g, SET_REPLACE_EFFECTS) ? folder : NULL;
      snprintf(roms, sizeof roms, "%s/mt32", root);
      sound = sound_open(driver.data, driver.size, &(SoundChoices){ own, own, set_of(&g, SET_MUSIC) ? roms : NULL,
                         set_of(&g, SET_MUSIC) == DEVICE_CM32L ? ROLAND_CM32L : ROLAND_MT32, set_of(&g, SET_EFFECTS_DEVICE) == EFFECTS_SPEAKER });
      if (g.launched) {
        const int *set = g.settings.value;
        SoundVolumes volume = { (float)set[SET_VOLUME_ALL] / 100, (float)set[SET_VOLUME_EFFECTS] / 100,
          (float)set[SET_VOLUME_MUSIC] / 100, (float)set[SET_VOLUME_REPLACED] / 100, { 0 } };
        for (int i = 0; i < SOUNDS; i++) volume.effect[SOUND_NAMES[i].effect] = (float)set[SET_VOLUME_SOUND + i] / 100;
        sound_volumes(sound, &volume);
      }
    }
    restart(&g);
    if (g.camera.on) { g.camera.on = false; camera_toggle(&g); } // --free-camera
    ok = script ? play(&screen, &g, script) || fail("script") : run(&screen, &g, shot);
  }
  sound_close(sound);
  stick_stop();
  close_screen(&screen);
  combat_free(&combat);
  mission_close(&mission);
  SDL_Quit();
  return ok ? 0 : 1;
}
