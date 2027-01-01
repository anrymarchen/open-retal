// The player's joystick or gamepad, through SDL: one device, plugged in at any time. Buttons act as keys.
#ifndef ORT_STICK_H
#define ORT_STICK_H
#include <SDL3/SDL.h>

// As the arrows have it: roll + to the right, pitch + pulled back (nose up), -1 to 1 and untouched: dead zones belong
// to whoever flies. power: the throttle lever, 0 to 1, or less than 0 for none. push: a gamepad's triggers, -1 to 1.
typedef struct { bool there; double roll, pitch, power, push; bool fire; } StickState;

// How strongly it answers near the middle. All the way is all the way with each, and RESPONSE_NORMAL changes nothing.
typedef enum { RESPONSE_VERY_LOW, RESPONSE_LOW, RESPONSE_NORMAL, RESPONSE_HIGH, RESPONSE_VERY_HIGH, RESPONSES } StickResponse;
typedef struct {
  int lever;     // the axis of the throttle, counted from 1, or 0 for none
  bool inverted; // pushed forward it climbs
  bool glance;   // the hat's view lasts while the hat is held, then the front view comes back
  StickResponse response;
} StickOptions;

void stick_start(StickOptions options);
void stick_stop(void);
// Every event goes here. True if a button went down, or a hat that glances was let go: *key is what the keyboard has for it.
bool stick_event(const SDL_Event *event, bool in_menu, SDL_Scancode *key);
StickState stick_read(void);

// For the launcher: the device that would be used, opened so that its axes can be watched.
enum { STICK_AXES_MAX = 8 };
typedef struct { bool there, pad, hat; int axes; char name[160]; } StickAbout; // pad: a gamepad; hat: or a gamepad's cross
StickAbout stick_look(void);
double stick_axis(int axis); // counted from 0, -1 to 1, as it is now
void stick_forget(void);     // when the launcher closes

double stick_centred(double amount);      // with a dead zone, and the rest stretched to the full way
double stick_answer(double amount, StickResponse response); // the dead zone stays as wide as it is

#endif
