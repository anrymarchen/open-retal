#include "stick.h"

enum { HAT_BUTTONS = 4 };
#define DEAD (1 / 7.0) // as wide as the original's
static const SDL_Scancode FRONT = SDL_SCANCODE_F1;
// Buttons 1 and 2 as in the original (EB1A); the others are ours. Its 3 and 4 repeat them.
static const SDL_Scancode STICK_KEYS[] = { SDL_SCANCODE_SPACE, SDL_SCANCODE_T, SDL_SCANCODE_RETURN, SDL_SCANCODE_C, SDL_SCANCODE_V,
  SDL_SCANCODE_G, SDL_SCANCODE_F, SDL_SCANCODE_B, SDL_SCANCODE_A, SDL_SCANCODE_R, SDL_SCANCODE_L, SDL_SCANCODE_P };
static const SDL_Scancode PAD_KEYS[SDL_GAMEPAD_BUTTON_COUNT] = {
  [SDL_GAMEPAD_BUTTON_SOUTH] = SDL_SCANCODE_SPACE, [SDL_GAMEPAD_BUTTON_EAST] = SDL_SCANCODE_RETURN,
  [SDL_GAMEPAD_BUTTON_WEST] = SDL_SCANCODE_T, [SDL_GAMEPAD_BUTTON_NORTH] = SDL_SCANCODE_R,
  [SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] = SDL_SCANCODE_C, [SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] = SDL_SCANCODE_V,
  [SDL_GAMEPAD_BUTTON_LEFT_STICK] = SDL_SCANCODE_B, [SDL_GAMEPAD_BUTTON_RIGHT_STICK] = SDL_SCANCODE_F,
  [SDL_GAMEPAD_BUTTON_BACK] = SDL_SCANCODE_G, [SDL_GAMEPAD_BUTTON_START] = SDL_SCANCODE_P,
  [SDL_GAMEPAD_BUTTON_DPAD_UP] = SDL_SCANCODE_F1, [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = SDL_SCANCODE_F2,
  [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = SDL_SCANCODE_F3, [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = SDL_SCANCODE_F4 };

static struct { bool on, glancing; StickOptions options; SDL_Joystick *stick; SDL_Gamepad *pad; } used;

// The first joystick, or a gamepad if there is none. 0 for nothing.
static SDL_JoystickID choose(void) {
  int count = 0;
  SDL_JoystickID *all = SDL_GetJoysticks(&count), out = 0;
  for (int i = 0; all && i < count; i++) if (!SDL_IsGamepad(all[i])) { out = all[i]; break; }
  if (!out && all && count) out = all[0];
  SDL_free(all);
  return out;
}

static void let_go(void) {
  if (used.pad) SDL_CloseGamepad(used.pad);
  else if (used.stick) SDL_CloseJoystick(used.stick);
  used.pad = NULL;
  used.stick = NULL;
  used.glancing = false;
}

static void take(void) {
  const SDL_JoystickID id = choose();
  if (!id || (used.stick && SDL_GetJoystickID(used.stick) == id)) return;
  let_go();
  if (SDL_IsGamepad(id)) {
    used.pad = SDL_OpenGamepad(id);
    used.stick = used.pad ? SDL_GetGamepadJoystick(used.pad) : NULL;
  } else used.stick = SDL_OpenJoystick(id);
  if (!used.stick) SDL_Log("The joystick does not open: %s", SDL_GetError());
}

void stick_start(StickOptions options) {
  used.options = options;
  used.on = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  if (!used.on) { SDL_Log("No joystick: %s", SDL_GetError()); return; }
  take();
}

void stick_stop(void) {
  if (!used.on) return;
  let_go();
  used.on = false;
  SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

static bool mine(SDL_JoystickID which) { return used.stick && SDL_GetJoystickID(used.stick) == which; }

static bool is_view(SDL_Scancode key) { return key >= SDL_SCANCODE_F1 && key <= SDL_SCANCODE_F4; }

bool stick_event(const SDL_Event *e, bool in_menu, SDL_Scancode *key) {
  SDL_Scancode out = SDL_SCANCODE_UNKNOWN;
  bool released = false; // the hat
  if (!used.on) return false;
  if (e->type == SDL_EVENT_JOYSTICK_ADDED) take();
  else if (e->type == SDL_EVENT_JOYSTICK_REMOVED && mine(e->jdevice.which)) { let_go(); take(); }
  else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && used.pad && mine(e->gbutton.which)) out = PAD_KEYS[e->gbutton.button];
  else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_UP && used.pad && mine(e->gbutton.which)) {
    released = is_view(PAD_KEYS[e->gbutton.button]);
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++) if (is_view(PAD_KEYS[i]) && SDL_GetGamepadButton(used.pad, (SDL_GamepadButton)i)) released = false;
  } else if (e->type == SDL_EVENT_JOYSTICK_BUTTON_DOWN && !used.pad && mine(e->jbutton.which)) {
    if (e->jbutton.button < SDL_arraysize(STICK_KEYS)) out = STICK_KEYS[e->jbutton.button];
  } else if (e->type == SDL_EVENT_JOYSTICK_HAT_MOTION && !used.pad && mine(e->jhat.which)) {
    static const struct { Uint8 way; SDL_Scancode key; } HAT[HAT_BUTTONS] = {
      { SDL_HAT_UP, SDL_SCANCODE_F1 }, { SDL_HAT_DOWN, SDL_SCANCODE_F2 }, { SDL_HAT_LEFT, SDL_SCANCODE_F3 }, { SDL_HAT_RIGHT, SDL_SCANCODE_F4 } };
    for (int i = 0; i < HAT_BUTTONS; i++) if (e->jhat.value == HAT[i].way) out = HAT[i].key;
    released = e->jhat.value == SDL_HAT_CENTERED;
  }
  if (in_menu) { // there, one button goes on and one goes back
    const SDL_Scancode back = used.pad ? SDL_SCANCODE_RETURN : SDL_SCANCODE_T;
    out = out == SDL_SCANCODE_SPACE ? SDL_SCANCODE_RETURN : out == back ? SDL_SCANCODE_ESCAPE : SDL_SCANCODE_UNKNOWN;
  } else if (used.options.glance) {
    if (released && used.glancing) out = FRONT;
    if (is_view(out)) used.glancing = out != FRONT;
  }
  *key = out;
  return out != SDL_SCANCODE_UNKNOWN;
}

static double amount(Sint16 value) { return value < 0 ? value / 32768.0 : value / 32767.0; }

StickState stick_read(void) {
  StickState s = { .power = -1 };
  if (!used.on || !used.stick) return s;
  s.there = true;
  if (used.pad) {
    s.roll = amount(SDL_GetGamepadAxis(used.pad, SDL_GAMEPAD_AXIS_LEFTX));
    s.pitch = amount(SDL_GetGamepadAxis(used.pad, SDL_GAMEPAD_AXIS_LEFTY));
    s.push = amount(SDL_GetGamepadAxis(used.pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) - amount(SDL_GetGamepadAxis(used.pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
    s.fire = SDL_GetGamepadButton(used.pad, SDL_GAMEPAD_BUTTON_SOUTH);
  } else {
    s.roll = amount(SDL_GetJoystickAxis(used.stick, 0));
    s.pitch = amount(SDL_GetJoystickAxis(used.stick, 1));
    if (used.options.lever > 0 && used.options.lever <= SDL_GetNumJoystickAxes(used.stick)) s.power = (1 - amount(SDL_GetJoystickAxis(used.stick, used.options.lever - 1))) / 2;
    s.fire = SDL_GetJoystickButton(used.stick, 0);
  }
  s.roll = stick_answer(s.roll, used.options.response);
  s.pitch = stick_answer(s.pitch, used.options.response);
  if (used.options.inverted) s.pitch = -s.pitch;
  return s;
}

// What was pressed in the launcher is not for the game.
static void drop_events(void) { SDL_FlushEvents(SDL_EVENT_JOYSTICK_AXIS_MOTION, SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED); }

StickAbout stick_look(void) {
  StickAbout a;
  SDL_zero(a); // compared as a whole
  if (!SDL_WasInit(SDL_INIT_GAMEPAD) && !SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return a;
  SDL_UpdateJoysticks();
  drop_events();
  if (choose()) take(); else let_go();
  if (!used.stick) return a;
  const char *name = SDL_GetJoystickName(used.stick);
  a.there = true;
  a.pad = used.pad != NULL;
  a.hat = a.pad ? SDL_GamepadHasButton(used.pad, SDL_GAMEPAD_BUTTON_DPAD_UP) : SDL_GetNumJoystickHats(used.stick) > 0;
  a.axes = SDL_clamp(SDL_GetNumJoystickAxes(used.stick), 0, STICK_AXES_MAX);
  SDL_strlcpy(a.name, name ? name : "a joystick", sizeof a.name);
  return a;
}

double stick_axis(int axis) {
  if (!used.stick) return 0;
  SDL_UpdateJoysticks();
  return amount(SDL_GetJoystickAxis(used.stick, axis));
}

void stick_forget(void) {
  let_go();
  if (SDL_WasInit(SDL_INIT_GAMEPAD)) drop_events();
}

double stick_centred(double a) {
  const double size = SDL_fabs(a);
  return size <= DEAD ? 0 : SDL_copysign((size - DEAD) / (1 - DEAD), a);
}

double stick_answer(double a, StickResponse response) {
  static const double BEND[RESPONSES] = { 2.5, 1.6, 1, 0.7, 0.5 };
  const double size = SDL_fabs(a);
  if (response == RESPONSE_NORMAL || size <= DEAD) return a;
  return SDL_copysign(DEAD + (1 - DEAD) * SDL_pow((size - DEAD) / (1 - DEAD), BEND[response]), a);
}
