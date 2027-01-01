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
  CHECK(S.screen == SCREEN_MAIN);
  digit(3); digit(2);
  CHECK(!digit(6).fly && S.screen == SCREEN_ALERT && other().plane == 1);
  digit(3); digit(1);
  const Fly quick = (digit(6), other());
  CHECK(!quick.plane);
  CHECK(quick.fly && !quick.runway && !quick.mission && S.screen == SCREEN_MAIN);

  digit(4);
  digit(1); digit(1); digit(1); // two fit
  CHECK(S.load.counts[0] == 2 && S.load.stations[0].weapon == 0);
  menu_press(&M, &S, (MenuKey){ .kind = MK_DIGIT, .number = 1, .remove = true });
  CHECK(S.load.counts[0] == 1);
  menu_press(&M, &S, (MenuKey){ .kind = MK_ENTER });

  digit(2); digit(2); digit(7);
  CHECK(S.screen == SCREEN_WAR); // a theatre newly chosen: its war first
  other(); digit(1); digit(1);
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
  CHECK(menu_song(SCREEN_MAIN, 1) == 2 && menu_song(SCREEN_PLANE, 2) == 2 && menu_song(SCREEN_ENROL, 2) == 2 && menu_song(SCREEN_DEBRIEF, -1) == -1);
  // Mission control has its own, going in and coming out.
  CHECK(menu_song(SCREEN_CONTROL, 2) == 3 && menu_song(SCREEN_WAR, 2) == 3 && menu_song(SCREEN_MISSIONS, 3) == 3 && menu_song(SCREEN_CONTROL, -1) == 3);
  CHECK(menu_song(SCREEN_MAIN, 3) == 2 && menu_song(SCREEN_MAIN, -1) == 2);
  // After a war's end, and for the next pilot.
  CHECK(menu_song(SCREEN_DEBRIEF, 5) == 5 && menu_song(SCREEN_CONTROL, 5) == 3 && menu_song(SCREEN_ENROL, 5) == 1 && menu_song(SCREEN_ENROL, -1) == 1);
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
  // What the alert says can be left again; any other key flies.
  menu_initial(&M, &S);
  S.screen = SCREEN_MAIN;
  digit(6);
  CHECK(!menu_press(&M, &S, (MenuKey){ .kind = MK_ESCAPE }).fly && S.screen == SCREEN_MAIN);
  // A day that asks for more missions than the rank shows: the pilot goes up, as far as he must. A mission done is not flown again.
  M.campaign.theatres[1] = (Theatre_){ { { 3, 6, 2 }, { 6, 7, 128 } }, 2 };
  for (int id = 3; id < 7; id++) { M.campaign.missions[id].exists = true; M.campaign.missions[id].level = id == 3 ? 0 : id - 2; }
  S.theatre = 1, S.rank = 0, S.screen = SCREEN_CONTROL;
  digit(1);
  CHECK(S.screen == SCREEN_PROMOTED && S.rank == 1 && menu_song(S.screen, 3) == 4 && menu_song(SCREEN_MISSIONS, 4) == 3);
  other();
  CHECK(S.screen == SCREEN_PROMOTED && S.rank == 2);
  other();
  CHECK(S.screen == SCREEN_MISSIONS && S.rank == 2);
  S.progress.done[0] = 3, S.progress.done_count = 1;
  digit(1);
  CHECK(S.screen == SCREEN_MISSIONS && !S.mission);
  digit(2);
  CHECK(S.screen == SCREEN_CONTROL && S.mission == 4);
  S.unlocked = true, S.phase = 0, S.screen = SCREEN_MISSIONS;
  digit(1);
  CHECK(S.mission == 3);
  // The next day is offered once enough is done; the war update shows it.
  M.campaign.theatres[2] = (Theatre_){ { { 6, 8, 2 }, { 8, 9, 128 }, { 9, 12, 128 } }, 3 };
  for (int i = 6; i < 12; i++) M.campaign.missions[i].exists = true;
  M.base_count[2] = 3;
  M.campaign.enemy_bases[2] = 1 << 2;
  const MenuKey next = { .kind = MK_N }, enter = { .kind = MK_ENTER }, escape = { .kind = MK_ESCAPE };
  menu_initial(&M, &S);
  S.theatre = 2, S.base = 0, S.screen = SCREEN_MISSIONS;
  S.progress.done[0] = 6, S.progress.done_count = 1;
  menu_press(&M, &S, next);
  CHECK(S.screen == SCREEN_MISSIONS && !S.progress.stage[2]);
  S.progress.done[1] = 7, S.progress.done_count = 2;
  menu_press(&M, &S, next);
  CHECK(S.screen == SCREEN_WAR && S.progress.stage[2] == 1 && campaign_front(&S.progress, 2) == FRONT_START + 1);
  other();
  CHECK(S.screen == SCREEN_CONTROL);
  digit(2);
  CHECK(S.screen == SCREEN_WAR); // to be seen again
  other();

  // A base: an enemy's is only looked at, Esc leaves things as they were.
  digit(3);
  CHECK(S.screen == SCREEN_BASES);
  digit(2); digit(3);
  CHECK(S.base_shown == 2 && S.base_marked == 1 && S.base == 0);
  menu_press(&M, &S, enter);
  CHECK(S.screen == SCREEN_CONTROL && S.base == 1);
  digit(3); digit(1);
  menu_press(&M, &S, escape);
  CHECK(S.screen == SCREEN_CONTROL && S.base == 1);
  S.screen = SCREEN_THEATRE;
  digit(3); // the same theatre again
  CHECK(S.base == 1);
  S.screen = SCREEN_THEATRE;
  digit(2);
  CHECK(S.base == 0);
  S.screen = SCREEN_THEATRE;
  digit(1);
  CHECK(S.base == 1); // Arizona's first is not in use
  S.screen = SCREEN_MAIN;
  digit(7);
  CHECK(S.screen == SCREEN_CONTROL); // and it has no war

  // The base, the front and the report are kept; a file from before them still loads.
  strcpy(S.name, "C");
  S.theatre = 2, S.base = 1, S.progress.gain[2] = 2, S.progress.news[2] = 20;
  menu_save(&S, text, sizeof text);
  menu_restore(&M, &T, text);
  CHECK(T.base == 1 && campaign_front(&T.progress, 2) == FRONT_START + 2 && T.progress.news[2] == 20);
  menu_restore(&M, &T, "openretal-menu 1\nname B\ntheatre 2\nstage 0 0 1 0\n");
  CHECK(T.progress.stage[2] == 1 && campaign_front(&T.progress, 2) == FRONT_START && !T.progress.news[2] && !T.base);
  menu_restore(&M, &T, "openretal-menu 1\nname B\ntheatre 2\nbase 2\nfront 7 7 99 7\nnews 0 0 99 0\n");
  CHECK(!T.base && campaign_front(&T.progress, 2) == FRONT_START && !T.progress.news[2]);

  // The last day's only mission is the one the front picks: victory, draw, defeat.
  const int fronts[] = { 14, 10, 7, 2 }, picked[] = { 9, 9, 10, 11 };
  for (int i = 0; i < 4; i++) {
    S.screen = SCREEN_MISSIONS, S.theatre = 2, S.mission = 0;
    S.progress.stage[2] = 2, S.progress.gain[2] = fronts[i] - FRONT_START;
    digit(1);
    CHECK(S.mission == picked[i]);
  }
  return failures != 0;
}
