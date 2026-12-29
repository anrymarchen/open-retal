// The launcher: a standard Windows window shown before the game. Other systems have none yet and
// start with what is saved.
#ifndef ORT_LAUNCHER_H
#define ORT_LAUNCHER_H
#include "settings.h"

// Shows the window with *s and changes it as the player does. false: the player chose to quit.
// root: where override/ is. shot: for checks, NULL, or a prefix to save a picture of each tab to
// (then the window closes by itself).
bool launcher_show(Settings *s, const char *root, const char *shot);

#endif
