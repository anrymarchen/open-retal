// The menu in the window: its data, keys and mouse, and what is kept between visits, in our own
// folder of the user's app data. The player's game files are only read.
#ifndef ORT_FRONT_H
#define ORT_FRONT_H
#include <SDL3/SDL.h>

#include "menu.h"

// root: where game/ is. false, with why in error, when the menu's data cannot be read.
// Where one of our own files is kept: the user's folder, or the game's own once there is a menu.txt
// in it. NULL when the system gives no folder. front_home: the game's folder.
void front_home(const char *root);
const char *front_file(const char *name, char *path, size_t size);
bool front_open(const Game *game, const char *root, char *error, size_t error_size);
void front_draw(uint8_t pixels[SCREEN_PIXELS], const Palette **palette);
// A key or a click as the menu takes it; false when it is none of the menu's.
bool front_key(const SDL_KeyboardEvent *e, MenuKey *key);
bool front_click(SDL_Window *window, const SDL_MouseButtonEvent *e, MenuKey *key);
Fly front_press(MenuKey key); // kept at once
void front_wait(double ms); // time passes: the opening goes on by itself
void front_debrief(const FlightResult *result);
const MenuState *front_state(void);
// Offer a phase of the war, whatever the rank and what was flown; finale: how the war went, for its last mission.
void front_unlock(bool on, int phase, int finale);
const MissionText *front_mission(int id);
bool front_enemy_base(int theatre, int base); // base -1: none
int front_base_count(int theatre);

#endif
