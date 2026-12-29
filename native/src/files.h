// Where the player's own files are (game/, then game-data/) and what they have put in override/
// (port of tools/trial/files.js). Read-only.
#ifndef ORT_FILES_H
#define ORT_FILES_H
#include "retal.h"

enum { NOTES_MAX = 32, OVERRIDES_MAX = 16 };
typedef struct { char text[NOTES_MAX][320]; int count; } Notes;

typedef struct {
  char what[16]; // "cockpit" or "retalAA-NN"
  char file[300];
  Bytes png;
  int width, height, scale_x, scale_y;
} Override;
typedef struct { Override gfx[OVERRIDES_MAX]; int count; Notes notes; } Overrides;

typedef struct { char folder[16]; char path[3][1100]; } Found; // X.EXE or RETAL.EXE, RETAL.00, RETAL.01

// Whether root holds a folder with all three game files.
bool files_locate(const char *root, Found *found, Notes *notes);
// The player's game, ready to read. false with a plain message in error when it is missing,
// incomplete or another version.
bool files_open_game(const char *root, Game *game, Notes *notes, char *error, size_t error_size);
// The width and height from a PNG's first chunk.
bool files_png_size(const uint8_t *bytes, size_t size, uint32_t *width, uint32_t *height);
// A file that cannot be used is left out, with a note saying why.
void files_load_overrides(const char *root, Overrides *out);
const Override *files_override(const Overrides *o, const char *what);

#endif
