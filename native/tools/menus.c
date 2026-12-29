// Walks the menu by the keys on standard input and writes each screen, for native/tools/menus.js
// to compare: per line one key ("d 6", "f 2", "c A", "esc", "enter", "back", "y", "n", "other",
// "remove d 3") or a flown mission ("flown success ending score kills"); after each, the 64000
// pixels and the 48 bytes of the palette. The first screen is written before any line.
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "files.h"
#include "menu/menu.h"

int main(int argc, char **argv) {
  static Game game;
  static Notes notes;
  static MenuData data;
  static MenuState state;
  char error[700];
  const char *root = argc > 1 ? argv[1] : ".";
  if (!files_open_game(root, &game, &notes, error, sizeof error)) { fprintf(stderr, "%s\n", error); return 1; }
#ifdef _WIN32
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  Bytes log = { 0 };
  if (argc > 2) ort_read_file(argv[2], 65536, &log);
  jmp_buf jump;
  if (!ORT_TRY(jump)) { fprintf(stderr, "%s\n", ort_message); return 1; }
  menu_load(&data, &game, log);
  memset(data.words.bases, 0, sizeof data.words.bases); // the JavaScript draws no caption
  menu_initial(&data, &state);
  char line[128];
  do {
    static uint8_t pixels[SCREEN_PIXELS];
    MenuFrame frame;
    menu_draw(&data, &state, pixels, &frame);
    fwrite(pixels, 1, sizeof pixels, stdout);
    fwrite(frame.palette->rgb, 1, sizeof frame.palette->rgb, stdout);
    if (!fgets(line, sizeof line, stdin)) break;
    line[strcspn(line, "\r\n")] = 0;
    MenuKey key = { .kind = MK_OTHER };
    const char *p = line;
    if (!strncmp(p, "remove ", 7)) { key.remove = true; p += 7; }
    if (!strncmp(p, "flown ", 6)) {
      FlightResult r = { 0 };
      int success, ending;
      if (sscanf(p + 6, "%d %d %d %d", &success, &ending, &r.score, &r.kills) == 4) {
        r.success = success != 0;
        r.ending = (Ending)ending;
        menu_debrief(&data, &state, &r);
      }
      continue;
    }
    if (p[0] == 'd' && p[1] == ' ') { key.kind = MK_DIGIT; key.number = atoi(p + 2); }
    else if (p[0] == 'f' && p[1] == ' ') { key.kind = MK_FUNCTION; key.number = atoi(p + 2); }
    else if (p[0] == 'c' && p[1] == ' ') key.ch = p[2];
    else if (!strcmp(p, "esc")) key.kind = MK_ESCAPE;
    else if (!strcmp(p, "enter")) key.kind = MK_ENTER;
    else if (!strcmp(p, "back")) key.kind = MK_BACKSPACE;
    else if (!strcmp(p, "y")) { key.kind = MK_Y; key.ch = 'y'; }
    else if (!strcmp(p, "n")) { key.kind = MK_N; key.ch = 'n'; }
    menu_press(&data, &state, key);
  } while (true);
  ORT_END();
  return 0;
}
