#include "menubar.h"

#include <string.h>

#ifdef _WIN32
#include <windows.h>

static WNDPROC inner; // SDL's own
static int chosen;

// A choice from a menu is sent straight to the window, past SDL's events: caught here.
static LRESULT CALLBACK outer(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
  if (message == WM_COMMAND && !l && !HIWORD(w)) { chosen = LOWORD(w); return 0; }
  return CallWindowProcW(inner, hwnd, message, w, l);
}

static HWND handle_of(SDL_Window *window) {
  return (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
}

static void put(SDL_Window *window, HMENU bar) {
  const HWND hwnd = handle_of(window);
  const HMENU old = GetMenu(hwnd);
  int w, h;
  const bool keep = !old != !bar && !(SDL_GetWindowFlags(window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))
    && SDL_GetWindowSize(window, &w, &h);
  SetMenu(hwnd, bar);
  if (old) DestroyMenu(old);
  if (keep) SDL_SetWindowSize(window, w, h); // the bar takes no room from the picture
}

bool menubar_show(SDL_Window *window, const MenuItem *items, int count) {
  const HWND hwnd = handle_of(window);
  if (!hwnd) return false;
  if (!inner) inner = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)outer);
  const HMENU bar = CreateMenu();
  HMENU under = NULL;
  for (int i = 0; i < count; i++) {
    const MenuItem *m = &items[i];
    if (!i || strcmp(m->menu, items[i - 1].menu)) {
      under = CreatePopupMenu();
      AppendMenuA(bar, MF_POPUP, (UINT_PTR)under, m->menu);
    }
    if (!m->id) AppendMenuA(under, MF_SEPARATOR, 0, NULL);
    else AppendMenuA(under, MF_STRING | (m->checked ? MF_CHECKED : 0) | (m->greyed ? MF_GRAYED : 0), (UINT_PTR)m->id, m->label);
  }
  put(window, bar);
  return true;
}

void menubar_hide(SDL_Window *window) { put(window, NULL); }

int menubar_take(void) {
  const int id = chosen;
  chosen = 0;
  return id;
}

// Alt and the Windows key count only while they are down: one let go in another window can stay behind in
// SDL's state, and then every key would be taken for a shortcut and dropped.
SDL_Keymod menubar_real_mods(SDL_Keymod mods) {
  SDL_Keymod gone = 0;
  if (!(GetAsyncKeyState(VK_MENU) & 0x8000)) gone |= SDL_KMOD_ALT;
  if (!(GetAsyncKeyState(VK_LWIN) & 0x8000) && !(GetAsyncKeyState(VK_RWIN) & 0x8000)) gone |= SDL_KMOD_GUI;
  if (mods & gone) SDL_SetModState((SDL_Keymod)(SDL_GetModState() & ~gone));
  return (SDL_Keymod)(mods & ~gone);
}

// Our window in front but without the keyboard, or no window in front at all: the keys come back to the game.
// Another program's window in front is left alone.
void menubar_keep_keys(SDL_Window *window) {
  if (SDL_GetWindowFlags(window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) return;
  const HWND hwnd = handle_of(window), front = GetForegroundWindow();
  if (!hwnd) return;
  if (!front && (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)) SetForegroundWindow(hwnd);
  else if (front == hwnd && GetFocus() != hwnd) SetFocus(hwnd);
}

#else
SDL_Keymod menubar_real_mods(SDL_Keymod mods) { return mods; }
void menubar_keep_keys(SDL_Window *window) { (void)window; }
bool menubar_show(SDL_Window *window, const MenuItem *items, int count) { (void)window; (void)items; (void)count; return false; }
void menubar_hide(SDL_Window *window) { (void)window; }
int menubar_take(void) { return 0; }
#endif
