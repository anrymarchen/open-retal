// Reader for the original's X.EXE and RETAL.00/01 (port of tools/trial/retal.js). Read-only.
// Things inside X.EXE are found by content, or by their place in the second DOS release passed
// through retal_at, so any known release does (docs/releases.md).
#ifndef ORT_RETAL_H
#define ORT_RETAL_H
#include "util.h"

typedef struct { uint32_t offset; uint8_t type; int32_t packed; } Entry;
typedef struct { Bytes bytes; Entry *entries; int count; } Archive;

typedef struct { uint8_t rgb[16][3]; } Palette;

typedef struct {
  Bytes exe;          // X.EXE whole
  Bytes img;          // and without its header
  Archive archive[2]; // RETAL.00, RETAL.01
  uint8_t face_colours[34][2];
} Game;

enum { MAX_CORNERS = 16 };
typedef struct { uint8_t c, n; uint16_t v[MAX_CORNERS]; int size; } Face; // size: a ball round one point, else 0

// One step of a model's primitive program, kept by its position.
typedef struct {
  int at;
  int next, also, branch; // -1: none
  int16_t test[3];        // vertex numbers of a facing test, -1: none
  int face;               // index in faces, -1: none
  bool gear;              // of the landing gear, drawn only when it is down
} Op;

typedef struct {
  int32_t (*verts)[3];
  int nv;
  Face *faces;
  int nf;
  Op *ops; // in order of position
  int nops;
  int offset, end, entry;
} Model;

// The image after the header of an MZ program.
Bytes retal_load_image(Bytes exe);
// Where this image has what the second DOS release (and the CD's) has at `at`. The release of March
// 1991 is another build, with everything moved.
size_t retal_at(Bytes img, size_t at);
// The directory of an archive of the given size, found in the image.
int retal_find_directory(Bytes img, size_t file_size, Entry **entries);
// The directory of a known RETAL.00 or RETAL.01, whatever X.EXE it comes with; bytes added after its
// end do no harm. 0 when it is none of them.
int retal_known_directory(int archive, Bytes file, Entry **entries);
Bytes retal_decompress(const uint8_t *src, size_t size, size_t limit);
// Four bytes hold the four bit planes of eight pixels, MSB first.
uint8_t *retal_decode_planar(Bytes data, int width, int height, size_t offset);
// Palette n (64 bytes each, numbered from 1) and the flight palette of a theatre.
Palette retal_palette(Bytes img, int n);
Palette retal_flight_palette(Bytes img, int theatre);
// Parses a model at start and checks every reachable path.
Model *retal_parse_model(Bytes data, size_t start, bool allow_empty);

// Reads X.EXE and the two archives. Fails through ort_fail.
void retal_open(Game *game, const char *exe_path, const char *path00, const char *path01);
Bytes retal_resource(const Game *game, int archive, int index);

#endif
