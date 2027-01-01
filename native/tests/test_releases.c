// Every known release of the game, and every mix of their files, reads the same: the words, missions,
// arming rules and routes. Needs the player's collection (docs/releases.md); without it, it passes and says so.
//   test_releases <the port's game-data> <the folder with CD/ and RETAL/>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#define CHECK(ok) CHECK_INT(!!(ok), 1)
#include "combat/combat.h"
#include "menu/menu.h"
#include "picture.h"
#include "sound/driver.h"

enum { EXES = 5, DATA = 2 };
static MenuData first, menu;
static ClassicData data;
static Texts first_text;

static bool there(const char *path) {
  FILE *f = ort_fopen(path, "rb");
  if (f) fclose(f);
  return f != NULL;
}

// The loudest sample of a song or an effect.
static int loudest(Bytes code, int song, int effect) {
  static Driver d;
  static int16_t out[OPL_RATE * 2];
  if (!driver_open(&d, code.data, code.size, ON_ADLIB)) return -1;
  if (song >= 0) driver_song(&d, song); else driver_effect(&d, 1, effect, 255);
  driver_render(&d, out, OPL_RATE * 2);
  int most = 0;
  for (int i = 0; i < OPL_RATE * 2; i++) if (abs(out[i]) > most) most = abs(out[i]);
  return d.ok ? most : -1;
}

static void padded(int archive, Bytes file) { // as copied from a disk in whole blocks
  const size_t size = (file.size + 4095) / 4096 * 4096;
  uint8_t *more = ort_alloc(size);
  memcpy(more, file.data, file.size);
  Entry *plain, *entries;
  const int count = retal_known_directory(archive, file, &plain);
  CHECK(count > 0 && retal_known_directory(archive, (Bytes){ more, size }, &entries) == count);
  CHECK(!memcmp(plain, entries, (size_t)count * sizeof *plain));
}

int main(int argc, char **argv) {
  if (argc != 3) return 1;
  char exe[EXES][600], file[DATA][2][600];
  snprintf(exe[0], 600, "%s/X.EXE", argv[1]);
  snprintf(exe[1], 600, "%s/CD/X.EXE", argv[2]);
  snprintf(exe[2], 600, "%s/RETAL/RETAL.EXE", argv[2]);
  snprintf(exe[3], 600, "%s/RETAL/!BACKUP/RETAL.EXE", argv[2]);
  snprintf(exe[4], 600, "%s/OLDGAMES3/X.EXE", argv[2]);
  for (int a = 0; a < 2; a++) {
    snprintf(file[0][a], 600, "%s/RETAL.0%d", argv[1], a);
    snprintf(file[1][a], 600, "%s/RETAL/RETAL.0%d", argv[2], a);
  }
  for (int e = 0; e < EXES; e++) if (!there(exe[e])) { printf("skipped: no %s\n", exe[e]); return 0; }
  jmp_buf jump;
  if (!ORT_TRY(jump)) { printf("failed: %s\n", ort_message); return 1; }

  static Routes routes[EXES][128];
  int mixes = 0, vehicles = 0;
  for (int e = 0; e < EXES; e++) for (int zero = 0; zero < DATA; zero++) for (int one = 0; one < DATA; one++) {
    Game game;
    memset(&menu, 0, sizeof menu);
    memset(&data, 0, sizeof data);
    retal_open(&game, exe[e], file[zero][0], file[one][1]);
    load_classic(&data, &game);
    menu_load(&menu, &game, (Bytes){ 0 });
    if (!mixes++) { first = menu; first_text = data.text; }
    CHECK(strcmp(menu.words.outcomes[OUTCOME_LINES - 1], menu.words.outcomes[4]) != 0);
    CHECK(!data.text.no_landing[0] == (e == 2 || e == 3)); // March 1991 does not have these two
    if (!data.text.no_landing[0]) {
      memcpy(menu.words.outcomes[OUTCOME_LINES - 1], first.words.outcomes[OUTCOME_LINES - 1], sizeof menu.words.outcomes[0]);
      memcpy(data.text.no_landing, first_text.no_landing, sizeof data.text.no_landing);
      memcpy(menu.words.news[2][23], first.words.news[2][23], sizeof menu.words.news[0][0]); // and one space more here
    }
    CHECK(!memcmp(&first.words, &menu.words, sizeof menu.words));
    CHECK(!memcmp(first.missions, menu.missions, sizeof menu.missions));
    CHECK(!memcmp(&first.campaign, &menu.campaign, sizeof menu.campaign));
    CHECK(!memcmp(&first.arming, &menu.arming, sizeof menu.arming));
    // One copy in the collection has another name for the best pilot: only the numbers must match.
    for (int i = 0; i < TOP_PILOTS; i++) CHECK(first.pilots[i].score == menu.pilots[i].score && first.pilots[i].rank == menu.pilots[i].rank);
    CHECK(!strcmp(first.default_pilot, menu.default_pilot));
    CHECK(!memcmp(&first_text, &data.text, sizeof data.text));
    for (int t = 0; t < THEATRE_COUNT; t++) {
      const Theatre_ *th = &menu.campaign.theatres[t];
      CHECK(th->stages[th->stage_count - 1].to - th->stages[0].from <= mission_groups(&data, t));
    }
    CHECK(loudest(retal_resource(&game, 0, 15), 2, 0) > 100);
    for (int effect = 0x13; effect <= 0x15; effect++) CHECK(loudest(retal_resource(&game, 0, 15), -1, effect) > 100);
    if (e == 0 && zero == one) for (int a = 0; a < 2; a++) padded(a, game.archive[a].bytes);
    if (zero || one) continue;
    for (int id = 1; id < 98; id++) {
      routes_of(game.img, id, &routes[e][id]);
      vehicles += routes[e][id].count;
      CHECK(routes[e][id].count == routes[0][id].count);
      for (int r = 0; r < routes[0][id].count; r++) {
        const Route *a = &routes[0][id].routes[r], *b = &routes[e][id].routes[r];
        CHECK(a->code == b->code && a->chosen == b->chosen && a->count == b->count && !memcmp(a->ops, b->ops, (size_t)a->count * sizeof *a->ops));
      }
    }
  }
  ORT_END();
  printf("%d mixes of %d programs and %d sets of data; %d routes compared\n", mixes, EXES, DATA, vehicles);
  return failures != 0;
}
