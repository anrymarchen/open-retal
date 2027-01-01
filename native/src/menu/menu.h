// The original's start menu (port of src/menu/menu.js and src/menu/load.js): a state, a key in,
// a new state out, and each screen as 320x200 palette indexes. Art, fonts and words are read from
// the player's files. Our settings are not here: they belong to the launcher. No SDL.
#ifndef ORT_MENU_H
#define ORT_MENU_H
#include "../combat/combat.h"

enum { MENU_STORES = 10, STATIONS = 7, NAME_LENGTH = 14, TOP_PILOTS = 9, GOALS_MAX = 20, SPOTS_MAX = 24, MENU_TEXT = 48,
  BASES = 5, WAR_DAYS = 7, WAR_NEWS = 25, MAP_SIDE = 128, SMALL_MAP_SIDE = 64 };

typedef struct { int weapon, count; } Station; // weapon -1: empty
typedef struct { int counts[MENU_STORES]; Station stations[STATIONS]; } Load;

typedef struct {
  int max[MENU_STORES][STATIONS];
  int order[MENU_STORES][80], order_len[MENU_STORES]; // the stations in the order they are filled
  int weights[MENU_STORES];                           // pounds
} Arming;

typedef struct { char name[34]; int score, fate, rank; } Pilot;
typedef struct { char name[MENU_TEXT]; Goal goals[GOALS_MAX]; int goal_count; } MissionText;

typedef struct {
  char title[MENU_TEXT], main[9][MENU_TEXT], theatre_title[MENU_TEXT], theatres[4][MENU_TEXT],
    plane_title[MENU_TEXT], planes[2][MENU_TEXT], weapons[MENU_STORES][MENU_TEXT], arm_help[3][MENU_TEXT],
    top_title[MENU_TEXT], ranks[5][MENU_TEXT], fates[5][MENU_TEXT], control[MENU_TEXT], control_items[5][MENU_TEXT],
    accept[MENU_TEXT], choose_mission[MENU_TEXT], promoted[4][MENU_TEXT], alert_title[MENU_TEXT], alert[400], mission[MENU_TEXT], enrol_ask[MENU_TEXT], yes_no[MENU_TEXT],
    file_ok[2][MENU_TEXT],
    select_base[MENU_TEXT], selected[MENU_TEXT], next_day[MENU_TEXT], war_title[MENU_TEXT], battle[MENU_TEXT],
    group[MENU_TEXT], log[7][MENU_TEXT], outcome_title[MENU_TEXT], score[MENU_TEXT], kills[MENU_TEXT], awards[MENU_TEXT],
    medals[AWARDS][MENU_TEXT], quit[2][MENU_TEXT],
    outcomes[OUTCOME_LINES][80], killed[80], spared[80], warned[80], court[80], closed[80]; // with line breaks
  char bases[4][BASES][MENU_TEXT], about_bases[4][BASES][160], dates[4][WAR_DAYS][MENU_TEXT], news[4][WAR_NEWS][400];
  char battle_sectors[4][FRONTS][4];
} Words;

typedef enum { PICT_TITLE, PICT_MOUNTAIN, PICT_COMMAND, PICT_ENROL, PICT_SKY, PICT_BASE, PICT_LOGO = PICT_BASE + 4, PICT_CREDITS, PICT_PILOT,
  PICT_ENDING, PICT_COUNT = PICT_ENDING + 3 } PictureId;
typedef struct { const uint8_t *px; Palette palette; } MenuPicture;
typedef struct { int x, y; Sprite sprite; } Placed2;

// How the war went, which decides its last mission: the original's EDE8h / 5 (895Ah), in the missions' order.
enum { NO_FRONT = 255 };
typedef enum { FINALE_VICTORY, FINALE_DRAW, FINALE_DEFEAT, FINALES } Finale;
enum { PHASE_LAST = 6, PHASE_OVER }; // of the longest wars; and after it, when only the ending is left

// A line of a war's closing words.
typedef struct { char text[48]; int x, y, part; } EndLine;
enum { END_LINES = 4 };

typedef struct {
  EndLine endings[FINALES][END_LINES];
  MenuPicture pictures[PICT_COUNT];
  Palette control;       // mission control's screen
  Placed2 planes[2][2];
  Sprite icons[MENU_STORES], load_bar;
  Placed2 frame[4];      // mission control's frame
  Placed2 flag;          // beside the outcome when the pilot's file is closed
  Palette flag_palette, war_palettes[4]; // war_palettes: the screens with a theatre's map
  uint8_t thin[128][10], bold[128][20]; // rows of byte pairs
  bool has_thin[128], has_bold[128];
  Sprite maps[4], small_maps[4], fronts[4][FRONTS]; // fronts: over the small map, NO_FRONT where clear; none for Arizona
  int base_count[4], battles[4][FRONTS][2];          // battles: where the tanks fight, 0 without
  Words words;
  Pilot pilots[TOP_PILOTS];
  Campaign campaign;
  MissionText missions[MISSIONS];
  char default_pilot[17], theatre_names[THEATRE_COUNT][24];
  Arming arming;
  bool has_first_stations;
  Station first_stations[STATIONS]; // what the player's log says was armed
} MenuData;

// log: the player's RETAL.LOG, or empty. Fails through ort_fail.
void menu_load(MenuData *menu, const Game *game, Bytes log);

typedef enum {
  SCREEN_TITLE, SCREEN_MOUNTAIN, SCREEN_COMMAND, SCREEN_ENROL, SCREEN_CONFIRM, SCREEN_MAIN, SCREEN_THEATRE, SCREEN_PLANE,
  SCREEN_ARM, SCREEN_TOP, SCREEN_CONTROL, SCREEN_MISSIONS, SCREEN_BRIEFING, SCREEN_LOG, SCREEN_DEBRIEF, SCREEN_FILE_OK,
  SCREEN_LOGO, SCREEN_CREDITS, SCREEN_PILOT, SCREEN_QUIT, // the publisher's logo; the credits, and their picture without them; before leaving
  SCREEN_BASES, SCREEN_WAR,
  SCREEN_PROMOTED, SCREEN_ALERT, // a higher rank, before the list of missions; what Zulu Alert is about
  SCREEN_ENDING, SCREEN_ENDING_HALF, SCREEN_ENDING_TOLD // the end of a war: its picture, then one part of its words, then both
} MenuScreen;

// A pilot on file who is not the one flying.
typedef struct { char name[NAME_LENGTH + 3]; int rank; Progress progress; } PilotFile;
enum { PILOTS_MAX = 32, SAVE_ROOM = 32768 }; // room for menu_save's text

typedef struct {
  MenuScreen screen;
  char name[NAME_LENGTH + 3]; // the program's own pilot is a letter or two longer
  int rank, theatre, plane, mission; // mission: the one accepted, 0 none
  int base, base_marked, base_shown; // the one the plane starts from; on the screen of the bases, the next one and the one described
  bool news_due; // the war update shows before mission control
  Load load;
  char filed[NAME_LENGTH + 3]; // the pilot on file when the enrolment screen was opened
  int filed_rank;
  PilotFile others[PILOTS_MAX];
  int other_count;
  // Not kept: any phase of the war may be flown, whatever the rank. phase from 0; one past a theatre's last is its last.
  bool unlocked;
  int phase;
  Finale finale;
  Finale ending;    // on the screen of a war's end
  bool ending_flown; // after its mission: the outcome is still to come
  bool offered;     // the name on the enrolment screen is the last one: typing replaces it
  Progress progress;
  FlightResult last;                 // for the outcome screen
  Verdict verdict;
} MenuState;

typedef enum { MK_OTHER, MK_DIGIT, MK_ESCAPE, MK_ENTER, MK_BACKSPACE, MK_FUNCTION, MK_Y, MK_N } MenuKeyKind;
typedef struct {
  MenuKeyKind kind;
  int number;  // of MK_DIGIT 0-9, of MK_FUNCTION 1-12
  char ch;     // the letter typed, or 0
  bool remove; // Ctrl, Shift or the right button: take a weapon off
} MenuKey;

typedef struct { bool fly, runway, quit; int theatre, base, plane, group, mission; int stores[9], battle[2]; } Fly; // group and battle: as mission_open's

void menu_initial(const MenuData *menu, MenuState *s);
Fly menu_press(const MenuData *menu, MenuState *s, MenuKey key);
// How long a screen of the opening stays without a key, in milliseconds; 0: until one comes. Then menu_timeout goes on.
int menu_lasts(MenuScreen screen);
void menu_timeout(const MenuData *menu, MenuState *s);
// The song of a screen, 0 to 5 or -1, when `playing` was heard on the one before; and the music's loudness there, 0 to 255.
int menu_song(MenuScreen screen, int playing);
int menu_loudness(MenuScreen screen);
// A mission was flown.
void menu_debrief(const MenuData *menu, MenuState *s, const FlightResult *result);

typedef struct { int x, y, w, h; MenuKey key; } Spot;
typedef struct { const Palette *palette; Spot spots[SPOTS_MAX]; int spot_count; } MenuFrame;
void menu_draw(const MenuData *menu, const MenuState *s, uint8_t pixels[SCREEN_PIXELS], MenuFrame *frame);

void menu_add_store(const Arming *a, Load *load, int weapon);
void menu_remove_store(const Arming *a, Load *load, int weapon);

// What is kept between visits, as text. menu_save returns the length. menu_restore starts from
// menu_initial and takes only what checks out.
size_t menu_save(const MenuState *s, char *text, size_t room);
void menu_restore(const MenuData *menu, MenuState *s, const char *text);

#endif
