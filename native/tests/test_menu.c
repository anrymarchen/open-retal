// The menu's keys, loads and saving, on made up data.
#include <string.h>

#include "check.h"
#include "menu/menu.h"

#define CHECK(c) do { if (!(c)) { printf("%s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static MenuData M;
static MenuState S, T;

static Fly digit(int n) { return menu_press(&M, &S, (MenuKey){ .kind = MK_DIGIT, .number = n }); }
static Fly other(void) { return menu_press(&M, &S, (MenuKey){ .kind = MK_OTHER }); }

int main(void) {
  strcpy(M.default_pilot, "PILOT");
  for (int w = 0; w < MENU_STORES; w++) {
    M.arming.order[w][0] = w % STATIONS;
    M.arming.order_len[w] = 1;
    M.arming.max[w][w % STATIONS] = 2;
  }
  M.campaign.theatres[1].stages[0] = (Stage){ 3, 5, 128 };
  M.campaign.theatres[1].stage_count = 1;
  M.campaign.missions[4].exists = true;

  menu_initial(&M, &S);
  other(); other(); other();
  CHECK(S.screen == SCREEN_ENROL && !strcmp(S.name, "PILOT"));
  menu_press(&M, &S, (MenuKey){ .kind = MK_OTHER, .ch = 'a' }); // the program's pilot makes way
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });
  menu_press(&M, &S, (MenuKey){ .kind = MK_Y });
  CHECK(S.screen == SCREEN_MAIN && !strcmp(S.name, "A"));

  digit(1);
  CHECK(S.screen == SCREEN_ENROL && !strcmp(S.name, "A"));
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER }); // on file: no question
  CHECK(S.screen == SCREEN_FILE_OK);
  other();
  digit(1);
  menu_press(&M, &S, (MenuKey){ .kind = MK_OTHER, .ch = 'b' });
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });
  menu_press(&M, &S, (MenuKey){ .kind = MK_N }); // the pilot on file comes back
  CHECK(S.screen == SCREEN_ENROL && !strcmp(S.name, "A"));
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });
  other();
  digit(8); // two players is not offered
  CHECK(S.screen == SCREEN_MAIN && !S.note);
  const Fly quick = digit(6);
  CHECK(quick.fly && !quick.runway && !quick.mission && S.screen == SCREEN_MAIN);

  digit(4);
  digit(1); digit(1); digit(1); // two fit
  CHECK(S.load.counts[0] == 2 && S.load.stations[0].weapon == 0);
  menu_press(&M, &S, (MenuKey){ .kind = MK_DIGIT, .number = 1, .remove = true });
  CHECK(S.load.counts[0] == 1);
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });

  digit(2); digit(2); digit(7); digit(1); digit(1);
  CHECK(S.screen == SCREEN_CONTROL && S.mission == 4);
  digit(6);
  const Fly flown = other();
  CHECK(flown.fly && flown.runway && flown.group == 2 && flown.mission == 4 && flown.stores[0] == 1);
  menu_debrief(&M, &S, &(FlightResult){ .success = true, .ending = ENDING_LANDED, .score = 900, .kills = 2 }); // the quick mission
  CHECK(S.screen == SCREEN_DEBRIEF && S.mission == 4 && !S.progress.completed && !S.progress.score);
  other();
  CHECK(S.screen == SCREEN_MAIN);
  menu_debrief(&M, &S, &(FlightResult){ .id = 4, .success = true, .ending = ENDING_LANDED, .score = 6000, .kills = 2 });
  CHECK(S.screen == SCREEN_DEBRIEF && !S.mission && S.progress.completed == 1 && S.progress.score == 300);

  static char text[SAVE_ROOM];
  // With the launcher's Extras: the mission counts, the score does not, and the pilot is barred, also once saved.
  T = S;
  menu_debrief(&M, &T, &(FlightResult){ .success = true, .ending = ENDING_LANDED, .score = 900, .kills = 2, .extras = true });
  CHECK(T.progress.barred && T.progress.score == 300);
  T = S, T.mission = 4;
  menu_debrief(&M, &T, &(FlightResult){ .id = 4, .success = true, .ending = ENDING_LANDED, .score = 6000, .kills = 2, .extras = true });
  CHECK(T.progress.barred && T.progress.score == 300 && T.progress.completed == 2);
  menu_save(&T, text, sizeof text);
  menu_restore(&M, &T, text);
  CHECK(T.progress.barred);
  menu_save(&S, text, sizeof text);
  menu_restore(&M, &T, text);
  CHECK(!T.progress.barred);

  CHECK(menu_save(&S, text, sizeof text) == strlen(text));
  menu_restore(&M, &T, text);
  CHECK(!strcmp(T.name, "A") && T.theatre == 1 && T.load.counts[0] == 1 && T.progress.score == 300 && T.progress.done_count == 1 && T.progress.luck == LUCK_START + 1);

  // A second pilot starts afresh, the first stays on file, also once saved; his name brings him back.
  T = S;
  S.screen = SCREEN_MAIN;
  digit(1);
  menu_press(&M, &S, (MenuKey){ .kind = MK_OTHER, .ch = 'b' });
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });
  menu_press(&M, &S, (MenuKey){ .kind = MK_Y });
  CHECK(!strcmp(S.name, "B") && !S.progress.score && S.other_count == 1);
  menu_save(&S, text, sizeof text);
  menu_restore(&M, &S, text);
  CHECK(!strcmp(S.name, "B") && !S.progress.score && S.other_count == 1 && S.others[0].progress.score == 300 && S.others[0].rank == T.rank);
  S.screen = SCREEN_MAIN;
  digit(1);
  menu_press(&M, &S, (MenuKey){ .kind = MK_FUNCTION, .number = 6 });
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });
  CHECK(S.screen == SCREEN_FILE_OK && !strcmp(S.name, "A") && S.progress.score == 300 && S.other_count == 1 && !strcmp(S.others[0].name, "B"));
  S = T;

  // Killed by the cruise missile in god mode: the file and the mission stay, to try again.
  T = S, T.mission = 4;
  menu_debrief(&M, &T, &(FlightResult){ .id = 4, .ending = ENDING_NUKED, .extras = true, .god = true });
  CHECK(T.verdict.killed && !T.verdict.closed && T.mission == 4 && T.progress.service == S.progress.service && T.progress.award_count == S.progress.award_count);
  menu_press(&M, &T, (MenuKey){ .kind = MK_OTHER });
  CHECK(T.screen == SCREEN_CONTROL && !strcmp(T.name, S.name));

  // Killed: the outcome still shows the pilot, but the file is gone, and the next key asks for a new one.
  S.mission = 4;
  S.progress.luck = 0;
  menu_debrief(&M, &S, &(FlightResult){ .id = 4, .success = true, .ending = ENDING_CRASHED });
  CHECK(S.verdict.killed && !strcmp(S.name, "A") && S.progress.score >= 300);
  menu_save(&S, text, sizeof text);
  menu_restore(&M, &T, text);
  CHECK(!T.name[0] && !T.progress.score && !T.progress.done_count && !T.progress.award_count && T.progress.luck == LUCK_START && T.load.counts[0] == 1);
  other();
  CHECK(S.screen == SCREEN_ENROL && !S.name[0] && !S.progress.score && !S.progress.completed && !S.mission);
  menu_press(&M, &S, (MenuKey){ .kind = MK_OTHER, .ch = 'a' }); // the same name is a new pilot
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });
  CHECK(S.screen == SCREEN_CONFIRM);

  menu_restore(&M, &T, "openretal-menu 1\nname <b>\nrank 9\nstations 5 5\nscore -7\ndone 1 1 500\n");
  CHECK(!T.name[1] && T.rank == 0 && T.load.counts[0] == 0 && T.progress.score == 0 && T.progress.done_count == 1);
  menu_restore(&M, &T, "older-menu 1\nname B\nrank 1\n"); // a file from before the port had its name
  CHECK(!strcmp(T.name, "B") && T.rank == 1);
  menu_restore(&M, &T, "rubbish");
  CHECK(T.screen == SCREEN_TITLE && !T.name[0]);

  // The opening goes on by itself, round and round until a key; its music gets louder.
  menu_initial(&M, &S);
  S.screen = SCREEN_LOGO;
  const MenuScreen opening[] = { SCREEN_LOGO, SCREEN_TITLE, SCREEN_CREDITS, SCREEN_PILOT, SCREEN_TITLE };
  for (int i = 0; i < 5; i++) {
    CHECK(S.screen == opening[i] && menu_lasts(S.screen) && menu_song(S.screen, 1) == (i ? 1 : 0));
    menu_timeout(&M, &S);
  }
  other();
  CHECK(S.screen == SCREEN_MOUNTAIN);
  menu_timeout(&M, &S);
  menu_timeout(&M, &S);
  CHECK(S.screen == SCREEN_ENROL && !menu_lasts(S.screen));
  CHECK(menu_loudness(SCREEN_TITLE) < menu_loudness(SCREEN_MOUNTAIN) && menu_loudness(SCREEN_MOUNTAIN) < menu_loudness(SCREEN_COMMAND)
    && menu_loudness(SCREEN_COMMAND) < menu_loudness(SCREEN_ENROL) && menu_loudness(SCREEN_ENROL) < menu_loudness(SCREEN_MAIN));
  // A song goes on until another starts.
  CHECK(menu_song(SCREEN_MAIN, 1) == 2 && menu_song(SCREEN_CONTROL, 2) == 2 && menu_song(SCREEN_DEBRIEF, -1) == -1);
  CHECK(menu_song(SCREEN_CONTROL, -1) == 3 && menu_song(SCREEN_MAIN, 3) == 3 && menu_song(SCREEN_MAIN, -1) == 2);
  // Leaving is asked on a screen of its own.
  S.screen = SCREEN_MAIN;
  menu_press(&M, &S, (MenuKey){ .kind = MK_ESCAPE });
  CHECK(S.screen == SCREEN_QUIT && !menu_press(&M, &S, (MenuKey){ .kind = MK_N }).quit && S.screen == SCREEN_MAIN);
  menu_press(&M, &S, (MenuKey){ .kind = MK_ESCAPE });
  CHECK(menu_press(&M, &S, (MenuKey){ .kind = MK_Y }).quit);

  // Everything unlocked: the chosen phase's missions whatever the rank; past the last phase, the last.
  M.campaign.theatres[1].stages[1] = (Stage){ 5, 8, 128 };
  M.campaign.theatres[1].stage_count = 2;
  for (int id = 3; id < 8; id++) { M.campaign.missions[id].exists = true; M.campaign.missions[id].level = 4; }
  menu_initial(&M, &S);
  S.screen = SCREEN_MISSIONS; S.theatre = 1; S.unlocked = true;
  digit(2);
  CHECK(S.screen == SCREEN_CONTROL && S.mission == M.campaign.theatres[1].stages[0].from + 1);
  // The last phase has one mission for each way the war went.
  for (int f = 0; f < FINALES; f++) {
    S.screen = SCREEN_MISSIONS; S.phase = 6; S.finale = (Finale)f;
    digit(2);
    CHECK(S.screen == SCREEN_MISSIONS);
    digit(1);
    CHECK(S.screen == SCREEN_CONTROL && S.mission == 5 + f);
    // Europe's: after it, choosing a mission shows how the war ended; so does that mission done.
    M.campaign.theatres[3] = M.campaign.theatres[1];
    S.theatre = 3;
    for (int way = 0; way < 2; way++) {
      S.phase = way ? 0 : 7;
      if (way) {
        S.mission = 5 + f;
        menu_debrief(&M, &S, &(FlightResult){ .id = 5 + f, .success = true, .ending = ENDING_LANDED });
      } else digit(1);
      CHECK(S.screen == SCREEN_ENDING && S.ending == (Finale)f && menu_song(S.screen, 3) == 5 && menu_lasts(S.screen));
      menu_timeout(&M, &S);
      menu_timeout(&M, &S);
      CHECK(S.screen == SCREEN_ENDING_TOLD && !menu_lasts(S.screen));
      menu_press(&M, &S, (MenuKey){ 0 });
      CHECK(S.screen == (way ? SCREEN_DEBRIEF : SCREEN_CONTROL));
    }
    S.theatre = 1, S.phase = 7, S.screen = SCREEN_CONTROL;
    digit(1);
    CHECK(S.screen == SCREEN_MISSIONS);
  }
  return failures != 0;
}
