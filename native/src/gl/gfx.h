// Drawing with the graphics card: the world as src/highres/renderer.js draws it with WebGL 2,
// here with OpenGL ES 3 or, where there is none, OpenGL 3.3, and the HUD and panel over it.
#ifndef ORT_GFX_H
#define ORT_GFX_H
#include <SDL3/SDL.h>

#include "../picture.h"
#include "../scale.h"

typedef struct Gfx Gfx;

// A window that can draw with the graphics card. NULL where the computer cannot, with why in
// error; then nothing is left open.
Gfx *gfx_open(const char *title, int w, int h, SDL_WindowFlags flags, SDL_Window **window, char *error, size_t error_size);
void gfx_close(Gfx *gfx);
const char *gfx_describe(const Gfx *gfx); // the card and the kind of OpenGL

// How the picture is drawn.
typedef struct {
  int look;           // LOOKS (highres/shared.h), or -1 for the original colours
  bool full;          // at the screen's own pixels, else 320x200
  bool shadows, shallows, ground, clouds; // the soft ones; looks only
  double time;        // seconds, for the water
  bool plain_water;   // no waves or glints; looks only
  // Rough test options, ours (gl/edges.h). smooth: the 3D view drawn twice as large and shrunk, at
  // full resolution only; the others in the looks only.
  bool smooth, corners, edge_lines;
  bool cloud_shadows; // the clouds' soft shade on ground and things
  bool tinted_shadows; // the things' shadows keep the colour under them (experiment)
  const uint8_t *flat; // a whole 320x200 screen to show instead of the scene, or NULL
  const Palette *flat_palette; // of flat, or NULL: the theatre's
  int tint[3];         // added to red, green and blue of the whole picture, each -255 to 255 (blackout)
} GfxOptions;

// A replacement cockpit picture: its panel part is the top rows of the image.
typedef struct { unsigned texture; int w, h, rows; } GfxArt;
GfxArt gfx_art(Gfx *gfx, SDL_Surface *surface, int rows);

// Draws one picture into an image of w x h pixels kept by gfx; black around the picture.
bool gfx_picture(Gfx *gfx, const ClassicData *data, const Scene *scene, const GfxOptions *options,
  const GfxArt *art, int w, int h);
// Shows it in the window; false, with SDL's error set, when the card reports one.
bool gfx_present(Gfx *gfx, SDL_Window *window);
// Reads it back: RGBA, the top row first.
bool gfx_read(Gfx *gfx, uint8_t *rgba);

#endif
