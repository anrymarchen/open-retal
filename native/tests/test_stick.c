// A made-up joystick and gamepad, of SDL's own.
#include "stick.h"
#include <math.h>
#include <stdio.h>

static int failures;
#define CHECK(ok) do { if (!(ok)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #ok); failures++; } } while (0)

static SDL_Scancode last_key(bool in_menu) {
  SDL_Event e;
  SDL_Scancode key, out = SDL_SCANCODE_UNKNOWN;
  while (SDL_PollEvent(&e)) if (stick_event(&e, in_menu, &key)) out = key;
  return out;
}

static SDL_JoystickID plug(SDL_JoystickType type, int axes, int buttons, int hats) {
  SDL_VirtualJoystickDesc d;
  SDL_INIT_INTERFACE(&d);
  d.type = (Uint16)type, d.naxes = (Uint16)axes, d.nbuttons = (Uint16)buttons, d.nhats = (Uint16)hats, d.name = "made up";
  const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
  if (!id) printf("virtual joystick: %s\n", SDL_GetError());
  return id;
}

int main(void) {
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  // Only the made-up ones, whatever is plugged in here.
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0"), SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0"), SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "0");
  SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "0"), SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0"), SDL_SetHint(SDL_HINT_JOYSTICK_GAMEINPUT, "0");
  SDL_Init(SDL_INIT_VIDEO);
  stick_start((StickOptions){ .lever = 4, .inverted = true, .response = RESPONSE_NORMAL });
  CHECK(!stick_read().there);
  CHECK(stick_read().power < 0);

  // Plugged in while flying.
  const SDL_JoystickID id = plug(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 4, 12, 1);
  last_key(false);
  SDL_Joystick *j = SDL_OpenJoystick(id);
  CHECK(stick_read().there);
  SDL_SetJoystickVirtualAxis(j, 0, 32767);
  SDL_SetJoystickVirtualAxis(j, 1, 32767);
  SDL_SetJoystickVirtualAxis(j, 3, -32768);
  SDL_SetJoystickVirtualButton(j, 0, true);
  CHECK(last_key(false) == SDL_SCANCODE_SPACE);
  StickState s = stick_read();
  CHECK(s.roll == 1 && s.pitch == -1 && s.power == 1 && s.fire); // turned over, as asked for
  SDL_SetJoystickVirtualButton(j, 1, true);
  CHECK(last_key(false) == SDL_SCANCODE_T);
  SDL_SetJoystickVirtualButton(j, 1, false);
  last_key(false);
  SDL_SetJoystickVirtualButton(j, 1, true);
  CHECK(last_key(true) == SDL_SCANCODE_ESCAPE);
  SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_LEFT);
  CHECK(last_key(false) == SDL_SCANCODE_F3);
  SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_CENTERED);
  CHECK(last_key(false) == SDL_SCANCODE_UNKNOWN); // the view stays

  // What the launcher offers goes by what the device has.
  StickAbout about = stick_look();
  CHECK(about.there && !about.pad && about.hat && about.axes == 4);
  CHECK(stick_axis(3) == -1 && stick_axis(2) == 0);

  // Pulled out, and a gamepad instead.
  SDL_CloseJoystick(j);
  SDL_DetachVirtualJoystick(id);
  last_key(false);
  CHECK(!stick_read().there && !stick_look().there);
  const SDL_JoystickID bare = plug(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 2, 2, 0);
  about = stick_look();
  CHECK(about.there && !about.hat && about.axes == 2);
  SDL_DetachVirtualJoystick(bare);
  last_key(false);
  const SDL_JoystickID pad = plug(SDL_JOYSTICK_TYPE_GAMEPAD, SDL_GAMEPAD_AXIS_COUNT, SDL_GAMEPAD_BUTTON_COUNT, 0);
  last_key(false);
  j = SDL_OpenJoystick(pad);
  CHECK(stick_read().there);
  SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
  SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
  SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_EAST, true);
  CHECK(last_key(false) == SDL_SCANCODE_RETURN);
  s = stick_read();
  CHECK(s.push > 0.9 && s.power < 0);
  about = stick_look();
  CHECK(about.pad && about.hat);

  CHECK(stick_centred(0.1) == 0 && stick_centred(-1) == -1 && stick_centred(1) == 1 && fabs(stick_centred(4 / 7.0) - 0.5) < 1e-9);
  stick_stop();
  CHECK(!stick_read().there);

  // A look to the side for as long as the hat is held, or a gamepad's cross.
  SDL_CloseJoystick(j);
  SDL_DetachVirtualJoystick(pad);
  stick_start((StickOptions){ .glance = true, .response = RESPONSE_LOW });
  const SDL_JoystickID hat = plug(SDL_JOYSTICK_TYPE_FLIGHT_STICK, 4, 12, 1);
  last_key(false);
  j = SDL_OpenJoystick(hat);
  SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_RIGHT);
  CHECK(last_key(false) == SDL_SCANCODE_F4);
  SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_RIGHTDOWN);
  CHECK(last_key(false) == SDL_SCANCODE_UNKNOWN);
  SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_CENTERED);
  CHECK(last_key(false) == SDL_SCANCODE_F1);
  SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_UP);
  CHECK(last_key(false) == SDL_SCANCODE_F1);
  SDL_SetJoystickVirtualHat(j, 0, SDL_HAT_CENTERED);
  CHECK(last_key(false) == SDL_SCANCODE_UNKNOWN); // in front already: no second click
  SDL_SetJoystickVirtualAxis(j, 0, 16384);
  last_key(false);
  CHECK(stick_read().roll > 1 / 7.0 && stick_read().roll < 0.45);
  SDL_CloseJoystick(j);
  SDL_DetachVirtualJoystick(hat);
  last_key(false);
  const SDL_JoystickID cross = plug(SDL_JOYSTICK_TYPE_GAMEPAD, SDL_GAMEPAD_AXIS_COUNT, SDL_GAMEPAD_BUTTON_COUNT, 0);
  last_key(false);
  j = SDL_OpenJoystick(cross);
  SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_LEFT, true);
  CHECK(last_key(false) == SDL_SCANCODE_F3);
  SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_DPAD_LEFT, false);
  CHECK(last_key(false) == SDL_SCANCODE_F1);
  stick_stop();
  for (int r = 0; r < RESPONSES; r++) {
    CHECK(fabs(stick_answer(-1, (StickResponse)r) + 1) < 1e-9 && stick_answer(0.1, (StickResponse)r) == 0.1);
    CHECK(!r || stick_answer(0.5, (StickResponse)r) > stick_answer(0.5, (StickResponse)(r - 1)));
  }
  CHECK(stick_answer(0.3, RESPONSE_NORMAL) == 0.3);
  if (failures) printf("%d failures\n", failures);
  return failures != 0;
}
