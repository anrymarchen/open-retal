// override/ handling and the replaced cockpit, on files of our own.
#include <string.h>

#include "check.h"
#include "files.h"
#include "replaced.h"
#include "text.h"

#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0777)
#endif

// The start of a PNG: enough for its size, which is all the library looks at.
static void png(const char *path, unsigned w, unsigned h) {
  uint8_t b[33] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 0x0d, 'I', 'H', 'D', 'R' };
  for (int i = 0; i < 4; i++) { b[16 + i] = (uint8_t)(w >> (24 - 8 * i)); b[20 + i] = (uint8_t)(h >> (24 - 8 * i)); }
  FILE *f = ort_fopen(path, "wb");
  if (f) { fwrite(b, 1, sizeof b, f); fclose(f); }
}

int main(void) {
  make_dir("override-test");
  make_dir("override-test/override");
  make_dir("override-test/override/gfx");
  png("override-test/override/gfx/retal00-08.png", 1280, 440);
  png("override-test/override/gfx/retal00-01.png", 321, 200);
  png("override-test/override/gfx/retal00-09.png", 320, 200);
  png("override-test/override/gfx/cockpit.png", 320, 88);
  static Overrides o;
  files_load_overrides("override-test", &o);
  CHECK_INT(o.count, 1);
  CHECK_INT(o.notes.count, 3);
  const Override *c = files_override(&o, "cockpit");
  CHECK_INT(c != NULL, 1);
  if (c) { CHECK_INT(c->scale_x, 4); CHECK_INT(c->scale_y, 5); }

  static uint8_t pixels[64000], art[320 * 88];
  CHECK_INT(replaced_shows_art(pixels, art, 0), 0);                  // above the panel
  CHECK_INT(replaced_shows_art(pixels, art, PANEL_PIXEL), 1);
  CHECK_INT(replaced_shows_art(pixels, art, 150 * 320 + 40), 0);     // a screen
  pixels[PANEL_PIXEL] = 1;
  CHECK_INT(replaced_shows_art(pixels, art, PANEL_PIXEL), 0);        // drawn over

  // A string: two codes before it, a phrase in the middle, the last letter marked.
  static uint8_t img[0x6000];
  const uint8_t text[] = { 1, 2, 'A', 0x70, 'C' | 0x80 }, phrase[] = { 'B', 'B' | 0x80 };
  memcpy(img + 16, text, sizeof text);
  memcpy(img + 64, phrase, sizeof phrase);
  img[0x5ce8 + 2 * 0x70] = 64;
  char out[32];
  text_read((Bytes){ img, sizeof img }, 16, out, sizeof out);
  CHECK_INT(strcmp(out, "ABBC"), 0);
  return failures != 0;
}
