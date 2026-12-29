// The system's own menu bar over the game's window, for the settings (asked for by the owner,
// 2026-12-29). Windows only so far: elsewhere menubar_show does nothing and returns false.
#ifndef ORT_MENUBAR_H
#define ORT_MENUBAR_H
#include <SDL3/SDL.h>

// A line of the bar. menu: the heading it is under (lines of one heading follow each other);
// id: what is taken when it is chosen, above 0, or 0 for a separating line.
typedef struct { const char *menu; char label[48]; int id; bool checked, greyed; } MenuItem;

// Puts the bar on the window, or replaces it, keeping the size of what is under it.
bool menubar_show(SDL_Window *window, const MenuItem *items, int count);
void menubar_hide(SDL_Window *window);
int menubar_take(void);
SDL_Keymod menubar_real_mods(SDL_Keymod mods);
void menubar_keep_keys(SDL_Window *window); // the id chosen since the last call, or 0
#endif
