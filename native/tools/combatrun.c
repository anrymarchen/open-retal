// Runs the C fight on frames given by native/tools/combat.js, so that it can be compared with the
// JavaScript. The argument is the folder with the game's files. Standard input: a line with the
// area, the mission group, whether stores are counted and the nine stores; then one line a step
// (replay.h). Writes what the
// picture and the cockpit take after every step.
#include "replay.h"

static double tidy(double v) { return v < 0 && v > -0.0000005 ? 0 : v; }

static void dump(const CombatState *s, const CombatView *v, const FlightState *f) {
  static const char *const SIGHTS[] = { "gun", "air", "cross" };
  printf("c %d %d %d %d %d %d %d %d %d %d\n", v->clock, v->weapon, v->score, v->kills, v->damage, v->broken, v->fire_lamps,
    v->crashed, v->threat, v->hud_dead);
  char target[64] = "-";
  if (v->target.set) snprintf(target, sizeof target, "%d %d %d", v->target.x, v->target.y, v->target.z);
  printf("h %s %s %s %d %d %d %d %d %d %d\n", SIGHTS[v->sight], v->count, target, v->ready, v->near, v->cannon, v->chaff, v->flare,
    v->range, v->arm);
  printf("m %s\n", v->message ? v->message : "");
  for (int i = 0; i < ROUND_SLOTS; i++) {
    const Round *r = &s->rounds[i];
    if (r->set && r->moved) printf("R %d %d %d\n", r->x, r->y, r->z);
  }
  for (int i = 0; i < s->missile_count; i++) {
    const Missile *m = &s->missiles[i];
    printf("M %d %d %d %d %d %d %d\n", m->m.x, m->m.y, m->m.z, m->m.heading, m->m.pitch, m->weapon, m->target);
  }
  for (int i = 0; i < s->incoming_count; i++) {
    const Mover *m = &s->incoming[i].m;
    printf("I %d %d %d %d %d\n", m->x, m->y, m->z, m->heading, m->pitch);
  }
  for (int i = 0; i < s->aircraft_count; i++) {
    const Aircraft *a = &s->aircraft[i];
    if (!a->gone) printf("A %d %d %d %d %d %d %d\n", a->m.x, a->m.y, a->m.z, a->m.heading, a->m.pitch, a->m.bank, a->hp);
  }
  for (int i = 0; i < s->decoy_count; i++) printf("D %d %d %d %d\n", s->decoys[i].x, s->decoys[i].y, s->decoys[i].z, s->decoys[i].flare);
  for (int i = 0; i < BLAST_SLOTS; i++) {
    const Blast *e = &s->explosions[i];
    if (e->set) printf("E %d %d %d %d %d\n", e->x, e->y, e->z, e->kind, e->expiry);
  }
  for (int i = 0; i < MAX_OBJECTS; i++) {
    const Changed *c = &s->scenery[i];
    if (!c->set) continue;
    char y[16] = "-";
    if (c->has_y) snprintf(y, sizeof y, "%d", c->y);
    printf("S %d %d %d %d %s\n", i, c->shape, c->removed, c->hp, y);
  }
  for (int i = 0; i < MAX_OBJECTS; i++) {
    const Moved *m = &s->moved[i];
    if (m->set) printf("V %d %.6f %.6f %d\n", i, tidy(m->v.x), tidy(m->v.z), m->shape);
  }
  printf("G %d\n", v->contact_count);
  int air = 0;
  for (int i = 0; i < s->aircraft_count; i++) air += !s->aircraft[i].gone;
  for (int i = air; i < v->contact_count; i++) printf("g %d %d %d\n", v->contacts[i].x, v->contacts[i].y, v->contacts[i].z);
  printf("F %d %d %d %d %d %d %d %d %d %d %d\n", f->x, f->z, f->alt, f->speed, f->heading, f->pitch, f->bank, f->fuel, f->engine,
    f->ending, (int)f->reason);
}

int main(int argc, char **argv) {
  static Game game;
  static Notes notes;
  static ClassicData data;
  static Replay r;
  char error[700];
  if (argc < 2) return 1;
  if (!files_open_game(argv[1], &game, &notes, error, sizeof error) || !load_classic_checked(&data, &game, error, sizeof error)) {
    fprintf(stderr, "%s\n", error);
    return 1;
  }
  if (!replay_open(&r, &game, &data, stdin)) return 1;
  while (replay_step(&r)) dump(&r.state, &r.view, &r.flight);
  const bool all = feof(stdin);
  replay_close(&r);
  return all ? 0 : 1;
}
