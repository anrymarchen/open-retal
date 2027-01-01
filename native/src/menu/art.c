// The menu's pictures, fonts, words, missions and arming rules, all read from the player's files
// (port of src/menu/load.js). Offsets are into the second DOS release's program image; retal_at finds them in the others.
#include <string.h>

#include "../text.h"
#include "menu.h"

static uint8_t byte_at(Bytes img, size_t at) { ort_need(img.size, at, 1, "menu data"); return img.data[at]; }
static int word_at(Bytes img, size_t at) { ort_need(img.size, at, 2, "menu data"); return rd16(img.data + at); }

// Some strings are led by position bytes that happen to be printable: the text starts at the
// first of these, else at `skip`.
typedef enum { LEAD_NONE, LEAD_DIGIT_ESC, LEAD_DIGIT, LEAD_CAPITAL, LEAD_SECOND, LEAD_BRACKET, LEAD_LOG, LEAD_AWARDS } Lead;

static void word(Bytes img, size_t at, Lead lead, char *out) {
  char text[MENU_TEXT + 16];
  text_read(img, at, text, sizeof text);
  const char *from = NULL;
  static const char *const LOG_WORDS[] = { "PILOT", "AWARDS", "MISSIONS", "MIGS", "SCORE" };
  for (const char *p = text; *p && !from; p++) {
    const bool digit = p[0] >= '0' && p[0] <= '9' && p[1] == ':' && p[2] == ' ';
    switch (lead) {
      case LEAD_DIGIT_ESC: if (digit || !strncmp(p, "ESC: ", 5)) from = p; break;
      case LEAD_DIGIT: if (digit) from = p; break;
      case LEAD_CAPITAL: if (*p >= 'A' && *p <= 'Z') from = p; break;
      case LEAD_SECOND: if (p != text) from = p; break;
      case LEAD_BRACKET: if (*p == '(') from = p; break;
      case LEAD_LOG: for (int i = 0; i < 5 && !from; i++) if (!strncmp(p, LOG_WORDS[i], strlen(LOG_WORDS[i]))) from = p; break;
      case LEAD_AWARDS: if (!strncmp(p, "AWARDS", 6)) from = p; break;
      case LEAD_NONE: break;
    }
  }
  size_t n;
  if (lead == LEAD_AWARDS && from) n = 6;
  else { if (!from) from = text; n = strlen(from); }
  while (n && from[n - 1] == ' ') n--;
  while (n && *from == ' ') { from++; n--; }
  if (n >= MENU_TEXT) n = MENU_TEXT - 1;
  memcpy(out, from, n);
  out[n] = 0;
}

static void words(Bytes img, Words *w) {
#define ONE(field, at, lead) word(img, retal_at(img, at), lead, w->field)
#define MANY(field, lead, ...) do { static const uint16_t at_[] = { __VA_ARGS__ }; \
  for (size_t i = 0; i < sizeof at_ / sizeof at_[0]; i++) word(img, retal_at(img, at_[i]), lead, w->field[i]); } while (0)
  ONE(title, 0xd7c6, LEAD_NONE);
  MANY(main, LEAD_DIGIT_ESC, 0xd7d3, 0xd7ed, 0xd7fd, 0xd805, 0xd810, 0xd827, 0xd835, 0xd842, 0xd852);
  ONE(theatre_title, 0xdd2c, LEAD_NONE);
  MANY(theatres, LEAD_DIGIT, 0xdd45, 0xdd5a, 0xdd66, 0xdd7e);
  ONE(plane_title, 0xe236, LEAD_CAPITAL);
  MANY(planes, LEAD_NONE, 0xe24c, 0xe253);
  MANY(weapons, LEAD_CAPITAL, 0xe0ce, 0xe0d4, 0xe0da, 0xe0e0, 0xe0e6, 0xe0ec, 0xe0f2, 0xe0f5, 0xe0fa, 0xe0ff);
  MANY(arm_help, LEAD_NONE, 0xe096, 0xe0a1, 0xe0b4);
  ONE(top_title, 0xd892, LEAD_NONE);
  MANY(ranks, LEAD_NONE, 0xd8f0, 0xd8f6, 0xd8fb, 0xd900, 0xd906);
  MANY(fates, LEAD_NONE, 0xd90b, 0xd911, 0xd914, 0xd91a, 0xd921);
  ONE(control, 0xe709, LEAD_NONE);
  MANY(control_items, LEAD_NONE, 0xe71f, 0xe72b, 0xe741, 0xe750, 0xe764);
  ONE(accept, 0xe783, LEAD_NONE);
  ONE(choose_mission, 0x8881, LEAD_NONE);
  // 87A4: one string with places in it: two lines, then the new rank and the one before.
  const size_t promoted = retal_at(img, 0x87a9);
  static const uint8_t PROMOTED[4][2] = { { 0, 22 }, { 25, 41 }, { 47, 56 }, { 59, 73 } };
  for (int i = 0; i < 4; i++) text_read_part(img, promoted + PROMOTED[i][0], promoted + PROMOTED[i][1], w->promoted[i], sizeof w->promoted[i]);
  const size_t alert = retal_at(img, 0xe822); // E81A: the title, its places, then the page
  text_read_part(img, alert, alert + 10, w->alert_title, sizeof w->alert_title);
  text_read_page(img, alert + 18, w->alert, sizeof w->alert);
  ONE(mission, 0x8957, LEAD_NONE);
  ONE(enrol_ask, 0xe3ef, LEAD_SECOND);
  ONE(yes_no, 0xe3fd, LEAD_BRACKET);
  MANY(file_ok, LEAD_NONE, 0xe46e, 0xe480);
  ONE(select_base, 0x713e, LEAD_NONE);
  ONE(selected, 0x712b, LEAD_NONE);
  ONE(next_day, 0x8ccb, LEAD_NONE);
  ONE(war_title, 0x75c1, LEAD_NONE);
  ONE(battle, 0x7658, LEAD_NONE);
  ONE(group, 0xe5fe, LEAD_NONE);
  MANY(log, LEAD_LOG, 0x6fe0, 0x6fef, 0x6ffb, 0x700b, 0x701b, 0x7027, 0x7034);
  ONE(outcome_title, 0xf7c5, LEAD_NONE);
  ONE(score, 0xf900, LEAD_NONE);
  ONE(kills, 0xf4a7, LEAD_NONE);
  ONE(awards, 0x6fef, LEAD_AWARDS);
  ONE(quit[0], 0xda99, LEAD_CAPITAL);
  ONE(quit[1], 0xdaaa, LEAD_NONE);
  MANY(medals, LEAD_NONE, 0x70c0, 0x70cc, 0x70d9, 0x70f3, 0x70fe, 0x710c);
  // F7EF: for each line, how far its words lie from the next byte.
  const size_t table = retal_at(img, 0xf7ef);
  // The words start right behind the table, with line 1; March 1991 has a line less, for a mission ended in the air.
  const size_t count = 2u + byte_at(img, table + 1);
  for (size_t i = 0; i < OUTCOME_LINES; i++) {
    const size_t from = table + (i < count ? i : 5);
    text_read_lines(img, from + 1 + byte_at(img, from), w->outcomes[i], sizeof w->outcomes[i]);
  }
  text_read_lines(img, retal_at(img, 0xf5be), w->killed, sizeof w->killed);
  text_read_lines(img, retal_at(img, 0xf5d7), w->spared, sizeof w->spared);
  text_read_lines(img, retal_at(img, 0xf602), w->warned, sizeof w->warned);
  text_read_lines(img, retal_at(img, 0xf646), w->court, sizeof w->court);
  text_read_lines(img, retal_at(img, 0xf65d), w->closed, sizeof w->closed);
#undef ONE
#undef MANY
}

static Sprite sprite(Bytes data, size_t at, int w, int h) { return (Sprite){ w, h, retal_decode_planar(data, w, h, at) }; }

static size_t after(Bytes img, size_t at) { while (!(byte_at(img, at++) & 0x80)) { } return at; }

// Lettering's kind of picture in two colours: `one` where only the second bit is set, `both` where both are.
static Sprite front_line(Bytes data, size_t at, int one, int both) {
  enum { SIDE = SMALL_MAP_SIDE };
  uint8_t *px = ort_alloc(SIDE * SIDE);
  ort_need(data.size, at, SIDE * SIDE / 4, "front line");
  for (int i = 0; i < SIDE * SIDE; i++) {
    const uint8_t *from = data.data + at + (size_t)(i / 8) * 2;
    const int bit = 128 >> (i & 7);
    px[i] = (uint8_t)((from[1] & bit) ? ((from[0] & bit) ? both : one) : (from[0] & bit) ? 0 : NO_FRONT);
  }
  return (Sprite){ SIDE, SIDE, px };
}

// The bases (711E, 7477) and the war's days, reports and front lines (75B4 to 76F0).
static void war(const Game *game, MenuData *m) {
  const Bytes img = game->img;
  Words *w = &m->words;
  const size_t counts = retal_at(img, 0x748d), about = retal_at(img, 0x71e5), dates = retal_at(img, 0x78df), news = retal_at(img, 0x78e5);
  for (int t = 0; t < THEATRE_COUNT; t++) {
    m->base_count[t] = byte_at(img, counts + (size_t)t);
    if (m->base_count[t] > BASES) ort_fail("the list of bases is not as expected");
    size_t name = counts + 4 + (size_t)t, words_ = (size_t)word_at(img, about + 2 * (size_t)t);
    name += 1 + byte_at(img, name); // 747D: counted from the byte after
    for (int b = 0; b < m->base_count[t]; b++, name = after(img, name), words_ = after(img, words_)) {
      word(img, name + 2, LEAD_NONE, w->bases[t][b]); // behind its number
      text_read_page(img, words_, w->about_bases[t][b], sizeof w->about_bases[t][b]);
    }
    const Bytes map = retal_resource(game, 1, t);
    m->maps[t] = sprite(map, 0, MAP_SIDE, MAP_SIDE);
    if (!t) continue;
    m->small_maps[t] = sprite(map, 0x4880, SMALL_MAP_SIDE, SMALL_MAP_SIDE);
    const int days = m->campaign.theatres[t].stage_count;
    if (days > WAR_DAYS) ort_fail("the days of the war are not as expected");
    size_t date = (size_t)word_at(img, dates + 2 * (size_t)t), report = (size_t)word_at(img, news + 2 * (size_t)t);
    for (int i = 0; i < days; i++, date = after(img, date)) word(img, date, LEAD_NONE, w->dates[t][i]);
    for (int i = 0; i < (t == 1 ? days : WAR_NEWS); i++, report = after(img, report)) text_read_page(img, report, w->news[t][i], sizeof w->news[t][i]);
    for (int f = 0; f < FRONTS; f++) {
      if (t == 1) { // 7696: one picture for two fronts, counted from 4C80h
        int pair = (f >= 7 ? f - 1 : f) / 2;
        if (pair > 5) pair = 5; // front 14: a week's war never gets there, and there is no picture
        m->fronts[t][f] = front_line(map, 0x4c80 + 0x400 * (size_t)pair, 1, 13);
        continue;
      }
      m->fronts[t][f] = front_line(map, 0x5080 + 0x400 * (size_t)f, 13, 15);
      const size_t place = retal_at(img, t == 2 ? 0x76f1 : 0x774b) + 6 * (size_t)f;
      for (int i = 0; i < 2; i++) m->battles[t][f][i] = s16(word_at(img, place + 2 * (size_t)i));
      text_read(img, place + 4, w->battle_sectors[t][f], sizeof w->battle_sectors[t][f]);
    }
  }
}

// The table of best pilots: each a name ending in its last letter plus 128, a 24 bit score, fate, rank.
static void top_guns(Bytes img, Pilot pilots[TOP_PILOTS]) {
  size_t p = retal_at(img, 0xec18);
  for (int i = 0; i < TOP_PILOTS; i++) {
    char name[34];
    int n = 0;
    while (p < img.size && n < 32) { name[n++] = (char)(img.data[p] & 127); if (img.data[p++] & 128) break; }
    while (n && name[n - 1] == ' ') n--;
    name[n] = 0;
    const char *from = name;
    while (*from == ' ') from++;
    ort_need(img.size, p, 5, "best pilots");
    snprintf(pilots[i].name, sizeof pilots[i].name, "%s", from);
    pilots[i].score = (int)rd24(img.data + p);
    pilots[i].fate = img.data[p + 3];
    pilots[i].rank = img.data[p + 4];
    p += 5;
  }
}

// Which store station takes which weapon: the most of each (10 rows of 7), the stations in the
// order they are filled (one list a weapon, its end marked by bit 7), and the weights in pounds.
static void arming(Bytes img, Arming *a) {
  bool good = true;
  const size_t most = retal_at(img, 0xe10b), weights = retal_at(img, 0xdf50), order = retal_at(img, 0xe1ac);
  for (int w = 0; w < MENU_STORES; w++) {
    for (int s = 0; s < STATIONS; s++) good &= (a->max[w][s] = byte_at(img, most + 7 * (size_t)w + (size_t)s)) <= 3;
    a->weights[w] = word_at(img, weights + 2 * (size_t)w);
  }
  int count = 0;
  for (size_t p = order; count < MENU_STORES && p < order + 80; count++) {
    while (p < order + 80) {
      const int b = byte_at(img, p++);
      good &= (b & 127) <= 6;
      a->order[count][a->order_len[count]++] = b & 127;
      if (b & 128) break;
    }
  }
  if (!good || count != MENU_STORES) ort_fail("arming tables not as expected");
}

// The missions of each theatre: the war stages' ranges of numbers, and each mission's name, level
// and goals (docs/missions.md). Theatres in the order Arizona, Pacific, Middle East, Europe.
static void campaign(Bytes img, Campaign *c, MissionText *missions) {
  int last = 0;
  const size_t stages = retal_at(img, 0x9501), names = retal_at(img, 0x8cde), levels = retal_at(img, 0x8f6d), goals = retal_at(img, 0x9d97);
  for (int t = 0; t < THEATRE_COUNT; t++) {
    Theatre_ *th = &c->theatres[t];
    bool done = false;
    for (size_t at = stages + (size_t)t + 1 + byte_at(img, stages + (size_t)t); !done && th->stage_count < STAGES; at += 2) {
      const int from = byte_at(img, at), need = byte_at(img, at + 1), to = byte_at(img, at + 2);
      if (to <= from || to > MISSIONS) ort_fail("mission stages not as expected");
      th->stages[th->stage_count++] = (Stage){ from, to, need };
      done = need == 128;
    }
    if (th->stages[th->stage_count - 1].to > last) last = th->stages[th->stage_count - 1].to;
  }
  for (int r = 0; r < 5; r++) c->rank_factor[r] = byte_at(img, retal_at(img, 0xf7ea) + (size_t)r);
  for (int t = 0; t < THEATRE_COUNT; t++) c->enemy_bases[t] = byte_at(img, retal_at(img, 0x7489) + (size_t)t);
  size_t p = names;
  for (int id = 1; id < last; id++) {
    MissionText *m = &missions[id];
    word(img, p, LEAD_NONE, m->name);
    c->missions[id].exists = true;
    c->missions[id].level = byte_at(img, levels + (size_t)id) & 127;
    size_t g = (size_t)word_at(img, goals + 2 * (size_t)id);
    while (m->goal_count < GOALS_MAX && byte_at(img, g) != 0xff) {
      const int op = byte_at(img, g);
      Goal *goal = &m->goals[m->goal_count++];
      if (op == 0xfe) { *goal = (Goal){ .kind = GOAL_ALL, .code = word_at(img, g + 1) }; g += 3; }
      else if (op >= 0x80) { *goal = (Goal){ .kind = GOAL_AT, .code = word_at(img, g + 1), .x = word_at(img, g + 3), .z = word_at(img, g + 5) }; g += 7; }
      else { *goal = (Goal){ .kind = GOAL_COUNT, .count = op, .code = word_at(img, g + 1) }; g += 3; }
    }
    c->missions[id].value = byte_at(img, g + 1);
    while (p < levels && !(byte_at(img, p++) & 128));
  }
}

// The weapons the original's arming screen opens with: its RETAL.LOG starts with a copy of the
// arming block as last accepted there (E151: nine counts; +0Ah: per weapon, how many at each of
// the seven stations; +50h: the weight in pounds). false without a log, or when these disagree.
static bool first_stations(Bytes log, const int weights[MENU_STORES], Station out[STATIONS]) {
  if (!log.data || log.size < 0x59) return false;
  int pounds = 0;
  for (int w = 0; w < 9; w++) pounds += log.data[w] * weights[w];
  if (pounds != rd16(log.data + 0x50)) return false;
  for (int w = 0; w < 9; w++) {
    int sum = 0;
    for (int s = 0; s < STATIONS; s++) sum += log.data[0x0a + 7 * w + s];
    if (sum != log.data[w]) return false;
  }
  for (int s = 0; s < STATIONS; s++) {
    out[s] = (Station){ -1, 0 };
    for (int w = 0; w < 9; w++) if (log.data[0x0a + 7 * w + s] > 0) { out[s] = (Station){ w, log.data[0x0a + 7 * w + s] }; break; }
  }
  return true;
}

// The bar under the weight is kept like the fonts, a pair of bits a pixel: the first alone is the
// black edge, the second is grey, lighter with both. 3 stands for clear.
static Sprite two_plane(Bytes data, size_t at, int cells, int rows) {
  const int w = cells * 8;
  uint8_t *px = ort_alloc((size_t)w * (size_t)rows);
  ort_need(data.size, at, (size_t)cells * 2 * (size_t)rows, "load bar");
  for (int i = 0; i < w * rows; i++) {
    const int x = i % w;
    const uint8_t *from = data.data + at + (size_t)(i / w * cells * 2 + (x >> 3) * 2);
    const int bit = 128 >> (x & 7);
    px[i] = (uint8_t)((from[1] & bit) ? ((from[0] & bit) ? 8 : 4) : (from[0] & bit) ? 0 : 3);
  }
  return (Sprite){ w, rows, px };
}

// Lettering with an edge (689D): of each pair of bytes, a pixel in both is white, in one of them black.
static void lettering(uint8_t *px, Bytes data, size_t at, int x, int y, int cells, int rows) {
  ort_need(data.size, at, (size_t)(cells * rows) * 2, "credits");
  for (int i = 0; i < cells * 8 * rows; i++) {
    const int col = i % (cells * 8), row = i / (cells * 8), bit = 128 >> (col & 7);
    const uint8_t *from = data.data + at + (size_t)(row * cells + (col >> 3)) * 2;
    const bool first = from[0] & bit, second = from[1] & bit;
    if (first || second) px[(y + row) * SCREEN_W + x + col] = first && second ? 15 : 0;
  }
}

// 944B: two texts for each way a war ends, defeat first; 08 y x (in pairs of pixels) starts a line.
static void endings(Bytes img, MenuData *m) {
  size_t at = retal_at(img, 0x944b);
  for (int f = FINALES - 1; f >= 0; f--) {
    int line = -1;
    for (int part = 0; part < 2; part++) {
      for (bool more = true; more;) {
        if (byte_at(img, at) != 8 || ++line == END_LINES) ort_fail("the words of the war's end");
        EndLine *l = &m->endings[f][line];
        l->part = part;
        l->y = byte_at(img, at + 1);
        l->x = 2 * byte_at(img, at + 2);
        const size_t from = at += 3;
        while (byte_at(img, at) != 8 && !(byte_at(img, at) & 0x80)) at++;
        more = byte_at(img, at) == 8;
        if (!more) at++;
        text_read_part(img, from, at, l->text, sizeof l->text);
      }
    }
  }
}

void menu_load(MenuData *m, const Game *game, Bytes log) {
  memset(m, 0, sizeof *m);
  static const int WHERE[PICT_LOGO][3] = { // archive, resource, palette; the last four are the bases
    { 0, 1, 3 }, { 0, 4, 4 }, { 0, 5, 7 }, { 0, 6, 5 }, { 0, 7, 6 }, { 1, 4, 9 }, { 1, 5, 10 }, { 1, 6, 11 }, { 1, 7, 12 } };
  for (int i = 0; i < PICT_LOGO; i++)
    m->pictures[i] = (MenuPicture){ retal_decode_planar(retal_resource(game, WHERE[i][0], WHERE[i][1]), SCREEN_W, SCREEN_H, 0),
      retal_palette(game->img, WHERE[i][2]) };
  // The opening (B3, 14B): the logo on black, then the pilot with the credits over it.
  uint8_t *black = ort_alloc(SCREEN_PIXELS), *credits = ort_alloc(SCREEN_PIXELS);
  memset(black, 0, SCREEN_PIXELS);
  draw_blit(black, sprite(retal_resource(game, 0, 0), 0, 240, 76), 40, 70, -1, 0, 76);
  m->pictures[PICT_LOGO] = (MenuPicture){ black, retal_palette(game->img, 2) };
  const Bytes letters = retal_resource(game, 0, 3);
  m->pictures[PICT_PILOT] = (MenuPicture){ retal_decode_planar(retal_resource(game, 0, 2), SCREEN_W, SCREEN_H, 0), retal_palette(game->img, 13) };
  memcpy(credits, m->pictures[PICT_PILOT].px, SCREEN_PIXELS);
  lettering(credits, letters, 0, 56, 41, 26, 60);
  lettering(credits, letters, 0xc30, 8, 136, 38, 21);
  lettering(credits, letters, 0x126c, 40, 167, 30, 22);
  m->pictures[PICT_CREDITS] = (MenuPicture){ credits, m->pictures[PICT_PILOT].palette };
  // The ends of a war (93E0): a picture of 136 rows on black, defeat first.
  for (int f = 0; f < FINALES; f++) {
    uint8_t *px = ort_alloc(SCREEN_PIXELS);
    memset(px, 0, SCREEN_PIXELS);
    memcpy(px + 32 * SCREEN_W, retal_decode_planar(retal_resource(game, 1, 18 - f), SCREEN_W, 136, 0), 136 * SCREEN_W);
    m->pictures[PICT_ENDING + f] = (MenuPicture){ px, retal_palette(game->img, 16 - f) };
  }
  endings(game->img, m);
  m->control = retal_palette(game->img, 8);

  const Bytes sheet = retal_resource(game, 0, 8), f22 = retal_resource(game, 0, 10), extra = retal_resource(game, 0, 11),
    icons = retal_resource(game, 0, 13), font = retal_resource(game, 0, 12);
  m->planes[0][0] = (Placed2){ 8, 2, sprite(f22, 0, 80, 193) };
  m->planes[0][1] = (Placed2){ 88, 38, sprite(f22, 7720, 64, 95) };
  m->planes[1][0] = (Placed2){ 192, 45, sprite(extra, 1472, 104, 100) };
  m->planes[1][1] = (Placed2){ 256, 145, sprite(extra, 6672, 56, 50) };
  for (int w = 0; w < MENU_STORES; w++) m->icons[w] = sprite(icons, 11424 + 232 * (size_t)w, 16, 29);
  // Resources lie one behind the other in memory, and the load bar runs on into the next.
  uint8_t *after = ort_alloc(extra.size + font.size);
  memcpy(after, extra.data, extra.size);
  memcpy(after + extra.size, font.data, font.size);
  m->load_bar = two_plane((Bytes){ after, extra.size + font.size }, 9876, 7, 11);
  m->flag = (Placed2){ 256, 77, sprite(sheet, 0xbab0, 48, 94) };
  // Two colours of its own (F93B): their numbers at 6FCB, then four bytes each, the last not a colour.
  m->flag_palette = m->control;
  const size_t own = retal_at(game->img, 0x6fcb);
  for (size_t i = 0; i < 2; i++) for (size_t k = 0; k < 3; k++) m->flag_palette.rgb[byte_at(game->img, own + i) & 15][k] = byte_at(game->img, own + 2 + 4 * i + k);
  m->frame[0] = (Placed2){ 0, 0, sprite(sheet, 44160, 320, 8) };
  m->frame[1] = (Placed2){ 0, 192, sprite(sheet, 45440, 320, 8) };
  m->frame[2] = (Placed2){ 0, 8, sprite(extra, 0, 8, 184) };
  m->frame[3] = (Placed2){ 312, 8, sprite(extra, 736, 8, 184) };

  // Pixel rows of both fonts, a pair of bytes a row: thin 5 rows from '!', bold 10 rows from ' '.
  for (int c = 0x21; c <= 0x5f; c++) {
    const size_t from = (size_t)(c + 91) * 10;
    ort_need(font.size, from, 10, "thin font");
    memcpy(m->thin[c], font.data + from, 10);
    m->has_thin[c] = true;
  }
  for (int c = 0x20; c <= 0x5f; c++) {
    const size_t from = (size_t)(1910 + (c - 35) * 20);
    ort_need(font.size, from, 20, "bold font");
    memcpy(m->bold[c], font.data + from, 20);
    m->has_bold[c] = true;
  }

  words(game->img, &m->words);
  top_guns(game->img, m->pilots);
  campaign(game->img, &m->campaign, m->missions);
  war(game, m);
  // The maps' ground has four colours of its own in each theatre, put into the menus' palette (E7B2).
  const size_t slots = retal_at(game->img, 0x6f87), ground = retal_at(game->img, 0x6f8b);
  for (size_t t = 0; t < THEATRE_COUNT; t++) {
    m->war_palettes[t] = m->control;
    for (size_t i = 0; i < 4; i++) for (size_t k = 0; k < 3; k++)
      m->war_palettes[t].rgb[byte_at(game->img, slots + i) & 15][k] = byte_at(game->img, ground + 16 * t + 4 * i + k);
  }
  char pilot[MENU_TEXT];
  word(game->img, retal_at(game->img, 0xeaac), LEAD_NONE, pilot);
  snprintf(m->default_pilot, sizeof m->default_pilot, "%.16s", pilot);
  for (int i = 0; i < THEATRE_COUNT; i++) snprintf(m->theatre_names[i], sizeof m->theatre_names[i], "%s", THEATRE_NAMES[i]);
  arming(game->img, &m->arming);
  m->has_first_stations = first_stations(log, m->arming.weights, m->first_stations);
}
