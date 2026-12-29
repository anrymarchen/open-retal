// A replacement cockpit picture from override/gfx lies under what the port draws: wherever a
// panel pixel is still the original art, the replacement shows instead (port of
// src/classic/replaced.js). The three small screens are always the port's.
#ifndef ORT_REPLACED_H
#define ORT_REPLACED_H
#include <stdbool.h>
#include <stdint.h>

enum { PANEL_TOP = 112, PANEL_PIXEL = PANEL_TOP * 320 };

// Whether the panel pixel at index i (of the 320x200 picture) is untouched art (320x88).
static inline bool replaced_shows_art(const uint8_t *pixels, const uint8_t *art, int i) {
  if (i < PANEL_PIXEL) return false;
  const int x = i % 320, y = i / 320;
  const bool on_screen = y >= 144 && y < 198 && ((x >= 32 && x < 96) || (x >= 128 && x < 192) || (x >= 224 && x < 288));
  return pixels[i] == art[i - PANEL_PIXEL] && !on_screen;
}

#endif
