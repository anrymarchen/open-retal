// The original's start menu, headless (port of src/menu/menu.js, without the options screens:
// our settings belong to the launcher).
#include <stdlib.h>
#include <string.h>

#include "menu.h"

enum { BLACK = 0, BOLD = 15, OUTLINE = 0, ENROL_GREEN = 9, ENROL_RED = 6, CONTROL_GREEN = 14, CONTROL_RED = 13,
  CONTROL_DONE = 256 + 6 }; // the darker green, and black for its own darker tone: pixels keep the low byte

// ---- the arming screen's loads ---------------------------------------------------------------
static Load empty_load(void) {
  Load l = { { 0 }, { { 0, 0 } } };
  for (int s = 0; s < STATIONS; s++) l.stations[s].weapon = -1;
  return l;
}

// Adds one store to the first station, in the weapon's own order, that can take it.
void menu_add_store(const Arming *a, Load *load, int w) {
  for (int i = 0; i < a->order_len[w]; i++) {
    const int at = a->order[w][i];
    Station *s = &load->stations[at];
    if ((s->count == 0 || s->weapon == w) && s->count < a->max[w][at]) {
      s->weapon = w;
      s->count++;
      load->counts[w]++;
      return;
    }
  }
}

// Takes one back, from the last station in that order that holds the weapon.
void menu_remove_store(const Arming *a, Load *load, int w) {
  for (int i = a->order_len[w] - 1; i >= 0; i--) {
    Station *s = &load->stations[a->order[w][i]];
    if (s->weapon == w && s->count > 0) {
      if (!--s->count) s->weapon = -1;
      load->counts[w]--;
      return;
    }
  }
}

static int weight(const Arming *a, const Load *load) {
  int sum = 0;
  for (int w = 0; w < MENU_STORES; w++) sum += load->counts[w] * a->weights[w];
  return sum;
}

// A load given station by station; false, and *out untouched, when it cannot be.
static bool placed(const Arming *a, const Station list[STATIONS], Load *out) {
  Load load = empty_load();
  for (int at = 0; at < STATIONS; at++) {
    const int w = list[at].weapon, n = list[at].count;
    if (w == -1) continue;
    if (w < 0 || w >= MENU_STORES || n < 1 || n > a->max[w][at]) return false;
    load.stations[at] = list[at];
    load.counts[w] += n;
  }
  *out = load;
  return true;
}

// ---- keys --------------------------------------------------------------------------------------
// Arizona's first is not in use any more.
static int first_base(int theatre) { return theatre == 0; }

// Two wars pick their last mission by how they went (895A).
static Finale finale_of(const MenuState *s) { return (Finale)(FINALES - 1 - campaign_front(&s->progress, s->theatre) / 5); }

void menu_initial(const MenuData *menu, MenuState *s) {
  memset(s, 0, sizeof *s);
  s->load = empty_load();
  s->progress.service = SERVICE_START;
  s->progress.luck = LUCK_START;
  s->base = first_base(s->theatre);
  s->news_due = true;
  if (menu->has_first_stations) placed(&menu->arming, menu->first_stations, &s->load); // as the original's own log has it
}

// The pilot is killed, court-martialled or gone over: nothing is left of the file, as in the original.
static void strike_off(MenuState *s) {
  s->progress = (Progress){ .service = SERVICE_START, .luck = LUCK_START };
  s->name[0] = s->filed[0] = 0;
  s->rank = s->mission = 0;
  s->news_due = true;
  s->offered = false;
  s->verdict.closed = false;
}

static void set_name(MenuState *s, const char *name) {
  char copy[sizeof s->name] = ""; // all of it is copied, past the end too
  while (*name == ' ') name++;
  snprintf(copy, sizeof copy, "%s", name);
  for (size_t n = strlen(copy); n && copy[n - 1] == ' '; n--) copy[n - 1] = 0;
  memcpy(s->name, copy, sizeof copy);
}

// The enrolment screen opens on the pilot flying.
static void enrol(MenuState *s) {
  snprintf(s->filed, sizeof s->filed, "%s", s->name);
  s->filed_rank = s->rank;
  s->offered = true;
  s->screen = SCREEN_ENROL;
}

static int on_file(const MenuState *s, const char *name) {
  for (int i = 0; i < s->other_count; i++) if (!strcmp(s->others[i].name, name)) return i;
  return -1;
}

// Puts the pilot who was flying on file; false when there is no room. The program's own needs a file only once he has flown.
static bool put_away(const MenuData *menu, MenuState *s) {
  const Progress *p = &s->progress;
  if (!s->filed[0] || (!strcmp(s->filed, menu->default_pilot) && !p->score && !p->kills && !p->completed)) return true;
  if (s->other_count == PILOTS_MAX) return false;
  PilotFile *f = &s->others[s->other_count++];
  *f = (PilotFile){ .rank = s->filed_rank, .progress = *p };
  snprintf(f->name, sizeof f->name, "%s", s->filed);
  return true;
}

// Takes a pilot on file, and puts the one who was flying in his place.
static void take_over(const MenuData *menu, MenuState *s, int i) {
  const PilotFile f = s->others[i];
  memmove(&s->others[i], &s->others[i + 1], (size_t)(s->other_count - i - 1) * sizeof f);
  s->other_count--;
  put_away(menu, s);
  s->rank = f.rank;
  s->progress = f.progress;
  s->mission = 0;
  s->news_due = true;
}

// The missions of the list: the stage's that the rank allows, or with everything unlocked all of the chosen phase's.
static int listed(const MenuData *menu, const MenuState *s, int ids[OFFERED_MAX]) {
  const Theatre_ *t = &menu->campaign.theatres[s->theatre];
  if (!s->unlocked && t->stage_count > 1 && s->progress.stage[s->theatre] == t->stage_count - 1) {
    const Stage *end = &t->stages[t->stage_count - 1];
    if (end->to - end->from == FINALES) { ids[0] = end->from + (int)finale_of(s); return 1; }
  }
  if (!s->unlocked) return campaign_offered(&menu->campaign, s->theatre, &s->progress, s->rank, ids);
  if (!t->stage_count) return 0;
  const bool last = s->phase >= t->stage_count - 1;
  const Stage *at = &t->stages[last ? t->stage_count - 1 : s->phase];
  // Two wars have three last missions, one for each way they went.
  if (last && t->stage_count > 1 && at->to - at->from == FINALES) { ids[0] = at->from + (int)s->finale; return 1; }
  int n = 0;
  for (int id = at->from; id < at->to && n < OFFERED_MAX; id++) if (menu->campaign.missions[id].exists) ids[n++] = id;
  return n;
}

// The day of the war and its front line, the chosen ones with everything unlocked.
static int war_day(const MenuData *menu, const MenuState *s) {
  const int day = s->unlocked ? s->phase : s->progress.stage[s->theatre], last = menu->campaign.theatres[s->theatre].stage_count - 1;
  return day < last ? day : last < 0 ? 0 : last;
}
static int war_front(const MenuState *s) { return s->unlocked ? 12 - 5 * (int)s->finale : campaign_front(&s->progress, s->theatre); }
static int war_news(const MenuData *menu, const MenuState *s) {
  static const int WAY[FINALES] = { 17, 9, 1 };
  const int day = war_day(menu, s), said = s->progress.news[s->theatre];
  if (s->theatre == 1 || !day) return day;
  return s->unlocked ? WAY[s->finale] + day : said ? said : 9;
}

static bool enemy_base(const MenuData *menu, int theatre, int base) { return menu->campaign.enemy_bases[theatre] >> base & 1; }

// The war update comes first when there is news (75A1); Arizona has no war.
// 882B: to the list of missions, past a promotion for each rank that the day asks for.
static void to_missions(const MenuData *menu, MenuState *s) {
  const Theatre_ *t = &menu->campaign.theatres[s->theatre];
  const int day = s->progress.stage[s->theatre];
  const bool finale = t->stage_count > 1 && day == t->stage_count - 1 && t->stages[day].to - t->stages[day].from == FINALES; // the war picks that one
  s->screen = SCREEN_MISSIONS;
  if (s->unlocked || finale || !campaign_promotes(&menu->campaign, s->theatre, &s->progress, s->rank)) return;
  s->rank++;
  s->screen = SCREEN_PROMOTED;
}

static void to_control(MenuState *s) {
  s->screen = s->news_due && s->theatre ? SCREEN_WAR : SCREEN_CONTROL;
  s->news_due = false;
}

// Europe's war has three ends in pictures (900A: 93E0), each with a mission before it; a phase past the last has only
// the end left. The Middle East's and the Pacific's end in a report, which is not in the port yet.
static bool war_ends(const MenuData *menu, const MenuState *s) {
  const Theatre_ *t = &menu->campaign.theatres[s->theatre];
  return s->theatre == THEATRE_COUNT - 1 && t->stage_count > 1 && t->stages[t->stage_count - 1].to - t->stages[t->stage_count - 1].from == FINALES;
}

Fly menu_press(const MenuData *menu, MenuState *s, MenuKey key) {
  Fly fly = { 0 };
  const int n = key.kind == MK_DIGIT ? key.number : -1;
  const bool back = key.kind == MK_ESCAPE;
#define TO(to) do { s->screen = (to); return fly; } while (0)
  switch (s->screen) {
    case SCREEN_LOGO: TO(SCREEN_TITLE);
    case SCREEN_TITLE: case SCREEN_CREDITS: case SCREEN_PILOT: TO(SCREEN_MOUNTAIN);
    case SCREEN_MOUNTAIN: TO(SCREEN_COMMAND);
    case SCREEN_COMMAND: // as the original, the pilot is asked for at every start
      if (!s->name[0]) set_name(s, menu->default_pilot); // the original's own pilot is there to take
      enrol(s);
      return fly;
    case SCREEN_ENROL: {
      if (key.kind == MK_FUNCTION && key.number >= 1 && key.number <= 5) s->rank = key.number - 1;
      else if (key.kind == MK_FUNCTION && key.number == 6 && s->other_count) { // ours: the next pilot on file
        const int i = on_file(s, s->name) + 1;
        set_name(s, i < s->other_count ? s->others[i].name : s->filed);
        s->rank = i < s->other_count ? s->others[i].rank : s->filed_rank;
        s->offered = true;
      } else if (back) { // nobody else after all
        if (s->filed[0]) { set_name(s, s->filed); s->rank = s->filed_rank; }
        set_name(s, s->name);
        if (!s->name[0]) set_name(s, menu->default_pilot);
        TO(SCREEN_MAIN);
      } else if (key.kind == MK_ENTER) {
        if (!s->name[strspn(s->name, " ")]) return fly;
        set_name(s, s->name);
        // A pilot on file needs no asking; a new one does.
        if (!strcmp(s->name, s->filed)) TO(SCREEN_FILE_OK);
        const int i = on_file(s, s->name);
        if (i < 0) TO(SCREEN_CONFIRM);
        take_over(menu, s, i);
        TO(SCREEN_FILE_OK);
      } else if (key.kind == MK_BACKSPACE) {
        s->offered = false;
        if (s->name[0]) s->name[strlen(s->name) - 1] = 0;
      } else {
        char c = key.ch;
        const bool fits = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '\'';
        if (fits && (s->offered || strlen(s->name) < NAME_LENGTH)) {
          if (s->offered || !strcmp(s->name, menu->default_pilot)) s->name[0] = 0;
          s->offered = false;
          if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
          const size_t len = strlen(s->name);
          s->name[len] = c;
          s->name[len + 1] = 0;
        }
      }
      return fly;
    }
    case SCREEN_CONFIRM:
      if (key.kind == MK_Y) { // another pilot, with a file of his own
        if (!put_away(menu, s)) { set_name(s, s->filed); s->rank = s->filed_rank; TO(SCREEN_ENROL); }
        s->progress = (Progress){ .service = SERVICE_START, .luck = LUCK_START };
        s->mission = 0;
        s->news_due = true;
        TO(SCREEN_MAIN);
      }
      if (key.kind == MK_N || back) { set_name(s, s->filed); s->offered = true; TO(SCREEN_ENROL); }
      return fly;
    case SCREEN_FILE_OK: TO(SCREEN_MAIN);
    case SCREEN_MAIN:
      if (back) TO(SCREEN_QUIT);
      if (n == 1) { enrol(s); return fly; }
      if (n == 2) TO(SCREEN_THEATRE);
      if (n == 3) TO(SCREEN_PLANE);
      if (n == 4) TO(SCREEN_ARM);
      if (n == 5) TO(SCREEN_TOP);
      if (n == 6) TO(SCREEN_ALERT);
      if (n == 7) { to_control(s); return fly; }
      return fly;
    case SCREEN_ALERT: // E817
      s->screen = SCREEN_MAIN;
      if (back) return fly;
      return (Fly){ .fly = true, .theatre = s->theatre, .base = s->base, .plane = s->plane };
    case SCREEN_PROMOTED: to_missions(menu, s); return fly;
    case SCREEN_THEATRE:
      if (n >= 1 && n <= 4) {
        if (s->theatre != n - 1) s->base = first_base(n - 1);
        s->theatre = n - 1; s->news_due = true; s->mission = 0; TO(SCREEN_MAIN);
      }
      if (back) TO(SCREEN_MAIN);
      return fly;
    case SCREEN_PLANE:
      if (n == 1 || n == 2) { s->plane = n - 1; TO(SCREEN_MAIN); }
      if (back) TO(SCREEN_MAIN);
      return fly;
    case SCREEN_ARM:
      if (back || key.kind == MK_ENTER) TO(SCREEN_MAIN);
      if (n >= 0) (key.remove ? menu_remove_store : menu_add_store)(&menu->arming, &s->load, (n + 9) % 10); // 1..9, then 0
      return fly;
    case SCREEN_TOP: TO(SCREEN_MAIN);
    case SCREEN_CONTROL:
      if (n == 1 && s->unlocked && s->phase == PHASE_OVER && war_ends(menu, s)) { s->ending = s->finale; s->ending_flown = false; TO(SCREEN_ENDING); }
      if (n == 1) { to_missions(menu, s); return fly; }
      if (n == 4) TO(SCREEN_LOG);
      if (n == 2) { s->news_due = true; to_control(s); return fly; }
      if (n == 3) { s->base_marked = s->base_shown = s->base; TO(SCREEN_BASES); }
      if (n == 5 || back) TO(SCREEN_MAIN);
      if (n == 6 && s->mission) TO(SCREEN_BRIEFING);
      return fly;
    case SCREEN_WAR: TO(SCREEN_CONTROL);
    case SCREEN_BASES: // 71C4: an enemy's base is described, but not taken
      if (n >= 1 && n <= menu->base_count[s->theatre]) {
        s->base_shown = n - 1;
        if (!enemy_base(menu, s->theatre, n - 1)) s->base_marked = n - 1;
      }
      if (key.kind == MK_ENTER) s->base = s->base_marked;
      if (key.kind == MK_ENTER || back) TO(SCREEN_CONTROL);
      return fly;
    case SCREEN_MISSIONS: {
      if (key.kind == MK_N && !s->unlocked && campaign_may_go_on(&menu->campaign, s->theatre, &s->progress, s->rank)) { // the next day
        campaign_go_on(&menu->campaign, s->theatre, &s->progress, s->rank);
        s->mission = 0;
        s->news_due = true;
        to_control(s);
        return fly;
      }
      const int chosen = n == 0 ? 10 : n;
      int ids[OFFERED_MAX];
      const int count = listed(menu, s, ids);
      if (chosen > 0 && chosen <= count && (s->unlocked || !campaign_done(&s->progress, ids[chosen - 1]))) { // 8932: none a second time
        s->mission = ids[chosen - 1]; TO(SCREEN_CONTROL); }
      if (back) TO(SCREEN_CONTROL);
      return fly;
    }
    case SCREEN_BRIEFING:
      if (back) TO(SCREEN_CONTROL);
      // A mission's units are the group of its place among the theatre's numbers; groups count from 1,
      // as mission_open has them, and 0 is the quick mission.
      fly = (Fly){ .fly = true, .runway = true, .theatre = s->theatre, .base = s->base, .plane = s->plane,
        .group = s->mission - menu->campaign.theatres[s->theatre].stages[0].from + 1, .mission = s->mission };
      if (war_day(menu, s)) memcpy(fly.battle, menu->battles[s->theatre][war_front(s)], sizeof fly.battle); // 76C6
      for (int w = 0; w < 9; w++) fly.stores[w] = s->load.counts[w];
      s->screen = SCREEN_CONTROL;
      return fly;
    case SCREEN_QUIT: // DADE: nothing but these is taken
      if (key.kind == MK_Y) fly.quit = true;
      if (key.kind == MK_N || back) TO(SCREEN_MAIN);
      return fly;
    case SCREEN_LOG: TO(SCREEN_CONTROL);
    case SCREEN_DEBRIEF:
      if (s->verdict.closed) { strike_off(s); TO(SCREEN_ENROL); }
      TO(s->last.id ? SCREEN_CONTROL : SCREEN_MAIN);
    case SCREEN_ENDING: TO(SCREEN_ENDING_HALF);
    case SCREEN_ENDING_HALF: TO(SCREEN_ENDING_TOLD);
    case SCREEN_ENDING_TOLD: TO(s->ending_flown ? SCREEN_DEBRIEF : SCREEN_CONTROL);
  }
#undef TO
  return fly;
}

// D2 to 1D8, in hundredths of a second there.
int menu_lasts(MenuScreen screen) {
  switch (screen) {
    case SCREEN_LOGO: return 2500;
    case SCREEN_ENDING: return 2000;
    case SCREEN_ENDING_HALF: return 1500;
    case SCREEN_TITLE: return 7500;
    case SCREEN_PILOT: return 5000;
    case SCREEN_CREDITS: case SCREEN_MOUNTAIN: case SCREEN_COMMAND: return 10000;
    default: return 0;
  }
}

void menu_timeout(const MenuData *menu, MenuState *s) {
  switch (s->screen) {
    case SCREEN_TITLE: s->screen = SCREEN_CREDITS; break; // round and round until a key comes
    case SCREEN_CREDITS: s->screen = SCREEN_PILOT; break;
    case SCREEN_PILOT: s->screen = SCREEN_TITLE; break;
    default: if (menu_lasts(s->screen)) menu_press(menu, s, (MenuKey){ 0 });
  }
}

// C5 to 200, D79A, 7594, F6C2, F6CF: a song goes on until another starts. A flight ends in silence.
int menu_song(MenuScreen screen, int playing) {
  switch (screen) {
    case SCREEN_LOGO: return 0;
    case SCREEN_TITLE: case SCREEN_CREDITS: case SCREEN_PILOT: case SCREEN_MOUNTAIN: case SCREEN_COMMAND: return 1;
    case SCREEN_ENROL: case SCREEN_CONFIRM: case SCREEN_FILE_OK: return playing < 0 || playing == 5 ? 1 : playing;
    case SCREEN_MAIN: return 2; // from mission control too
    case SCREEN_THEATRE: case SCREEN_PLANE: case SCREEN_ARM: case SCREEN_TOP: case SCREEN_ALERT: case SCREEN_QUIT: return playing < 0 ? 2 : playing;
    case SCREEN_DEBRIEF: return playing; // the end of a war is told before it
    case SCREEN_ENDING: case SCREEN_ENDING_HALF: case SCREEN_ENDING_TOLD: return 5;
    case SCREEN_PROMOTED: return 4; // 879A, and 880B after it
    default: return 3; // mission control and what it leads to
  }
}

int menu_loudness(MenuScreen screen) {
  switch (screen) {
    case SCREEN_LOGO: return 240; // the driver's own
    case SCREEN_TITLE: case SCREEN_CREDITS: case SCREEN_PILOT: return 160;
    case SCREEN_MOUNTAIN: return 180;
    case SCREEN_COMMAND: return 200;
    case SCREEN_ENROL: case SCREEN_CONFIRM: case SCREEN_FILE_OK: return 220;
    default: return 240;
  }
}

void menu_debrief(const MenuData *menu, MenuState *s, const FlightResult *r) {
  s->last = *r;
  s->last.theatre = s->theatre;
  s->last.id = r->id ? s->mission : 0;
  if (s->last.id) {
    s->verdict = campaign_record(&menu->campaign, &s->progress, &s->last, s->rank);
    if (r->success && !s->verdict.closed && !s->verdict.killed) s->mission = 0;
  } else { // the quick mission leaves the pilot's file alone
    s->verdict = (Verdict){ .line = campaign_outcome_line(r) };
    if (r->extras) s->progress.barred = true;
  }
  s->screen = SCREEN_DEBRIEF;
  // The war's last mission done: its end comes before the outcome (F514).
  if (!s->last.id || !r->success || s->verdict.closed || s->verdict.killed || !war_ends(menu, s)) return;
  const Theatre_ *t = &menu->campaign.theatres[s->theatre];
  const int f = s->last.id - t->stages[t->stage_count - 1].from;
  if (f >= 0 && f < FINALES) { s->ending = (Finale)f; s->ending_flown = true; s->screen = SCREEN_ENDING; }
}

// ---- drawing -----------------------------------------------------------------------------------
typedef struct { const MenuData *menu; uint8_t *px; MenuFrame *out; int ink; } Ink;

static void sprite(Ink *k, Sprite s, int x, int y, int clear) { draw_blit(k->px, s, x, y, clear, 0, s.h); }

// The bold font: fixed 8 pixels; of each pair the first byte is the black edge, the second the letter.
static void bold(Ink *k, const char *text, int x, int y) {
  for (int n = 0; text[n]; n++) {
    const unsigned char c = (unsigned char)text[n];
    if (c == ' ' || c >= 128 || !k->menu->has_bold[c]) continue;
    const uint8_t *g = k->menu->bold[c];
    for (int r = 0; r < 10; r++) for (int i = 0; i < 8; i++) {
      const int bit = 128 >> i;
      if (g[2 * r + 1] & bit) set_pixel(k->px, x + 8 * n + i, y + r, BOLD);
      else if (g[2 * r] & bit) set_pixel(k->px, x + 8 * n + i, y + r, OUTLINE);
    }
  }
}

// The darker tone that goes with a colour of the thin font, as seen in the original.
static int darker(int colour) {
  switch (colour) {
    case CONTROL_RED: return 5;
    case CONTROL_GREEN: return 6;
    case CONTROL_DONE: return 0;
    case ENROL_RED: return 1;
    case ENROL_GREEN: return 2;
    default: return 8; // of the white under a base's picture
  }
}

// The thin font is as wide as each letter; a pixel with only its second bit is in the darker tone.
static const uint8_t *thin_glyph(const MenuData *m, char c) {
  const unsigned char u = (unsigned char)c;
  return u < 128 && m->has_thin[u] ? m->thin[u] : NULL;
}
static int width_of(const uint8_t *g) {
  if (!g) return 3;
  int used = 0, w = 8;
  for (int i = 0; i < 10; i++) used |= g[i];
  while (w > 1 && !(used & (1 << (8 - w)))) w--;
  return w;
}
static int thin_width(const Ink *k, const char *text) {
  int sum = -1;
  for (; *text; text++) sum += width_of(thin_glyph(k->menu, *text)) + 1;
  return sum;
}
static void thin(Ink *k, const char *text, int x, int y, int colour) {
  for (; *text; text++) {
    const uint8_t *g = thin_glyph(k->menu, *text);
    if (g) for (int r = 0; r < 5; r++) for (int i = 0; i < 8; i++) if (g[2 * r + 1] & (128 >> i)) set_pixel(k->px, x + i, y + r, g[2 * r] & (128 >> i) ? colour : darker(colour));
    x += width_of(g) + 1;
  }
}
static void number(Ink *k, int value, int x, int y, int colour) {
  char t[16];
  snprintf(t, sizeof t, "%d", value);
  thin(k, t, x, y, colour);
}
static void block(Ink *k, int x, int y, int c) { for (int j = 0; j < 5; j++) for (int i = 0; i < 4; i++) set_pixel(k->px, x + i, y + j, j % 4 ? c : darker(c)); }

static void spot(Ink *k, int x, int y, int w, int h, MenuKeyKind kind, int n) {
  if (k->out->spot_count < SPOTS_MAX) k->out->spots[k->out->spot_count++] = (Spot){ x, y, w, h, { .kind = kind, .number = n } };
}
static void anywhere(Ink *k) { spot(k, 0, 0, SCREEN_W, SCREEN_H, MK_OTHER, 0); }
static void item(Ink *k, const char *text, int x, int y, MenuKeyKind kind, int n) {
  bold(k, text, x, y);
  spot(k, x, y, 8 * (int)strlen(text), 11, kind, n);
}
static void thin_item(Ink *k, const char *text, int x, int y, int n) {
  thin(k, text, x, y, k->ink);
  spot(k, x, y - 2, thin_width(k, text), 9, MK_DIGIT, n);
}
static void pilot(Ink *k, const MenuState *s) {
  char line[96];
  block(k, 82, 172, k->ink);
  block(k, 82, 179, k->ink);
  snprintf(line, sizeof line, "%s   %s", k->menu->words.ranks[s->rank], s->name);
  thin(k, line, 92, 172, k->ink);
  thin(k, k->menu->words.group, 92, 179, k->ink);
}
static void screen_frame(Ink *k) { for (int i = 0; i < 4; i++) sprite(k, k->menu->frame[i].sprite, k->menu->frame[i].x, k->menu->frame[i].y, -1); }

static const MenuPicture *picture_of(const MenuData *m, const MenuState *s) {
  switch (s->screen) {
    case SCREEN_LOGO: return &m->pictures[PICT_LOGO];
    case SCREEN_ENDING: case SCREEN_ENDING_HALF: case SCREEN_ENDING_TOLD: return &m->pictures[PICT_ENDING + (int)s->ending];
    case SCREEN_CREDITS: return &m->pictures[PICT_CREDITS];
    case SCREEN_PILOT: return &m->pictures[PICT_PILOT];
    case SCREEN_TITLE: return &m->pictures[PICT_TITLE];
    case SCREEN_MOUNTAIN: return &m->pictures[PICT_MOUNTAIN];
    case SCREEN_COMMAND: return &m->pictures[PICT_COMMAND];
    case SCREEN_ENROL: case SCREEN_CONFIRM: case SCREEN_FILE_OK: return &m->pictures[PICT_ENROL];
    case SCREEN_BRIEFING: return &m->pictures[PICT_BASE + s->theatre];
    case SCREEN_CONTROL: case SCREEN_MISSIONS: case SCREEN_LOG: case SCREEN_DEBRIEF: case SCREEN_QUIT:
    case SCREEN_BASES: case SCREEN_WAR: case SCREEN_PROMOTED: case SCREEN_ALERT: return NULL;
    default: return &m->pictures[PICT_SKY];
  }
}

static void armament(Ink *k, const MenuState *s) {
  const MenuData *m = k->menu;
  char t[24];
  for (int i = 0; i < 2; i++) sprite(k, m->planes[s->plane][i].sprite, m->planes[s->plane][i].x, m->planes[s->plane][i].y, -1);
  const int left = s->plane ? 8 : 144;
  for (int i = 0; i < MENU_STORES; i++) {
    const int x = left + (i < 5 ? 0 : 88), y = 15 + 30 * (i % 5);
    snprintf(t, sizeof t, "%d:", (i + 1) % 10);
    bold(k, t, x, y);
    sprite(k, m->icons[i], x + 16, y - 9, 3);
    bold(k, m->words.weapons[i], x + 32, y - 6);
    snprintf(t, sizeof t, "%02d", s->load.counts[i]);
    bold(k, t, x + 32, y + 5);
    spot(k, x, y - 9, 80, 28, MK_DIGIT, (i + 1) % 10);
  }
  const int x = s->plane ? 8 : 80;
  for (int i = 0; i < 3; i++) bold(k, m->words.arm_help[i], x, 160 + 12 * i);
  spot(k, x, 184, 130, 11, MK_ENTER, 0);
  const int gauge = s->plane ? 160 : 256;
  snprintf(t, sizeof t, "%05dLB", weight(&m->arming, &s->load));
  bold(k, t, gauge, 160);
  sprite(k, m->load_bar, gauge, 172, 3);
  for (int i = 0; i < STATIONS; i++) t[i] = (char)('0' + s->load.stations[i].count);
  t[STATIONS] = 0;
  bold(k, t, gauge, 184);
}

static void best_pilots(Ink *k, const MenuState *s) {
  const MenuData *m = k->menu;
  Pilot table[TOP_PILOTS + 1 + PILOTS_MAX];
  int count = 0;
  for (int i = 0; i <= TOP_PILOTS + s->other_count; i++) {
    Pilot p;
    if (i < TOP_PILOTS) p = m->pilots[i];
    else if (i > TOP_PILOTS && s->others[i - TOP_PILOTS - 1].progress.score && !s->others[i - TOP_PILOTS - 1].progress.barred) {
      const PilotFile *f = &s->others[i - TOP_PILOTS - 1];
      p = (Pilot){ .score = f->progress.score, .rank = f->rank };
      snprintf(p.name, sizeof p.name, "%s", f->name);
    } else if (i == TOP_PILOTS && s->progress.score && !s->progress.barred) {
      p = (Pilot){ .score = s->progress.score, .rank = s->rank };
      snprintf(p.name, sizeof p.name, "%s", s->name);
    } else continue;
    int at = count++; // after every pilot with as many points
    while (at && table[at - 1].score < p.score) { table[at] = table[at - 1]; at--; }
    table[at] = p;
  }
  bold(k, m->words.top_title, 80, 18);
  for (int i = 0; i < count && i <= TOP_PILOTS; i++) {
    const Pilot *p = &table[i];
    const int y = 44 + 15 * i;
    const char *rank = p->rank >= 0 && p->rank < 5 ? m->words.ranks[p->rank] : "";
    char name[NAME_LENGTH + 1], score[16];
    snprintf(name, sizeof name, "%.14s", p->name);
    snprintf(score, sizeof score, "%06d", p->score);
    bold(k, rank, 64 - 8 * (int)strlen(rank), y);
    bold(k, name, 72, y);
    bold(k, score, 192, y);
    bold(k, p->fate >= 0 && p->fate < 5 ? m->words.fates[p->fate] : "", 248, y);
  }
}

static void pilot_log(Ink *k, const MenuState *s) {
  const Words *w = &k->menu->words;
  const Progress *p = &s->progress;
  screen_frame(k);
  thin(k, w->log[0], 126, 24, CONTROL_RED);
  const char *const labels[5] = { w->log[5], w->log[6], w->log[2], w->log[3], w->log[4] };
  char values[5][32];
  snprintf(values[0], 32, "%s", s->name);
  snprintf(values[1], 32, "%.31s", w->ranks[s->rank]);
  snprintf(values[2], 32, "%d", p->completed);
  snprintf(values[3], 32, "%d", p->kills);
  snprintf(values[4], 32, "%d", p->score);
  for (int i = 0; i < 5; i++) {
    thin(k, labels[i], 151 - thin_width(k, labels[i]), 42 + 9 * i, k->ink);
    thin(k, values[i], 164, 42 + 9 * i, k->ink);
  }
  thin(k, w->log[1], 136, 96, CONTROL_RED);
  for (int i = 0; i < p->award_count; i++) thin(k, w->medals[p->awards[i]], 108, 114 + 9 * i, k->ink); // 708D
  pilot(k, s);
}

// Words with line breaks from row y down; returns the row after them.
static int lines_at(Ink *k, const char *text, int x, int y, int step, int colour) {
  char line[80];
  while (*text) {
    const int n = (int)strcspn(text, "\n");
    snprintf(line, sizeof line, "%.*s", n, text);
    thin(k, line, x, y, colour);
    y += step;
    text += n + (text[n] == '\n');
  }
  return y;
}
static int lines(Ink *k, const char *text, int y) { return lines_at(k, text, 16, y, 9, k->ink); }

static void theatre_name(Ink *k, const MenuState *s, int x, int y) {
  char t[24];
  snprintf(t, sizeof t, "%s", k->menu->theatre_names[s->theatre]);
  for (char *c = t; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
  thin(k, t, x, y, CONTROL_RED);
}

// A base by its number; the first of each list stands a little further on.
static void base_name(Ink *k, int theatre, int base, int x, int y, int colour) {
  char key[16];
  snprintf(key, sizeof key, "%d:", base + 1);
  thin(k, key, x, y, colour);
  thin(k, k->menu->words.bases[theatre][base], x + thin_width(k, key) + 1 + (base ? 0 : 6), y, colour);
}

static void bases(Ink *k, const MenuState *s) { // 711E
  const Words *w = &k->menu->words;
  const int t = s->theatre, shown = s->base_shown;
  screen_frame(k);
  sprite(k, k->menu->maps[t], 16, 16, -1);
  thin(k, w->select_base, 152, 16, CONTROL_RED);
  theatre_name(k, s, 152, 23);
  for (int b = 0; b < k->menu->base_count[t]; b++) {
    base_name(k, t, b, 152, 37 + 7 * b, k->ink);
    spot(k, 152, 37 + 7 * b - 1, 150, 7, MK_DIGIT, b + 1);
  }
  const int colour = enemy_base(k->menu, t, shown) && (t || shown) ? CONTROL_RED : k->ink;
  base_name(k, t, shown, 152, 97, colour);
  lines_at(k, w->about_bases[t][shown], 152, 111, 7, colour);
  thin(k, w->selected, 16, 148, k->ink);
  block(k, 16, 155, k->ink);
  base_name(k, t, s->base_marked, 26, 155, k->ink);
  spot(k, 16, 146, 128, 16, MK_ENTER, 0);
  pilot(k, s);
}

static void war_update(Ink *k, const MenuState *s) { // 75B4
  const MenuData *m = k->menu;
  const Words *w = &m->words;
  const int t = s->theatre, day = war_day(m, s), front = war_front(s);
  char line[2 * MENU_TEXT];
  screen_frame(k);
  sprite(k, m->small_maps[t], 16, 16, -1);
  sprite(k, m->fronts[t][front], 16, 16, NO_FRONT);
  snprintf(line, sizeof line, "%s %d", w->war_title, day + 1);
  thin(k, line, 88, 16, CONTROL_RED);
  theatre_name(k, s, 88, 24);
  thin(k, w->dates[t][day], 88, 37, CONTROL_RED);
  if (day && w->battle_sectors[t][front][0]) {
    snprintf(line, sizeof line, "%s %s", w->battle, w->battle_sectors[t][front]);
    block(k, 88, 51, k->ink);
    thin(k, line, 98, 51, k->ink);
  }
  lines_at(k, w->news[t][war_news(m, s)], 16, 88, 8, k->ink);
  pilot(k, s);
}

static void debrief(Ink *k, const MenuState *s) {
  const Words *w = &k->menu->words;
  const FlightResult *r = &s->last;
  const Verdict *v = &s->verdict;
  screen_frame(k);
  thin(k, w->outcome_title, 16, 24, CONTROL_RED);
  int y = lines(k, w->outcomes[v->line], 33);
  if (v->killed) y = lines(k, w->killed, y);
  if (v->spared) y = lines(k, w->spared, y);
  if (v->warned) y = lines(k, w->warned, y);
  if (v->court) y = lines(k, w->court, y);
  if (v->closed) {
    lines(k, w->closed, y);
    sprite(k, k->menu->flag.sprite, k->menu->flag.x, k->menu->flag.y, -1);
  }
  thin(k, w->score, 16, 86, CONTROL_RED);
  if (r->extras) thin(k, "EXTRAS USED: NO SCORE", 16, 77, CONTROL_RED);
  if (r->id) { // the pilot's score and awards so far
    number(k, s->progress.score, 72, 86, k->ink);
    thin(k, w->awards, 16, 104, CONTROL_RED);
    thin(k, ":", 17 + thin_width(k, w->awards), 104, CONTROL_RED);
    for (int i = 0; i < s->progress.award_count; i++) thin(k, w->medals[s->progress.awards[i]], 16, 113 + 9 * i, k->ink);
  } else {
    number(k, r->extras ? 0 : campaign_flight_points(r->score) + 85 * r->kills, 72, 86, k->ink); // F4B4
    thin(k, w->kills, 22, 96, CONTROL_RED);
    number(k, r->kills, 72, 96, k->ink);
  }
  pilot(k, s);
}

void menu_draw(const MenuData *menu, const MenuState *s, uint8_t pixels[SCREEN_PIXELS], MenuFrame *out) {
  const Words *w = &menu->words;
  const MenuPicture *picture = picture_of(menu, s);
  if (picture) memcpy(pixels, picture->px, SCREEN_PIXELS);
  else memset(pixels, BLACK, SCREEN_PIXELS);
  out->palette = picture ? &picture->palette : s->screen == SCREEN_BASES || s->screen == SCREEN_WAR ? &menu->war_palettes[s->theatre] : s->screen == SCREEN_DEBRIEF && s->verdict.closed ? &menu->flag_palette : &menu->control;
  out->spot_count = 0;
  Ink k = { menu, pixels, out, s->screen == SCREEN_ENROL || s->screen == SCREEN_CONFIRM || s->screen == SCREEN_FILE_OK ? ENROL_GREEN : CONTROL_GREEN };
  char t[160];
  switch (s->screen) {
    case SCREEN_LOGO: case SCREEN_TITLE: case SCREEN_CREDITS: case SCREEN_PILOT: case SCREEN_MOUNTAIN: case SCREEN_COMMAND: anywhere(&k); break;
    case SCREEN_ENDING: case SCREEN_ENDING_HALF: case SCREEN_ENDING_TOLD:
      for (int i = 0; i < END_LINES; i++) {
        const EndLine *l = &menu->endings[s->ending][i];
        if (l->part < (int)s->screen - SCREEN_ENDING) thin(&k, l->text, l->x, l->y, BOLD);
      }
      anywhere(&k);
      break;
    case SCREEN_QUIT: { // DAF1
      screen_frame(&k);
      thin(&k, w->quit[0], 122, 96, k.ink);
      thin(&k, w->quit[1], 128, 108, k.ink);
      const int half = thin_width(&k, w->quit[1]) / 2;
      spot(&k, 126, 105, half, 11, MK_Y, 0);
      spot(&k, 128 + half, 105, half, 11, MK_N, 0);
      break;
    }
    case SCREEN_BRIEFING: // the base and its theatre, under the picture
      if (w->bases[s->theatre][s->base][0]) {
        snprintf(t, sizeof t, "%s, %s", w->bases[s->theatre][s->base], menu->theatre_names[s->theatre]);
        for (char *c = t; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
        thin(&k, t, s->theatre ? 8 : 2, 193, BOLD);
      }
      anywhere(&k);
      break;
    case SCREEN_ENROL: case SCREEN_CONFIRM: case SCREEN_FILE_OK:
      snprintf(t, sizeof t, "%s%s", s->name, s->screen == SCREEN_ENROL ? "_" : "");
      thin(&k, ":", 168, 128, k.ink);
      thin(&k, t, 172, 128, k.ink);
      block(&k, 84, 141 + 8 * s->rank, ENROL_RED);
      for (int i = 0; i < 5; i++) spot(&k, 91, 140 + 8 * i, 60, 8, MK_FUNCTION, i + 1);
      if (s->screen == SCREEN_CONFIRM) {
        thin(&k, w->enrol_ask, 176, 141, k.ink);
        thin(&k, w->yes_no, 176, 149, k.ink);
        spot(&k, 175, 139, 60, 9, MK_Y, 0);
        spot(&k, 175, 149, 60, 9, MK_N, 0);
      } else if (s->screen == SCREEN_FILE_OK) {
        thin(&k, w->file_ok[0], 175, 141, k.ink);
        thin(&k, w->file_ok[1], 175, 149, k.ink);
        anywhere(&k);
      } else spot(&k, 91, 126, 200, 10, MK_ENTER, 0);
      break;
    case SCREEN_MAIN:
      bold(&k, w->title, 120, 24);
      // Two players (item 8) is left out until the port has it.
      for (int i = 0; i < 7; i++) item(&k, w->main[i], 64, 56 + 14 * i, MK_DIGIT, i + 1);
      item(&k, w->main[8], 64, 56 + 14 * 7, MK_ESCAPE, 0);
      break;
    case SCREEN_THEATRE:
      bold(&k, w->theatre_title, 64, 24);
      for (int i = 0; i < 4; i++) item(&k, w->theatres[i], 64, 56 + 14 * i, MK_DIGIT, i + 1);
      break;
    case SCREEN_PLANE:
      for (int p = 0; p < 2; p++) for (int i = 0; i < 2; i++) sprite(&k, menu->planes[p][i].sprite, menu->planes[p][i].x, menu->planes[p][i].y, -1);
      bold(&k, w->plane_title, 96, 16);
      item(&k, w->planes[0], 80, 176, MK_DIGIT, 1);
      item(&k, w->planes[1], 200, 176, MK_DIGIT, 2);
      spot(&k, 8, 2, 144, 170, MK_DIGIT, 1);
      spot(&k, 192, 40, 120, 130, MK_DIGIT, 2);
      break;
    case SCREEN_ARM: armament(&k, s); break;
    case SCREEN_TOP: best_pilots(&k, s); anywhere(&k); break;
    case SCREEN_CONTROL: {
      screen_frame(&k);
      thin(&k, w->control, 112, 36, CONTROL_RED);
      for (int i = 0; i < (s->mission ? 6 : 5); i++) {
        char key[8];
        snprintf(key, sizeof key, "%d:", i + 1);
        if (i < 5) snprintf(t, sizeof t, "%s", w->control_items[i]);
        else snprintf(t, sizeof t, "%s %s", w->accept, menu->missions[s->mission].name);
        thin(&k, key, 88, 66 + 12 * i, k.ink);
        thin_item(&k, t, 106, 66 + 12 * i, i + 1);
      }
      pilot(&k, s);
      break;
    }
    case SCREEN_MISSIONS: {
      screen_frame(&k);
      snprintf(t, sizeof t, "%s", menu->theatre_names[s->theatre]);
      for (char *c = t; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
      thin(&k, t, 162 - (thin_width(&k, t) >> 1), 24, CONTROL_RED);
      thin(&k, w->choose_mission, 94, 36, CONTROL_RED);
      int ids[OFFERED_MAX];
      const int count = listed(menu, s, ids);
      for (int i = 0; i < count; i++) {
        snprintf(t, sizeof t, "%s %d:", w->mission, i + 1);
        const bool done = !s->unlocked && campaign_done(&s->progress, ids[i]);
        thin(&k, t, 88, 58 + 10 * i, done ? CONTROL_DONE : k.ink);
        if (done) thin(&k, menu->missions[ids[i]].name, 160, 58 + 10 * i, CONTROL_DONE);
        else thin_item(&k, menu->missions[ids[i]].name, 160, 58 + 10 * i, (i + 1) % 10);
      }
      if (!s->unlocked && campaign_may_go_on(&menu->campaign, s->theatre, &s->progress, s->rank)) {
        const int y = 58 + 10 * count;
        thin(&k, w->next_day, 88, y, k.ink);
        spot(&k, 88, y - 2, thin_width(&k, w->next_day), 9, MK_N, 0);
      }
      pilot(&k, s);
      break;
    }
    case SCREEN_BASES: bases(&k, s); break;
    case SCREEN_WAR: war_update(&k, s); anywhere(&k); break;
    case SCREEN_PROMOTED: // 8793
      screen_frame(&k);
      thin(&k, w->promoted[0], 78, 72, CONTROL_RED);
      thin(&k, w->promoted[1], 102, 84, CONTROL_RED);
      thin(&k, w->promoted[2], 118, 128, k.ink);
      thin(&k, w->promoted[3], 84, 120, k.ink);
      thin(&k, w->ranks[s->rank > 0 ? s->rank - 1 : 0], 192, 120, k.ink);
      thin(&k, w->ranks[s->rank], 192, 128, k.ink);
      pilot(&k, s);
      anywhere(&k);
      break;
    case SCREEN_ALERT: // E817
      screen_frame(&k);
      thin(&k, w->alert_title, 122, 36, CONTROL_RED);
      lines_at(&k, w->alert, 16, 66, 12, k.ink);
      pilot(&k, s);
      anywhere(&k);
      break;
    case SCREEN_LOG: pilot_log(&k, s); anywhere(&k); break;
    case SCREEN_DEBRIEF: debrief(&k, s); anywhere(&k); break;
  }
}

// ---- what is kept between visits ---------------------------------------------------------------
size_t menu_save(const MenuState *state, char *text, size_t room) {
  // A closed file is gone at once, while the outcome still shows it: leaving the game there saves nobody.
  MenuState after = *state;
  if (after.verdict.closed) strike_off(&after);
  // A name half typed is nobody's yet.
  if ((after.screen == SCREEN_ENROL || after.screen == SCREEN_CONFIRM) && after.filed[0]) { set_name(&after, after.filed); after.rank = after.filed_rank; }
  const MenuState *s = &after;
  size_t n = 0;
#define PUT(...) do { if (n < room) n += (size_t)snprintf(text + n, room - n, __VA_ARGS__); } while (0)
  PUT("openretal-menu 1\nname %s\nrank %d\ntheatre %d\nbase %d\nplane %d\nstations", s->name, s->rank, s->theatre, s->base, s->plane);
  for (int i = 0; i < STATIONS; i++) PUT(" %d %d", s->load.stations[i].weapon, s->load.stations[i].count);
  PUT("\n");
  for (int f = -1; f < s->other_count; f++) {
  const Progress *p = f < 0 ? &s->progress : &s->others[f].progress;
  if (f >= 0) PUT("pilot %s\nrank %d\n", s->others[f].name, s->others[f].rank);
  PUT("stage %d %d %d %d\nfront %d %d %d %d\nnews %d %d %d %d\ndone", p->stage[0], p->stage[1], p->stage[2], p->stage[3],
    campaign_front(p, 0), campaign_front(p, 1), campaign_front(p, 2), campaign_front(p, 3), p->news[0], p->news[1], p->news[2], p->news[3]);
  for (int i = 0; i < p->done_count; i++) PUT(" %d", p->done[i]);
  PUT("\nawards");
  for (int i = 0; i < p->award_count; i++) PUT(" %d", p->awards[i]);
  if (p->barred) PUT("\nbarred 1");
  PUT("\ncompleted %d\nkills %d\nscore %d\nservice %d\nluck %d\n", p->completed, p->kills, p->score, p->service, p->luck);
  }
#undef PUT
  return n < room ? n : room - 1;
}

// The whole numbers on a line, at most room of them.
static int numbers(const char *from, int *out, int room) {
  int n = 0;
  while (n < room) {
    char *end;
    const long v = strtol(from, &end, 10);
    if (end == from) break;
    out[n++] = v < -1 || v > 1000000000 ? 0 : (int)v;
    from = end;
  }
  return n;
}

void menu_restore(const MenuData *menu, MenuState *s, const char *text) {
  menu_initial(menu, s);
  // Whatever stands before "-menu 1": the first files had another name there.
  const size_t title = text ? strcspn(text, "\n") : 0;
  if (title < 7 || strncmp(text + title - 7, "-menu 1", 7)) return;
  Progress *p = &s->progress;
  int *rank = &s->rank, base = -1;
  for (const char *at = text + title + (text[title] == '\n'); *at; ) {
    const size_t len = strcspn(at, "\r\n");
    char line[700], key[16] = "";
    snprintf(line, sizeof line, "%.*s", (int)len, at);
    at += len;
    at += strspn(at, "\r\n");
    int used = 0, v[MISSIONS];
    if (sscanf(line, "%15s%n", key, &used) != 1) continue;
    const char *rest = line + used;
    if (!strcmp(key, "name") || !strcmp(key, "pilot")) { // pilot: what follows is of another on file
      char name[NAME_LENGTH + 1];
      int n = 0;
      for (const char *c = rest + (*rest == ' '); *c && n < NAME_LENGTH; c++)
        if ((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == ' ' || *c == '.' || *c == '\'') name[n++] = *c;
      name[n] = 0;
      if (key[0] == 'n') { set_name(s, name); continue; }
      if (s->other_count == PILOTS_MAX) break;
      PilotFile *f = &s->others[s->other_count++];
      *f = (PilotFile){ .progress = { .service = SERVICE_START, .luck = LUCK_START } };
      memcpy(f->name, name, (size_t)n + 1);
      p = &f->progress;
      rank = &f->rank;
      continue;
    }
    const int count = numbers(rest, v, MISSIONS);
    const int first = count ? v[0] : -1;
    if (!strcmp(key, "rank") && first >= 0 && first < 5) *rank = first;
    else if (!strcmp(key, "theatre") && first >= 0 && first < THEATRE_COUNT) s->theatre = first;
    else if (!strcmp(key, "plane") && first >= 0 && first < 2) s->plane = first;
    else if (!strcmp(key, "stations") && count == 2 * STATIONS) {
      Station list[STATIONS];
      for (int i = 0; i < STATIONS; i++) list[i] = (Station){ v[2 * i], v[2 * i + 1] };
      placed(&menu->arming, list, &s->load);
    } else if (!strcmp(key, "stage") && count == THEATRE_COUNT) memcpy(p->stage, v, sizeof p->stage);
    else if (!strcmp(key, "front") && count == THEATRE_COUNT) for (int i = 0; i < THEATRE_COUNT; i++) p->gain[i] = v[i] - FRONT_START;
    else if (!strcmp(key, "news") && count == THEATRE_COUNT) memcpy(p->news, v, sizeof p->news);
    else if (!strcmp(key, "base") && count) base = first;
    else if (!strcmp(key, "done")) { memcpy(p->done, v, (size_t)count * sizeof v[0]); p->done_count = count; }
    else if (!strcmp(key, "awards")) { p->award_count = count < AWARDS ? count : AWARDS; memcpy(p->awards, v, (size_t)p->award_count * sizeof v[0]); }
    else if (!strcmp(key, "completed") && count) p->completed = first;
    else if (!strcmp(key, "kills") && count) p->kills = first;
    else if (!strcmp(key, "score") && count) p->score = first;
    else if (!strcmp(key, "barred") && count) p->barred = first == 1;
    else if (!strcmp(key, "service") && count) p->service = first;
    else if (!strcmp(key, "luck") && count) p->luck = first;
  }
  campaign_check(&s->progress);
  s->base = base >= 0 && base < menu->base_count[s->theatre] && !enemy_base(menu, s->theatre, base) ? base : first_base(s->theatre);
  for (int i = 0; i < s->other_count; i++) {
    campaign_check(&s->others[i].progress);
    if (!s->others[i].name[0]) s->others[i--] = s->others[--s->other_count];
  }
}
