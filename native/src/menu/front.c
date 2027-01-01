// The menu in the window.
#include <string.h>

#include "../files.h"
#include "../scale.h"
#include "front.h"

static MenuData data;
static MenuState state;
static MenuFrame shown; // the spots of the screen last drawn

typedef struct { const char *dir; char path[1400]; } Search;
static void find_log(const char *name, bool is_dir, void *context) {
  Search *s = context;
  if (!is_dir && !SDL_strcasecmp(name, "RETAL.LOG")) snprintf(s->path, sizeof s->path, "%s%s", s->dir, name);
}

// The original's own log, beside the game files; it is optional.
static Bytes read_log(const char *root) {
  Found found;
  Bytes log = { 0 };
  if (!files_locate(root, &found, NULL)) return log;
  char dir[1100];
  snprintf(dir, sizeof dir, "%s", found.path[0]);
  size_t end = strlen(dir);
  while (end && dir[end - 1] != '/' && dir[end - 1] != '\\') end--;
  dir[end] = 0;
  Search search = { dir, "" };
  ort_list(end ? dir : ".", find_log, &search);
  if (search.path[0] && !ort_read_file(search.path, 65536, &log)) log = (Bytes){ 0 };
  return log;
}

static char home[1024];
void front_home(const char *root) { snprintf(home, sizeof home, "%s", root); }

const char *front_file(const char *name, char *path, size_t size) {
  snprintf(path, size, "%s/menu.txt", home);
  if (home[0] && SDL_GetPathInfo(path, NULL)) {
    snprintf(path, size, "%s/%s", home, name);
    return path;
  }
  char *dir = SDL_GetPrefPath(NULL, "openretal");
  if (dir) snprintf(path, size, "%s%s", dir, name);
  const bool found = dir != NULL;
  SDL_free(dir);
  return found ? path : NULL;
}

// Our own file; NULL when the system gives no folder for it.
static const char *saved_path(void) {
  static char path[1200];
  const char *given = SDL_getenv("ORT_SAVE"); // for checks, so that the player's own is left alone
  if (given) return given;
  return front_file("menu.txt", path, sizeof path);
}

bool front_open(const Game *game, const char *root, char *error, size_t error_size) {
  const Bytes log = read_log(root);
  jmp_buf jump;
  if (!ORT_TRY(jump)) {
    snprintf(error, error_size, "The menu could not be read from the game files: %s.", ort_message);
    ORT_END();
    return false;
  }
  menu_load(&data, game, log);
  ORT_END();
  const char *path = saved_path();
  char *text = path ? SDL_LoadFile(path, NULL) : NULL;
  menu_restore(&data, &state, text);
  SDL_free(text);
  state.screen = SCREEN_LOGO;
  return true;
}

static void keep(void) {
  static char text[SAVE_ROOM];
  const size_t n = menu_save(&state, text, sizeof text);
  const char *path = saved_path();
  if (!path || !SDL_SaveFile(path, text, n)) SDL_Log("Progress could not be saved: %s", SDL_GetError());
}

void front_draw(uint8_t pixels[SCREEN_PIXELS], const Palette **palette) {
  menu_draw(&data, &state, pixels, &shown);
  *palette = shown.palette;
}

bool front_key(const SDL_KeyboardEvent *e, MenuKey *key) {
  const SDL_Scancode code = e->scancode;
  if (e->repeat || (e->mod & (SDL_KMOD_ALT | SDL_KMOD_GUI))) return false;
  if (code == SDL_SCANCODE_LSHIFT || code == SDL_SCANCODE_RSHIFT || code == SDL_SCANCODE_LCTRL || code == SDL_SCANCODE_RCTRL ||
    code == SDL_SCANCODE_TAB || code == SDL_SCANCODE_F12) return false;
  *key = (MenuKey){ .kind = MK_OTHER, .remove = (e->mod & (SDL_KMOD_CTRL | SDL_KMOD_SHIFT)) != 0 };
  if (e->key >= 32 && e->key < 127) key->ch = (char)e->key;
  if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_0) { key->kind = MK_DIGIT; key->number = ((int)(code - SDL_SCANCODE_1) + 1) % 10; }
  else if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_0) { key->kind = MK_DIGIT; key->number = ((int)(code - SDL_SCANCODE_KP_1) + 1) % 10; }
  else if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F9) { key->kind = MK_FUNCTION; key->number = (int)(code - SDL_SCANCODE_F1) + 1; }
  else if (code == SDL_SCANCODE_ESCAPE) key->kind = MK_ESCAPE;
  else if (code == SDL_SCANCODE_RETURN || code == SDL_SCANCODE_KP_ENTER) key->kind = MK_ENTER;
  else if (code == SDL_SCANCODE_BACKSPACE) key->kind = MK_BACKSPACE;
  else if (code == SDL_SCANCODE_Y) key->kind = MK_Y;
  else if (code == SDL_SCANCODE_N) key->kind = MK_N;
  return true;
}

bool front_click(SDL_Window *window, const SDL_MouseButtonEvent *e, MenuKey *key) {
  int w, h, pw, ph;
  if (!SDL_GetWindowSize(window, &w, &h) || !SDL_GetWindowSizeInPixels(window, &pw, &ph) || w <= 0 || h <= 0) return false;
  const Placement p = place_picture(pw, ph);
  if (p.w <= 0 || p.h <= 0) return false;
  const double x = ((double)e->x * pw / w - (double)p.x) * SCREEN_W / (double)p.w, y = ((double)e->y * ph / h - (double)p.y) * SCREEN_H / (double)p.h;
  for (int i = shown.spot_count - 1; i >= 0; i--) {
    const Spot *s = &shown.spots[i];
    if (x >= s->x && x < s->x + s->w && y >= s->y && y < s->y + s->h) {
      *key = s->key;
      key->remove = e->button == SDL_BUTTON_RIGHT || (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
      return true;
    }
  }
  return false;
}

static double waited;
void front_wait(double ms) {
  waited += ms;
  if (!menu_lasts(state.screen) || waited < menu_lasts(state.screen)) return;
  waited = 0;
  menu_timeout(&data, &state);
}

Fly front_press(MenuKey key) {
  waited = 0;
  const Fly fly = menu_press(&data, &state, key);
  keep();
  return fly;
}

void front_debrief(const FlightResult *result) {
  menu_debrief(&data, &state, result);
  waited = 0;
  keep();
}

const MenuState *front_state(void) { return &state; }
void front_unlock(bool on, int phase, int finale) {
  state.unlocked = on;
  state.phase = phase;
  state.finale = (Finale)finale;
}
// F78E: not Arizona's first.
bool front_enemy_base(int theatre, int base) { return base >= 0 && (theatre || base) && data.campaign.enemy_bases[theatre] >> base & 1; }
int front_base_count(int theatre) { return data.base_count[theatre]; }
const MissionText *front_mission(int id) { return &data.missions[id]; }
