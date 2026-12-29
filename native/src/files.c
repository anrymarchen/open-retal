#include "files.h"
#include "flight.h"

#include <ctype.h>
#include <string.h>

static const char *const NEEDED[3] = { "X.EXE", "RETAL.00", "RETAL.01" };
static const char *const FOLDERS[2] = { "game", "game-data" };
static const char OTHER_EXE[] = "RETAL.EXE"; // the program's name in the release of March 1991
static const char *const TESTED_EXE[] = { // docs/releases.md
  "61d2105a408f21f7779b61977cb3ee5ec27ec1e8dbc254feff4030475503f951", // floppy
  "10d2dc57964740a73404e2fc03ec29f95c04550c32433ce5143bb7970560b71f", // CD
  "e47717e4dc5f3903a45aa305a1839e21be0e030439984230513cac5ddd259b2c", // March 1991
  "95d0455fed2ff153cdb7736319fd8db83f7be690fd060bf269d80b3b49ec017a", // the same, changed to run from any folder
  "dc50aa9e16749ed1fec4a296487f3c5cae2c09f2420747cdb9f2b6f51184db26", // floppy, April 1991
};

#define NOTE(notes, ...) do { if ((notes)->count < NOTES_MAX) snprintf((notes)->text[(notes)->count++], sizeof (notes)->text[0], __VA_ARGS__); } while (0)

static bool same_name(const char *a, const char *b) {
  for (; *a && *b; a++, b++) if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return false;
  return !*a && !*b;
}

typedef struct { const char *dir; Found *found; int have[3], other; } Present;
static void present_one(const char *name, bool is_dir, void *context) {
  Present *p = context;
  if (is_dir) return;
  if (!p->have[0] && same_name(name, OTHER_EXE)) { // X.EXE is taken if both are there
    snprintf(p->found->path[0], sizeof p->found->path[0], "%s/%s", p->dir, name);
    p->other = 1;
  }
  for (int i = 0; i < 3; i++) if (!p->have[i] && same_name(name, NEEDED[i])) {
    snprintf(p->found->path[i], sizeof p->found->path[i], "%s/%s", p->dir, name);
    p->have[i] = 1;
  }
}

bool files_locate(const char *root, Found *found, Notes *notes) {
  for (int f = 0; f < 2; f++) {
    char dir[1024];
    snprintf(dir, sizeof dir, "%s/%s", root, FOLDERS[f]);
    Present p = { dir, found, { 0 }, 0 };
    ort_list(dir, present_one, &p);
    if (p.other) p.have[0] = 1;
    const int have = p.have[0] + p.have[1] + p.have[2];
    if (have == 3) { snprintf(found->folder, sizeof found->folder, "%s", FOLDERS[f]); return true; }
    if (!have || !notes) continue;
    char there[64] = "", missing[64] = "";
    for (int i = 0; i < 3; i++) {
      char *list = p.have[i] ? there : missing;
      const size_t used = strlen(list);
      snprintf(list + used, 64 - used, "%s%s", used ? ", " : "", NEEDED[i]);
    }
    NOTE(notes, "%s/ has only %s: %s missing, so it is not used.", FOLDERS[f], there, missing);
  }
  return false;
}

bool files_open_game(const char *root, Game *game, Notes *notes, char *error, size_t error_size) {
  Found found;
  notes->count = 0;
  if (!files_locate(root, &found, notes)) {
    snprintf(error, error_size, "Game files not found%s. Put %s (or %s), %s and %s from your own copy of the original game in the game/ folder.",
      notes->count ? " (some are there, not all)" : "", NEEDED[0], OTHER_EXE, NEEDED[1], NEEDED[2]);
    return false;
  }
  jmp_buf jump;
  if (!ORT_TRY(jump)) {
    ORT_END();
    snprintf(error, error_size, "The files in %s/ are another version of the original game, or damaged; this port cannot read them. (%s)", found.folder, ort_message);
    return false;
  }
  retal_open(game, found.path[0], found.path[1], found.path[2]);
  static FlightTables tables;
  flight_load_tables(&tables, game->exe); // fails early on a version with other tables
  ORT_END();
  char hex[65];
  ort_sha256(game->exe.data, game->exe.size, hex);
  bool tested = false;
  for (size_t i = 0; i < sizeof TESTED_EXE / sizeof TESTED_EXE[0]; i++) tested = tested || !strcmp(hex, TESTED_EXE[i]);
  if (!tested) NOTE(notes, "The game's program is none of the releases this port was tested with; some things may be wrong.");
  return true;
}

// ---- override/ --------------------------------------------------------------
enum { MAX_BYTES = 8 << 20, MAX_SCALE = 8 };

bool files_png_size(const uint8_t *bytes, size_t size, uint32_t *width, uint32_t *height) {
  static const uint8_t head[16] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 0x0d, 'I', 'H', 'D', 'R' };
  if (size < 33 || memcmp(bytes, head, sizeof head)) return false;
  uint32_t v[2];
  for (int i = 0; i < 2; i++) {
    const uint8_t *p = bytes + 16 + 4 * i;
    v[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
  }
  *width = v[0];
  *height = v[1];
  return true;
}

// Picture resources that can be replaced, with the sizes of the original (a PNG may be any whole
// multiple of one, across and down separately).
static const char *const SCREENS[] = { "00-01", "00-04", "00-05", "00-06", "00-07", "01-04", "01-05", "01-06", "01-07" };

static bool whole(uint32_t size, int base) { return size % (uint32_t)base == 0 && size / (uint32_t)base >= 1 && size / (uint32_t)base <= MAX_SCALE; }

typedef struct { const char *root; const char *kind; Overrides *out; } Listing;

static void gfx_one(const char *name, bool is_dir, void *context) {
  Listing *l = context;
  Overrides *out = l->out;
  if (same_name(name, "readme.txt") || name[0] == '.') return;
  char file[300];
  snprintf(file, sizeof file, "override/gfx/%.270s", name);
#define SKIP(...) do { char why[200]; snprintf(why, sizeof why, __VA_ARGS__); NOTE(&out->notes, "%.90s not used, the original is shown: %.150s.", file, why); return; } while (0)
  // retal0N-NN.png
  char stem[16] = "";
  const bool named = strlen(name) == 14 && !is_dir;
  if (named) {
    for (int i = 0; i < 14; i++) stem[i] = (char)tolower((unsigned char)name[i]);
  }
  if (!named || strncmp(stem, "retal0", 6) || (stem[6] != '0' && stem[6] != '1') || stem[7] != '-' || !isdigit((unsigned char)stem[8])
      || !isdigit((unsigned char)stem[9]) || strcmp(stem + 10, ".png")) SKIP("the name is not retalAA-NN.png (see docs/override.md)");
  stem[10] = 0;
  const bool cockpit = !strcmp(stem, "retal00-08");
  bool screen = false;
  for (size_t i = 0; i < sizeof SCREENS / sizeof SCREENS[0]; i++) if (!strcmp(stem + 5, SCREENS[i])) screen = true;
  if (!cockpit && !screen) SKIP("replacing this picture is not supported yet");
  if (out->count >= OVERRIDES_MAX) return;
  char full[1400];
  snprintf(full, sizeof full, "%s/override/gfx/%s", l->root, name);
  Override *o = &out->gfx[out->count];
  if (!ort_read_file(full, MAX_BYTES, &o->png)) SKIP("it cannot be read, or is larger than 8 MB");
  uint32_t w, h;
  if (!files_png_size(o->png.data, o->png.size, &w, &h)) SKIP("it is not a PNG file");
  int bw = 320, bh = cockpit ? 276 : 200;
  if (cockpit && !(whole(w, bw) && whole(h, bh))) bh = 88; // the panel alone
  if (!(whole(w, bw) && whole(h, bh)))
    SKIP("it is %ux%u; it must be %s times 1 to %d", (unsigned)w, (unsigned)h, cockpit ? "320x276 or 320x88" : "320x200", MAX_SCALE);
  snprintf(o->what, sizeof o->what, "%s", cockpit ? "cockpit" : stem);
  snprintf(o->file, sizeof o->file, "%s", file);
  o->width = (int)w; o->height = (int)h; o->scale_x = (int)w / bw; o->scale_y = (int)h / bh;
  out->count++;
#undef SKIP
}

static void other_one(const char *name, bool is_dir, void *context) {
  Listing *l = context;
  (void)is_dir;
  if (same_name(name, "readme.txt") || name[0] == '.') return;
  NOTE(&l->out->notes, "override/%s/%.200s not used: replacing %s is not supported yet.", l->kind, name, l->kind);
}

void files_load_overrides(const char *root, Overrides *out) {
  static const char *const KINDS[] = { "gfx", "sound", "music", "models", "text" };
  memset(out, 0, sizeof *out);
  for (int k = 0; k < 5; k++) {
    char dir[1100];
    snprintf(dir, sizeof dir, "%s/override/%s", root, KINDS[k]);
    Listing l = { root, KINDS[k], out };
    ort_list(dir, k ? other_one : gfx_one, &l);
  }
}

const Override *files_override(const Overrides *o, const char *what) {
  const Override *found = NULL;
  for (int i = 0; i < o->count; i++) if (!strcmp(o->gfx[i].what, what)) found = &o->gfx[i];
  return found;
}
