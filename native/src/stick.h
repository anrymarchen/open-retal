// The player's joystick or gamepad, through SDL: one device, plugged in at any time. Buttons act as keys.
#ifndef ORT_STICK_H
#define ORT_STICK_H
#include <SDL3/SDL.h>

// As the arrows have it: roll + to the right, pitch + pulled back (nose up), -1 to 1 and untouched: dead zones belong
// to whoever flies. power: the throttle lever, 0 to 1, or less than 0 for none. push: a gamepad's triggers, -1 to 1.
typedef struct { bool there; double roll, pitch, power, push; bool fire; } StickState;

void stick_start(int lever, bool inverted); // lever: the axis of the throttle, counted from 1, or 0 for none
void stick_stop(void);
// Every event goes here. True if a button went down: *key is what the keyboard has for it.
bool stick_event(const SDL_Event *event, bool in_menu, SDL_Scancode *key);
StickState stick_read(void);
bool stick_find(char *name, size_t room); // the device that would be used
double stick_centred(double amount);      // with a dead zone, and the rest stretched to the full way

#endif
