// The launcher as a plain Win32 window: tabs, and under each the standard controls, stacked.
#include <stdio.h>
#include <string.h>

#include "window.h"
#include "sound/roland.h"
#include "stick.h"

#ifndef _WIN32
bool launcher_show(Settings *s, const char *root, const char *shot) { (void)s; (void)root; (void)shot; return true; }
#else
#define WIN32_LEAN_AND_MEAN
#include <SDL3/SDL.h>
#include <windows.h>
#define WIDE_(text) L##text
#define WIDE(text) WIDE_(text) // of OPENRETAL, the name and version from CMakeLists.txt
#include <commctrl.h>
#include <shellapi.h>

enum { PAGE_PICTURE, PAGE_FLIGHT, PAGE_CONTROLS, PAGE_SOUND, PAGE_EXTRAS, PAGE_COUNT };
enum { ANY = 7, ORIG = 1 << LOOK_ORIGINAL, ENH = 1 << LOOK_ENHANCED, PLUS = 1 << LOOK_PLUS };
typedef enum { C_RADIO, C_CHECK, C_COMBO, C_BUTTON, C_NOTE, C_ROMS, C_STICK, C_AXES, C_TOGGLE } Kind; // C_ROMS: what the MT-32 is missing; C_STICK: the joystick found; C_AXES: how its axes stand
typedef enum { N_NOTHING, N_DEVICE, N_JOYSTICK, N_PAD, N_HAT, N_LEVER } Needs; // what the device plugged in must have
// options: of a list, separated by '|'; value: of a radio button.
// when: shown only while that setting is not 0; 0 (the look) for always.
typedef struct { Kind kind; int page, looks; bool advanced; const char *label; int key, value; const char *options; int when; Needs needs; } Item;

enum { ID_TABS = 90, ID_FIRST = 100, ID_DEFAULTS = 200, ID_FOLDERS = 201, ID_GRAPHICS = 202, ID_SCENERY = 203, ID_LOUD_EFFECTS = 204, ID_LOUD_MUSIC = 205, ID_LOUD_REPLACED = 206, ID_ROMS = 207 };

#define E(k) (SET_ENHANCED + (k))
#define P(k) (SET_PLUS + (k))
#define ADV(looks, K) \
  { C_COMBO, PAGE_PICTURE, looks, true, "Resolution", K(ADV_FULL), 0, "Original (320 x 200)|Full" }, \
  { C_CHECK, PAGE_PICTURE, looks, true, "Maximum view distance", K(ADV_FAR), 0, NULL }, \
  { C_CHECK, PAGE_PICTURE, looks, true, "Soft shadows", K(ADV_SHADOWS), 0, NULL }, \
  { C_CHECK, PAGE_PICTURE, looks, true, "Soft shallows", K(ADV_SHALLOWS), 0, NULL }, \
  { C_CHECK, PAGE_PICTURE, looks, true, "Soft ground", K(ADV_GROUND), 0, NULL }, \
  { C_CHECK, PAGE_PICTURE, looks, true, "Soft clouds", K(ADV_CLOUDS), 0, NULL }, \
  { C_CHECK, PAGE_PICTURE, looks, true, "Soft cloud shadows", K(ADV_CLOUD_SHADOWS), 0, NULL }, \
  { C_COMBO, PAGE_PICTURE, looks, true, "Ground clutter", K(ADV_CLUTTER), 0, "None|Classic|Fading" }, \
  { C_COMBO, PAGE_PICTURE, looks, true, "Landing gear", K(ADV_GEAR), 0, "Classic|Animated" }, \
  { C_CHECK, PAGE_PICTURE, looks, true, "Edge treatment (experimental)", K(ADV_EDGES), 0, NULL }

#pragma GCC diagnostic ignored "-Wmissing-field-initializers" // most are never held back
static const Item ITEMS[] = {
  { C_RADIO, PAGE_PICTURE, ANY, false, "Original", SET_LOOK, LOOK_ORIGINAL, NULL },
  { C_RADIO, PAGE_PICTURE, ANY, false, "Enhanced", SET_LOOK, LOOK_ENHANCED, NULL },
  { C_RADIO, PAGE_PICTURE, ANY, false, "Enhanced+", SET_LOOK, LOOK_PLUS, NULL },
  { C_CHECK, PAGE_PICTURE, ANY, false, "Full screen", SET_FULLSCREEN, 0, NULL },
  { C_CHECK, PAGE_PICTURE, ORIG, false, "100% vanilla experience: disable all enhancements", SET_VANILLA, 0, NULL },
  { C_TOGGLE, PAGE_PICTURE, ANY, false, "Advanced settings", 0, 0, NULL },
  { C_COMBO, PAGE_PICTURE, PLUS, true, "Scenery", SET_SCENERY, 0, "Random each sortie|Misty morning|Sunset ride|Clear skies" },
  { C_COMBO, PAGE_PICTURE, ORIG, true, "Resolution", SET_ORIGINAL_FULL, 0, "Original (320 x 200)|Full" },
  { C_CHECK, PAGE_PICTURE, ORIG, true, "Maximum view distance", SET_ORIGINAL_FAR, 0, NULL },
  { C_CHECK, PAGE_PICTURE, ORIG, true, "Plane shadows", SET_PLANE_SHADOWS, 0, NULL },
  { C_COMBO, PAGE_PICTURE, ORIG, true, "Ground clutter", SET_ORIGINAL_CLUTTER, 0, "None|Classic" },
  { C_COMBO, PAGE_PICTURE, ORIG, true, "Landing gear", SET_ORIGINAL_GEAR, 0, "Classic|Animated" },
  ADV(ENH, E),
  { C_CHECK, PAGE_PICTURE, ENH, true, "Textured water", SET_ENHANCED_WATER, 0, NULL },
  ADV(PLUS, P),
  { C_BUTTON, PAGE_PICTURE, ANY, true, "Defaults for this look", ID_DEFAULTS, 0, NULL },
  { C_NOTE, PAGE_FLIGHT, ORIG, false, "\"100% vanilla experience\" is on (Picture tab): what is grey is not used.\n", 0, 0, NULL, SET_VANILLA },
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Steps", SET_ORIGINAL_FLIGHT, 0, "Smooth|Original steps" },
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Turn speed", SET_TURN, 0, "40 frames a second|20 frames a second|12 frames a second|Once a frame" },
  { C_NOTE, PAGE_FLIGHT, ANY, false, "Turn speed has no effect with the original steps.", 0, 0, NULL },
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Zulu Alert enemies", SET_SCATTER, 0, "Fixed places (original)|Random places" },
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Number of enemies", SET_ENEMIES, 0, "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20|21|22|23|24|25|26|27|28|29|30|31|32|33|34|35|36|37|38|39|40|41|42|43|44|45|46|47|48|49|50|51|52|53|54|55|56|57|58|59|60|61|62|63|64", SET_SCATTER },
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Ammunition", SET_ZULU_AMMO, 0, "Limited|Unlimited", SET_SCATTER },
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Start", SET_GROUND, 0, "In the air|On the ground", SET_SCATTER },
  { C_NOTE, PAGE_FLIGHT, ANY, false, "\nEnhancements", 0, 0, NULL }, // what changes play; what only changes the picture is in its Advanced settings
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Flight model", SET_MODEL, 0, "Classic|Advanced" },
  { C_CHECK, PAGE_FLIGHT, ANY, false, "Plane damage and debris", SET_DAMAGE, 0, NULL },
  { C_CHECK, PAGE_FLIGHT, ANY, false, "Black screen after a crash", SET_BLACK, 0, NULL },
  { C_COMBO, PAGE_FLIGHT, ANY, false, "Mission hints (O)", SET_HINTS, 0, "Classic (none)|Enabled" },
  { C_COMBO, PAGE_CONTROLS, ANY, false, "Device", SET_DEVICE, 0, "Keyboard|Keyboard and joystick" },
  { C_STICK, PAGE_CONTROLS, ANY, false, "", 0, 0, NULL, SET_DEVICE },
  { C_AXES, PAGE_CONTROLS, ANY, false, "", 0, 0, NULL, SET_DEVICE, N_JOYSTICK },
  { C_COMBO, PAGE_CONTROLS, ANY, false, "Throttle lever", SET_LEVER, 0, "None|Axis 3|Axis 4|Axis 5|Axis 6|Axis 7|Axis 8", SET_DEVICE, N_LEVER },
  { C_COMBO, PAGE_CONTROLS, ANY, false, "Sensitivity", SET_RESPONSE, 0, "Very low|Low|Normal|High|Very high", SET_DEVICE, N_DEVICE },
  { C_COMBO, PAGE_CONTROLS, ANY, false, "View hat", SET_HAT, 0, "Changes the view|Looks while held", SET_DEVICE, N_HAT },
  { C_CHECK, PAGE_CONTROLS, ANY, false, "Push forward to climb", SET_INVERT, 0, NULL, SET_DEVICE, N_DEVICE },
  { C_NOTE, PAGE_CONTROLS, ANY, false, "Joystick buttons: 1 fire, 2 find target, 3 next weapon, 4 chaff,\n5 flare, 6 gear, 7 flaps, 8 brakes, 9 autopilot, 10 radar range,\n11 level, 12 pause.", 0, 0, NULL, SET_DEVICE, N_JOYSTICK },
  { C_NOTE, PAGE_CONTROLS, ANY, false, "Gamepad: A fire, B next weapon, X find target, Y radar range,\nbumpers chaff and flare, triggers throttle, D-pad views, View gear,\nMenu pause, press the left stick brakes, the right one flaps.", 0, 0, NULL, SET_DEVICE, N_PAD },
  { C_NOTE, PAGE_CONTROLS, ANY, false, "Default keys:\n"
    "Arrows: roll and pitch (Ctrl: harder)\n+ and -: throttle        Z: full throttle\n"
    "G: gear        F: flaps        B: brakes\nA: autopilot        L: level\n"
    "Space: fire        Enter: next weapon\nT: find target        R: radar range\n"
    "C: chaff        V: flare\nEsc twice: eject        P: pause\nO: mission hint, when turned on", 0, 0, NULL },
  { C_NOTE, PAGE_CONTROLS, ANY, false, "Changing the keys is not built yet.", 0, 0, NULL },
  // value 1 of a button: in the right column of the row above.
  { C_COMBO, PAGE_SOUND, ANY, false, "Sound effects", SET_EFFECTS_DEVICE, 0, "Sound Blaster|PC speaker" },
  { C_BUTTON, PAGE_SOUND, ANY, false, "Adjust volumes", ID_LOUD_EFFECTS, 1, NULL },
  { C_COMBO, PAGE_SOUND, ANY, false, "View change sound", SET_VIEW_SOUND, 0, "Classic (Beep)|Muted" },
  { C_COMBO, PAGE_SOUND, ANY, false, "Music", SET_MUSIC, 0, "Sound Blaster|MT-32|CM-32L" },
  { C_BUTTON, PAGE_SOUND, ANY, false, "Adjust volumes", ID_LOUD_MUSIC, 1, NULL },
  { C_ROMS, PAGE_SOUND, ANY, false, "", 0, 0, NULL, SET_MUSIC },
  { C_BUTTON, PAGE_SOUND, ANY, false, "Open mt32 folder", ID_ROMS, 0, NULL, SET_MUSIC },
  { C_CHECK, PAGE_SOUND, ANY, false, "Replacement sounds", SET_REPLACE_EFFECTS, 0, NULL },
  { C_NOTE, PAGE_SOUND, ANY, false, "Files in the folder replace the game's sounds.", 0, 0, NULL, SET_REPLACE_EFFECTS },
  { C_BUTTON, PAGE_SOUND, ANY, false, "Open folder", ID_FOLDERS, 0, NULL, SET_REPLACE_EFFECTS },
  { C_BUTTON, PAGE_SOUND, ANY, false, "Adjust volumes", ID_LOUD_REPLACED, 1, NULL, SET_REPLACE_EFFECTS },
  { C_COMBO, PAGE_SOUND, ANY, false, "Sound engine", SET_ENGINE, 0, "Classic|Advanced (not built yet)" },
  { C_CHECK, PAGE_SOUND, ANY, false, "Use advanced sounds", SET_ADVANCED_SOUNDS, 0, NULL, SET_ENGINE },
  { C_CHECK, PAGE_EXTRAS, ANY, false, "Unlock all missions", SET_UNLOCK, 0, NULL },
  { C_COMBO, PAGE_EXTRAS, ANY, false, "Phase of the war", SET_PHASE, 0, "1|2|3|4|5|6|7 (final)|After the war (Europe)", SET_UNLOCK },
  { C_COMBO, PAGE_EXTRAS, ANY, false, "The war ends in", SET_FINALE, 0, "Victory|Draw|Defeat", SET_UNLOCK },
  { C_CHECK, PAGE_EXTRAS, ANY, false, "God mode", SET_GOD, 0, NULL },
  { C_CHECK, PAGE_EXTRAS, ANY, false, "Unlimited ammo", SET_AMMO, 0, NULL },
  { C_NOTE, PAGE_EXTRAS, ANY, false, "With any of these on, missions earn no score and the pilot\nis kept off the best pilots' board.", 0, 0, NULL },
  { C_BUTTON, PAGE_EXTRAS, ANY, false, "Graphics and aircraft model", ID_GRAPHICS, 0, NULL },
  { C_BUTTON, PAGE_EXTRAS, ANY, false, "Scenery and objects", ID_SCENERY, 0, NULL },
  { C_NOTE, PAGE_EXTRAS, ANY, false, "These open in your web browser.", 0, 0, NULL },
};
enum { ITEM_COUNT = sizeof ITEMS / sizeof ITEMS[0] };

typedef struct {
  Settings *s;
  const char *root;
  HFONT font;
  HWND window, tabs, control[ITEM_COUNT], label[ITEM_COUNT], fly, quit, cover;
  bool advanced, done, play;
  char missing[300]; // what the MT-32 still needs, or empty
  StickAbout stick;
  double axis[STICK_AXES_MAX]; // as drawn
  int dpi, cover_height;
} Launcher;

static int px(const Launcher *l, int v) { return MulDiv(v, l->dpi, 96); }

static void wide(const char *text, wchar_t *out, int room) {
  if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, out, room)) out[0] = 0;
}

static HWND make(Launcher *l, const wchar_t *kind, const char *text, DWORD style, int id) {
  wchar_t w[512];
  wide(text, w, 512);
  return CreateWindowExW(0, kind, w, WS_CHILD | style, 0, 0, 10, 10, l->window, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
}

static bool shown(const Launcher *l, const Item *i, int page) {
  if (i->key == SET_FINALE && l->s->value[SET_PHASE] < 6) return false;
  if ((i->kind == C_ROMS || i->key == ID_ROMS) && !l->missing[0]) return false;
  const StickAbout *d = &l->stick;
  const bool fits[] = { true, d->there, d->there && !d->pad, d->pad, d->hat, d->there && !d->pad && d->axes > 2 };
  if (!fits[i->needs]) return false;
  return i->page == page && (!i->when || settings_value(l->s, i->when)) && (i->looks & (1 << l->s->value[SET_LOOK])) && (!i->advanced || l->advanced);
}

// Looks in the mt32 folder, which the player may have filled meanwhile.
static void look_for_roms(Launcher *l) {
  char folder[1200];
  wchar_t text[300];
  l->missing[0] = 0;
  snprintf(folder, sizeof folder, "%s/mt32", l->root);
  if (l->s->value[SET_MUSIC]) roland_ready(folder, l->s->value[SET_MUSIC] == DEVICE_CM32L ? ROLAND_CM32L : ROLAND_MT32, l->missing, sizeof l->missing);
  wide(l->missing, text, 300);
  for (int k = 0; k < ITEM_COUNT; k++) if (ITEMS[k].kind == C_ROMS) SetWindowTextW(l->control[k], text);
}

// It may be plugged in while the launcher is open. True if it is another one than before.
static bool look_for_stick(Launcher *l, bool again) {
  char text[200];
  if (!l->s->value[SET_DEVICE]) return false;
  const StickAbout now = stick_look();
  if (!again && !memcmp(&now, &l->stick, sizeof now)) return false;
  l->stick = now;
  if (now.there) snprintf(text, sizeof text, "Found: %s", now.name);
  else snprintf(text, sizeof text, "No joystick or gamepad found. Plug one in.");
  wchar_t w[200];
  wide(text, w, 200);
  for (int k = 0; k < ITEM_COUNT; k++) if (ITEMS[k].kind == C_STICK) { SetWindowTextW(l->control[k], w); InvalidateRect(l->control[k], NULL, TRUE); }
  return true;
}

enum { TIMER_LOOK = 1, TIMER_AXES, AXIS_ROW = 20 };

static void watch_axes(Launcher *l) {
  if (!l->s->value[SET_DEVICE] || SendMessageW(l->tabs, TCM_GETCURSEL, 0, 0) != PAGE_CONTROLS) return;
  bool moved = false;
  for (int i = 0; i < l->stick.axes; i++) {
    const double now = stick_axis(i);
    moved = moved || SDL_fabs(now - l->axis[i]) > 0.004;
    l->axis[i] = now;
  }
  if (moved) for (int k = 0; k < ITEM_COUNT; k++) if (ITEMS[k].kind == C_AXES) InvalidateRect(l->control[k], NULL, FALSE);
}

// A line for each axis: its number, what it does, and where it stands. Drawn aside first, against flicker.
static void draw_axes(const Launcher *l, const DRAWITEMSTRUCT *d) {
  const int w = d->rcItem.right, h = d->rcItem.bottom, row = px(l, AXIS_ROW), from = px(l, 120), to = w - px(l, 2), mark = px(l, 3);
  HDC dc = CreateCompatibleDC(d->hDC);
  HBITMAP picture = CreateCompatibleBitmap(d->hDC, w, h);
  const HGDIOBJ old = SelectObject(dc, picture), font = SelectObject(dc, l->font);
  const RECT all = { 0, 0, w, h };
  FillRect(dc, &all, GetSysColorBrush(COLOR_BTNFACE));
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
  for (int i = 0; i < l->stick.axes; i++) {
    const char *const does = i == 0 ? ": roll" : i == 1 ? ": pitch" : i == l->s->value[SET_LEVER] + 1 ? ": throttle" : "";
    char text[40];
    wchar_t wide_text[40];
    snprintf(text, sizeof text, "Axis %d%s", i + 1, does);
    wide(text, wide_text, 40);
    RECT label = { 0, i * row, from, (i + 1) * row }, bar = { from, i * row + px(l, 5), to, (i + 1) * row - px(l, 5) };
    DrawTextW(dc, wide_text, -1, &label, DT_SINGLELINE | DT_VCENTER | DT_LEFT);
    FillRect(dc, &bar, GetSysColorBrush(COLOR_WINDOW));
    FrameRect(dc, &bar, GetSysColorBrush(COLOR_BTNSHADOW));
    const int middle = (from + to) / 2, at = middle + (int)SDL_lround(l->axis[i] * ((to - from) / 2 - mark));
    const RECT centre = { middle, bar.top, middle + 1, bar.bottom }, knob = { at - mark, bar.top - px(l, 2), at + mark, bar.bottom + px(l, 2) };
    FillRect(dc, &centre, GetSysColorBrush(COLOR_BTNSHADOW));
    FillRect(dc, &knob, GetSysColorBrush(COLOR_HIGHLIGHT));
  }
  BitBlt(d->hDC, 0, 0, w, h, dc, 0, 0, SRCCOPY);
  SelectObject(dc, font);
  SelectObject(dc, old);
  DeleteObject(picture);
  DeleteDC(dc);
}

// The choices of a list, at most so many.
static void list(HWND combo, const char *options, int most) {
  SendMessageW(combo, CB_RESETCONTENT, 0, 0);
  for (const char *from = options; from && most-- > 0; ) {
    const char *bar = strchr(from, '|');
    char one[64];
    snprintf(one, sizeof one, "%.*s", (int)(bar ? bar - from : (ptrdiff_t)strlen(from)), from);
    wchar_t w[64];
    wide(one, w, 64);
    SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)w);
    from = bar ? bar + 1 : NULL;
  }
}

// Controls as the settings are.
static void fill(Launcher *l) {
  for (int k = 0; k < ITEM_COUNT; k++) {
    const Item *i = &ITEMS[k];
    if (i->kind == C_RADIO) SendMessageW(l->control[k], BM_SETCHECK, l->s->value[i->key] == i->value, 0);
    else if (i->kind == C_CHECK) SendMessageW(l->control[k], BM_SETCHECK, settings_value(l->s, i->key) != 0, 0);
    else if (i->kind == C_COMBO) {
      const int value = settings_value(l->s, i->key);
      if (i->key == SET_LEVER) list(l->control[k], i->options, l->stick.axes - 1); // as many as it has
      SendMessageW(l->control[k], CB_SETCURSEL, (WPARAM)(i->key == SET_LEVER && value >= l->stick.axes - 1 ? 0 : value), 0);
    }
    if (i->kind == C_CHECK || i->kind == C_COMBO) // grey: ignored now
      EnableWindow(l->control[k], !(l->s->value[SET_LOOK] == LOOK_ORIGINAL && l->s->value[SET_VANILLA] && settings_original(i->key) >= 0));
    else if (i->kind == C_TOGGLE) SetWindowTextW(l->control[k], l->advanced ? L"Advanced settings \x25B4" : L"Advanced settings \x25BE");
  }
}

// The cover (cover.png, built into the program) as wide as the window, or none.
static HBITMAP load_cover(int width, int *height) {
  const HRSRC at = FindResourceW(NULL, L"COVER", (LPCWSTR)RT_RCDATA);
  const HGLOBAL held = at ? LoadResource(NULL, at) : NULL;
  SDL_Surface *picture = held ? SDL_LoadPNG_IO(SDL_IOFromConstMem(LockResource(held), SizeofResource(NULL, at)), true) : NULL;
  if (!picture) return NULL;
  const int h = picture->h * width / picture->w;
  SDL_Surface *sized = SDL_ScaleSurface(picture, width, h, SDL_SCALEMODE_LINEAR);
  SDL_DestroySurface(picture);
  if (!sized) return NULL;
  BITMAPINFO info = { .bmiHeader = { sizeof(BITMAPINFOHEADER), width, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 } };
  void *pixels = NULL;
  HBITMAP out = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
  if (out && !SDL_ConvertPixels(width, h, sized->format, sized->pixels, sized->pitch, SDL_PIXELFORMAT_XRGB8888, pixels, width * 4)) {
    DeleteObject(out);
    out = NULL;
  }
  SDL_DestroySurface(sized);
  *height = out ? h : 0;
  return out;
}

// What the current tab and look show, one under another; the window fits the tallest tab's needs.
// top: the cover's height. False when the window would be taller than the screen.
static bool arrange(Launcher *l, int top) {
  const int page = (int)SendMessageW(l->tabs, TCM_GETCURSEL, 0, 0), width = px(l, 460), left = px(l, 20), row = px(l, 28);
  int y = top + px(l, 46), above = y; // above: where the last row began
  for (int k = 0; k < ITEM_COUNT; k++) {
    const Item *i = &ITEMS[k];
    const int show = shown(l, i, page) ? SW_SHOW : SW_HIDE;
    ShowWindow(l->control[k], show);
    if (l->label[k]) ShowWindow(l->label[k], show);
    if (show == SW_HIDE) continue;
    if (i->kind == C_BUTTON && i->value) {
      MoveWindow(l->control[k], width - px(l, 150), above, px(l, 130), row, TRUE);
      continue;
    }
    above = y;
    if (i->kind == C_COMBO) {
      MoveWindow(l->label[k], left, y + px(l, 4), px(l, 110), row, TRUE);
      MoveWindow(l->control[k], left + px(l, 120), y, width - px(l, 300), px(l, 220), TRUE);
    } else if (i->kind == C_BUTTON || i->kind == C_TOGGLE) {
      y += px(l, 6);
      above = y;
      MoveWindow(l->control[k], left, y, px(l, 190), row, TRUE);
      y += px(l, 4);
    } else if (i->kind == C_NOTE || i->kind == C_ROMS) {
      int lines = 1;
      for (const char *c = i->kind == C_ROMS ? l->missing : i->label; *c; c++) lines += *c == '\n';
      MoveWindow(l->control[k], left, y, width - 2 * left, px(l, 18) * lines, TRUE);
      y += px(l, 18) * (lines - 1);
    } else if (i->kind == C_AXES) {
      MoveWindow(l->control[k], left, y, width - 2 * left, px(l, AXIS_ROW) * l->stick.axes, TRUE);
      y += px(l, AXIS_ROW) * l->stick.axes - px(l, 14);
    } else MoveWindow(l->control[k], left, y, width - 2 * left, px(l, 22), TRUE);
    y += i->kind == C_COMBO || i->kind == C_BUTTON || i->kind == C_TOGGLE ? px(l, 32) : px(l, 24);
  }
  y += px(l, 14);
  MoveWindow(l->quit, width - px(l, 210), y, px(l, 90), row, TRUE);
  MoveWindow(l->fly, width - px(l, 110), y, px(l, 90), row, TRUE);
  MoveWindow(l->tabs, px(l, 8), top + px(l, 8), width - px(l, 16), px(l, 28), TRUE);
  RECT r = { 0, 0, width, y + row + px(l, 14) };
  AdjustWindowRect(&r, (DWORD)GetWindowLongPtrW(l->window, GWL_STYLE), FALSE);
  RECT area;
  if (top && SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0) && r.bottom - r.top > area.bottom - area.top) return false;
  if (l->cover) ShowWindow(l->cover, top ? SW_SHOW : SW_HIDE);
  SetWindowPos(l->window, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  RedrawWindow(l->window, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  return true;
}

// The settings come before the cover on a small screen.
static void layout(Launcher *l) { if (!arrange(l, l->cover_height)) arrange(l, 0); }

// The Extras cost the pilot the score: asked first.
static bool may_turn_on(const Launcher *l, int key) {
  return !settings_is_extra(key) || MessageBoxA(l->window, EXTRAS_WARNING, OPENRETAL, MB_OKCANCEL | MB_ICONWARNING) == IDOK;
}

// Folders of ours, made if missing; the first one is shown.
static void open_folders(const Launcher *l, const char *const *parts, int count) {
  char path[1200];
  wchar_t w[1200];
  for (int i = 0; i < count; i++) {
    snprintf(path, sizeof path, "%s/%s", l->root, parts[i]);
    wide(path, w, 1200);
    CreateDirectoryW(w, NULL);
  }
  snprintf(path, sizeof path, "%s/%s", l->root, parts[0]);
  wide(path, w, 1200);
  wchar_t full[1200];
  if (GetFullPathNameW(w, 1200, full, NULL)) ShellExecuteW(l->window, L"explore", full, NULL, NULL, SW_SHOWNORMAL);
}

// The JavaScript viewers: pages made from the player's files by tools/trial/build.js.
static void open_viewer(const Launcher *l, const char *page) {
  char path[1200];
  wchar_t w[1200], full[1200];
  snprintf(path, sizeof path, "%s/build/trial/%s", l->root, page);
  wide(path, w, 1200);
  if (!GetFullPathNameW(w, 1200, full, NULL) || GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES)
    MessageBoxW(l->window, L"The viewer pages are not made yet. In the game's folder, run:\n\nnode tools/trial/build.js", WIDE(OPENRETAL), MB_ICONINFORMATION);
  else ShellExecuteW(l->window, L"open", full, NULL, NULL, SW_SHOWNORMAL);
}

// ---- the volume window ------------------------------------------------------------------------
enum { SLIDERS_MAX = SOUNDS + 2, ID_RESET = 300, ID_CLOSE = 301 };
typedef struct { Settings *s; int count, key[SLIDERS_MAX]; HWND bar[SLIDERS_MAX], number[SLIDERS_MAX]; bool done; } Volumes;

static void show_volumes(const Volumes *v) {
  for (int i = 0; i < v->count; i++) {
    wchar_t text[16];
    wsprintfW(text, L"%d %%", v->s->value[v->key[i]]);
    SetWindowTextW(v->number[i], text);
    SendMessageW(v->bar[i], TBM_SETPOS, TRUE, v->s->value[v->key[i]]);
  }
}

static LRESULT CALLBACK volume_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
  Volumes *v = (Volumes *)GetWindowLongPtrW(window, GWLP_USERDATA);
  if (!v) return DefWindowProcW(window, message, wp, lp);
  if (message == WM_CTLCOLORSTATIC) { SetBkMode((HDC)wp, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE); }
  if (message == WM_CLOSE || (message == WM_COMMAND && (LOWORD(wp) == ID_CLOSE || LOWORD(wp) == IDCANCEL))) { v->done = true; return 0; }
  if (message == WM_COMMAND && LOWORD(wp) == ID_RESET) {
    for (int i = 0; i < v->count; i++) v->s->value[v->key[i]] = 100;
    show_volumes(v);
    return 0;
  }
  if (message != WM_HSCROLL) return DefWindowProcW(window, message, wp, lp);
  for (int i = 0; i < v->count; i++) v->s->value[v->key[i]] = (int)SendMessageW(v->bar[i], TBM_GETPOS, 0, 0);
  show_volumes(v);
  return 0;
}

static void save_shot(HWND window, const char *path);
static void pump(void);

// Sliders for one of the sound choices; the launcher waits. which: the button's id.
static void volumes(const Launcher *l, int which, const char *shot) {
  static Volumes v;
  v = (Volumes){ .s = l->s };
  const char *labels[SLIDERS_MAX];
  v.key[v.count] = SET_VOLUME_ALL;
  labels[v.count++] = "All sounds";
  v.key[v.count] = which == ID_LOUD_EFFECTS ? SET_VOLUME_EFFECTS : which == ID_LOUD_MUSIC ? SET_VOLUME_MUSIC : SET_VOLUME_REPLACED;
  labels[v.count++] = which == ID_LOUD_EFFECTS ? "All effects" : which == ID_LOUD_MUSIC ? "Music" : "All replacements";
  if (which == ID_LOUD_EFFECTS) for (int i = 0; i < SOUNDS; i++) { v.key[v.count] = SET_VOLUME_SOUND + i; labels[v.count++] = SOUND_NAMES[i].label; }
  const WNDCLASSW kind = { .lpfnWndProc = volume_proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"openretal-volumes",
    .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW), .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1) };
  RegisterClassW(&kind);
  const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
  const int row = 26, width = 420, height = v.count * row + 70;
  RECT r = { 0, 0, px(l, width), px(l, height) }, owner;
  AdjustWindowRect(&r, style, FALSE);
  GetWindowRect(l->window, &owner);
  const HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, L"openretal-volumes", L"Volumes", style, owner.left + px(l, 30), owner.top,
    r.right - r.left, r.bottom - r.top, l->window, NULL, kind.hInstance, NULL);
  if (!window) return;
#define CHILD(class, text, flags, x, y, w, h, id) CreateWindowExW(0, class, text, WS_CHILD | WS_VISIBLE | (flags), \
    px(l, x), px(l, y), px(l, w), px(l, h), window, (HMENU)(INT_PTR)(id), kind.hInstance, NULL)
  for (int i = 0; i < v.count; i++) {
    wchar_t text[64];
    wide(labels[i], text, 64);
    CHILD(L"STATIC", text, 0, 14, 14 + i * row, 120, 20, 0);
    v.bar[i] = CHILD(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 140, 10 + i * row, 210, 26, 0);
    SendMessageW(v.bar[i], TBM_SETRANGE, FALSE, MAKELPARAM(0, VOLUME_MAX));
    SendMessageW(v.bar[i], TBM_SETPAGESIZE, 0, 10);
    v.number[i] = CHILD(L"STATIC", L"", SS_RIGHT, 355, 14 + i * row, 50, 20, 0);
  }
  CHILD(L"BUTTON", L"All to 100 %", BS_PUSHBUTTON | WS_TABSTOP, 14, height - 44, 120, 28, ID_RESET);
  CHILD(L"BUTTON", L"Close", BS_DEFPUSHBUTTON | WS_TABSTOP, width - 104, height - 44, 90, 28, ID_CLOSE);
#undef CHILD
  for (HWND c = GetWindow(window, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) SendMessageW(c, WM_SETFONT, (WPARAM)l->font, TRUE);
  SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)&v);
  show_volumes(&v);
  ShowWindow(window, shot ? SW_SHOWNOACTIVATE : SW_SHOW);
  if (shot) {
    pump();
    Sleep(300);
    save_shot(window, shot);
  } else {
    EnableWindow(l->window, FALSE);
    MSG m;
    while (!v.done && GetMessageW(&m, NULL, 0, 0) > 0)
      if (!IsDialogMessageW(window, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    EnableWindow(l->window, TRUE);
  }
  SetWindowLongPtrW(window, GWLP_USERDATA, 0);
  DestroyWindow(window);
}

static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
  Launcher *l = (Launcher *)GetWindowLongPtrW(window, GWLP_USERDATA);
  if (!l) return DefWindowProcW(window, message, wp, lp);
  if (message == WM_CLOSE) { l->done = true; return 0; }
  if (message == WM_NOTIFY && ((NMHDR *)lp)->idFrom == ID_TABS && ((NMHDR *)lp)->code == TCN_SELCHANGE) { layout(l); return 0; }
  if (message == WM_ACTIVATE && LOWORD(wp) != WA_INACTIVE && l->s->value[SET_MUSIC]) { look_for_roms(l); layout(l); } // back from the folder
  if (message == WM_TIMER) {
    if (wp == TIMER_AXES) watch_axes(l);
    else if (look_for_stick(l, false)) { fill(l); layout(l); }
    return 0;
  }
  if (message == WM_DRAWITEM) { draw_axes(l, (const DRAWITEMSTRUCT *)lp); return TRUE; }
  if (message == WM_CTLCOLORSTATIC) {
    const int which = GetDlgCtrlID((HWND)lp) - ID_FIRST;
    SetBkMode((HDC)wp, TRANSPARENT);
    if (which >= 0 && which < ITEM_COUNT && (ITEMS[which].kind == C_ROMS || (ITEMS[which].kind == C_STICK && !l->stick.there))) SetTextColor((HDC)wp, RGB(178, 0, 0));
    return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
  }
  if (message != WM_COMMAND) return DefWindowProcW(window, message, wp, lp);
  const int id = LOWORD(wp);
  if (id == IDOK) { l->play = l->done = true; return 0; }
  if (id == IDCANCEL) { l->done = true; return 0; }
  const int k = id - ID_FIRST;
  if (k < 0 || k >= ITEM_COUNT) return 0;
  const Item *i = &ITEMS[k];
  if (i->kind == C_COMBO) {
    if (HIWORD(wp) != CBN_SELCHANGE) return 0;
    const int chosen = (int)SendMessageW(l->control[k], CB_GETCURSEL, 0, 0);
    if (chosen >= 0 && (!chosen || l->s->value[i->key] == chosen || may_turn_on(l, i->key))) l->s->value[i->key] = chosen;
    else fill(l);
    if (i->key == SET_MUSIC) look_for_roms(l);
    if (i->key == SET_DEVICE) { look_for_stick(l, true); fill(l); }
    if (i->key == SET_LEVER) for (int a = 0; a < ITEM_COUNT; a++) if (ITEMS[a].kind == C_AXES) InvalidateRect(l->control[a], NULL, FALSE);
    if (i->key == SET_DEVICE || i->key == SET_MUSIC || i->key == SET_ENGINE || i->key == SET_SCATTER || i->key == SET_PHASE || i->key == SET_MODEL) layout(l);
    return 0;
  }
  if (HIWORD(wp) != BN_CLICKED) return 0;
  if (i->kind == C_RADIO) l->s->value[i->key] = i->value;
  else if (i->kind == C_CHECK) {
    const bool on = SendMessageW(l->control[k], BM_GETCHECK, 0, 0) == BST_CHECKED;
    l->s->value[i->key] = on && (l->s->value[i->key] || may_turn_on(l, i->key));
  }
  else if (i->kind == C_TOGGLE) l->advanced = !l->advanced;
  else if (i->key == ID_DEFAULTS) settings_reset_look(l->s, (LookGroup)l->s->value[SET_LOOK]);
  else if (i->key == ID_FOLDERS) open_folders(l, (const char *const[]){ "override", "override/sound", "override/music" }, 3);
  else if (i->key == ID_ROMS) open_folders(l, (const char *const[]){ "mt32" }, 1);
  else if (i->key == ID_GRAPHICS) open_viewer(l, "index.html");
  else if (i->key == ID_SCENERY) open_viewer(l, "world.html");
  else if (i->key >= ID_LOUD_EFFECTS && i->key <= ID_LOUD_REPLACED) volumes(l, i->key, NULL);
  fill(l);
  layout(l);
  return 0;
}

// For checks: the window's own picture, as a PNG.
static void save_shot(HWND window, const char *path) {
  RECT r;
  GetWindowRect(window, &r);
  const int w = r.right - r.left, h = r.bottom - r.top;
  BITMAPINFO info = { .bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 } };
  void *pixels = NULL;
  HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
  HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
  if (bitmap) {
    SelectObject(dc, bitmap);
    PrintWindow(window, dc, 2 /* PW_RENDERFULLCONTENT */);
    GdiFlush();
    SDL_Surface *surface = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XRGB8888, pixels, w * 4);
    if (surface) SDL_SavePNG(surface, path);
    SDL_DestroySurface(surface);
    DeleteObject(bitmap);
  }
  DeleteDC(dc);
  ReleaseDC(NULL, screen);
}

static void pump(void) {
  MSG m;
  while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
}

bool launcher_show(Settings *s, const char *root, const char *shot) {
  static Launcher l;
  l = (Launcher){ .s = s, .root = root };
  // Sharp on a scaled screen; the game sets its own awareness later.
  const DPI_AWARENESS_CONTEXT before = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
  l.dpi = (int)GetDpiForSystem();
  const INITCOMMONCONTROLSEX common = { sizeof common, ICC_TAB_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES };
  InitCommonControlsEx(&common);
  const WNDCLASSW kind = { .lpfnWndProc = proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"openretal-launcher",
    .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW), .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1) };
  RegisterClassW(&kind);
  const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
  l.window = CreateWindowExW(0, L"openretal-launcher", WIDE(OPENRETAL), style, CW_USEDEFAULT, CW_USEDEFAULT, 400, 300,
    NULL, NULL, kind.hInstance, NULL);
  if (!l.window) { SetThreadDpiAwarenessContext(before); return true; } // the game starts as saved
  SetWindowLongPtrW(l.window, GWLP_USERDATA, (LONG_PTR)&l);
  HBITMAP cover = load_cover(px(&l, 460), &l.cover_height);
  if (cover) {
    l.cover = make(&l, L"STATIC", "OpenRetal", SS_BITMAP, 0);
    SendMessageW(l.cover, STM_SETIMAGE, IMAGE_BITMAP, (LPARAM)cover);
  }
  l.tabs = make(&l, WC_TABCONTROLW, "", WS_VISIBLE | WS_TABSTOP, ID_TABS);
  static const wchar_t *const PAGES[PAGE_COUNT] = { L"Picture", L"Gameplay", L"Controls", L"Sound", L"Extras" };
  for (int i = 0; i < PAGE_COUNT; i++) {
    TCITEMW tab = { .mask = TCIF_TEXT, .pszText = (wchar_t *)PAGES[i] };
    SendMessageW(l.tabs, TCM_INSERTITEMW, (WPARAM)i, (LPARAM)&tab);
  }
  for (int k = 0; k < ITEM_COUNT; k++) {
    const Item *i = &ITEMS[k];
    const int id = ID_FIRST + k;
    switch (i->kind) {
      case C_RADIO: l.control[k] = make(&l, L"BUTTON", i->label, BS_AUTORADIOBUTTON | WS_TABSTOP | (i->value ? 0 : WS_GROUP), id); break;
      case C_CHECK: l.control[k] = make(&l, L"BUTTON", i->label, BS_AUTOCHECKBOX | WS_TABSTOP | WS_GROUP, id); break;
      case C_BUTTON: case C_TOGGLE: l.control[k] = make(&l, L"BUTTON", i->label, BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, id); break;
      case C_NOTE: case C_ROMS: case C_STICK: l.control[k] = make(&l, L"STATIC", i->label, 0, id); break;
      case C_AXES: l.control[k] = make(&l, L"STATIC", "", SS_OWNERDRAW, id); break;
      case C_COMBO: {
        l.label[k] = make(&l, L"STATIC", i->label, 0, 0);
        l.control[k] = make(&l, L"COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL | WS_GROUP, id);
        list(l.control[k], i->options, 99);
        break;
      }
    }
  }
  l.quit = make(&l, L"BUTTON", "Quit", WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, IDCANCEL);
  l.fly = make(&l, L"BUTTON", "Fly", WS_VISIBLE | BS_DEFPUSHBUTTON | WS_TABSTOP, IDOK);
  NONCLIENTMETRICSW metrics = { .cbSize = sizeof metrics };
  HFONT font = l.font = SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0) ? CreateFontIndirectW(&metrics.lfMessageFont) : NULL;
  for (HWND c = GetWindow(l.window, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
  look_for_roms(&l);
  look_for_stick(&l, true);
  SetTimer(l.window, TIMER_LOOK, 1000, NULL);
  SetTimer(l.window, TIMER_AXES, 50, NULL);
  fill(&l);
  layout(&l);
  // In the middle of the screen.
  RECT r, area;
  if (GetWindowRect(l.window, &r) && SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0))
    SetWindowPos(l.window, NULL, (area.left + area.right - (r.right - r.left)) / 2, (area.top + area.bottom - px(&l, 600) - l.cover_height) / 2,
      0, 0, SWP_NOSIZE | SWP_NOZORDER);
  ShowWindow(l.window, shot ? SW_SHOWNOACTIVATE : SW_SHOW);
  if (shot) { // every tab, with the advanced settings open, in each look
    l.advanced = true;
    for (int page = 0; page < PAGE_COUNT; page++) for (int look = 0; look < (page ? 1 : LOOK_GROUPS); look++) {
      const int kept = s->value[SET_LOOK];
      s->value[SET_LOOK] = page ? kept : look;
      SendMessageW(l.tabs, TCM_SETCURSEL, (WPARAM)page, 0);
      fill(&l);
      layout(&l);
      pump();
      Sleep(300); // until the screen has it
      pump();
      char path[1200];
      snprintf(path, sizeof path, "%s-%d%d.png", shot, page, look);
      save_shot(l.window, path);
      s->value[SET_LOOK] = kept;
    }
    const int scatter = s->value[SET_SCATTER], unlock = s->value[SET_UNLOCK], phase = s->value[SET_PHASE];
    s->value[SET_UNLOCK] = 1, s->value[SET_PHASE] = 6;
    SendMessageW(l.tabs, TCM_SETCURSEL, PAGE_EXTRAS, 0);
    fill(&l);
    layout(&l);
    pump();
    Sleep(300);
    char phases[1200];
    snprintf(phases, sizeof phases, "%s-phase.png", shot);
    save_shot(l.window, phases);
    s->value[SET_UNLOCK] = unlock, s->value[SET_PHASE] = phase;
    const int device = s->value[SET_DEVICE];
    s->value[SET_DEVICE] = 1;
    look_for_stick(&l, true);
    SendMessageW(l.tabs, TCM_SETCURSEL, PAGE_CONTROLS, 0);
    fill(&l);
    layout(&l);
    pump();
    Sleep(300);
    char sticks[1200];
    snprintf(sticks, sizeof sticks, "%s-stick.png", shot);
    save_shot(l.window, sticks);
    s->value[SET_DEVICE] = device;
    const int model = s->value[SET_MODEL];
    s->value[SET_SCATTER] = s->value[SET_MODEL] = 1;
    SendMessageW(l.tabs, TCM_SETCURSEL, PAGE_FLIGHT, 0);
    fill(&l);
    layout(&l);
    pump();
    Sleep(300);
    char random[1200];
    snprintf(random, sizeof random, "%s-random.png", shot);
    save_shot(l.window, random);
    s->value[SET_SCATTER] = scatter, s->value[SET_MODEL] = model;
    // The Sound tab with replacements on, and the volumes of the effects.
    const int engine = s->value[SET_ENGINE], replace = s->value[SET_REPLACE_EFFECTS], music = s->value[SET_MUSIC];
    s->value[SET_MUSIC] = DEVICE_MT32;
    look_for_roms(&l);
    s->value[SET_ENGINE] = s->value[SET_REPLACE_EFFECTS] = 1;
    SendMessageW(l.tabs, TCM_SETCURSEL, PAGE_SOUND, 0);
    fill(&l);
    layout(&l);
    pump();
    Sleep(300);
    char path[1200];
    snprintf(path, sizeof path, "%s-replace.png", shot);
    save_shot(l.window, path);
    snprintf(path, sizeof path, "%s-volumes.png", shot);
    volumes(&l, ID_LOUD_EFFECTS, path);
    s->value[SET_ENGINE] = engine;
    s->value[SET_MUSIC] = music;
    s->value[SET_REPLACE_EFFECTS] = replace;
  } else {
    SetFocus(l.fly);
    MSG m;
    while (!l.done && GetMessageW(&m, NULL, 0, 0) > 0)
      if (!IsDialogMessageW(l.window, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
  }
  stick_forget();
  SetWindowLongPtrW(l.window, GWLP_USERDATA, 0);
  DestroyWindow(l.window);
  pump();
  if (font) DeleteObject(font);
  if (cover) DeleteObject(cover);
  SetThreadDpiAwarenessContext(before);
  return l.play;
}
#endif
