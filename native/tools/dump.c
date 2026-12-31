// Writes what the C version reads from the player's files, one file a section, so that
// native/tools/dump.js can compare it with what the JavaScript reads.
//   openretal_dump <project folder> <output folder>
// The output holds game data: keep it in build/.
#include <string.h>

#include "files.h"
#include "load.h"

static FILE *out;
static const char *out_dir;
static int sections;

static void open_section(const char *name) {
  if (out) fclose(out);
  char path[1400];
  snprintf(path, sizeof path, "%s/%s.bin", out_dir, name);
  out = ort_fopen(path, "wb");
  if (!out) ort_fail("cannot write %s", path);
  sections++;
}
static void bytes(const void *p, size_t n) { fwrite(p, 1, n, out); }
static void i32(long v) { const uint32_t u = (uint32_t)v; const uint8_t b[4] = { (uint8_t)u, (uint8_t)(u >> 8), (uint8_t)(u >> 16), (uint8_t)(u >> 24) }; bytes(b, 4); }
static void f64(double v) { uint64_t u; memcpy(&u, &v, 8); for (int i = 0; i < 8; i++) { const uint8_t b = (uint8_t)(u >> (8 * i)); bytes(&b, 1); } }
static void str(const char *s) { i32((long)strlen(s)); bytes(s, strlen(s)); }
static void sprite(Sprite s) { i32(s.w); i32(s.h); bytes(s.px, (size_t)s.w * (size_t)s.h); }

static void raw_model(const Model *m) {
  i32(m->offset); i32(m->end); i32(m->entry); i32(m->nv);
  for (int i = 0; i < m->nv; i++) for (int k = 0; k < 3; k++) i32(m->verts[i][k]);
  i32(m->nf);
  for (int i = 0; i < m->nf; i++) {
    const Face *f = &m->faces[i];
    i32(f->c); i32(f->n); for (int k = 0; k < f->n; k++) i32(f->v[k]); i32(f->size);
  }
  i32(m->nops);
  for (int i = 0; i < m->nops; i++) {
    const Op *o = &m->ops[i];
    i32(o->at); i32(o->next); i32(o->also); i32(o->branch); for (int k = 0; k < 3; k++) i32(o->test[k]); i32(o->face);
  }
}

static void raw_library(const Library *lib) {
  i32(lib->count);
  for (int i = 0; i < lib->count; i++) {
    const RawObject *o = &lib->objects[i];
    for (int k = 0; k < 3; k++) i32(o->size[k]);
    i32(o->code); i32(o->points); i32(o->strength); i32(o->wreck);
    for (int k = 0; k < OBJECT_LEVELS; k++) {
      const RawLevel *l = &o->levels[k];
      i32(l->distance); i32(l->model != NULL);
      if (l->model) raw_model(l->model); else i32(l->dot);
    }
  }
}

static void object(const ClassicData *d, const Object *o) {
  i32(o->code); i32(o->points); i32(o->strength); i32(o->wreck); for (int k = 0; k < 3; k++) i32(o->size[k]);
  for (int k = 0; k < OBJECT_LEVELS; k++) {
    const Level *l = &o->levels[k];
    i32(l->distance); i32(l->model >= 0);
    if (l->model < 0) { i32(l->dot); continue; }
    const MeshModel *m = &d->models[l->model];
    i32(m->nv);
    for (int i = 0; i < m->nv; i++) for (int c = 0; c < 3; c++) f64(m->verts[i][c]);
    i32(m->nf);
    for (int i = 0; i < m->nf; i++) { i32(m->faces[i].c); i32(m->faces[i].n); for (int c = 0; c < m->faces[i].n; c++) i32(m->faces[i].v[c]); }
  }
}
static void objects(const ClassicData *d, const char *name, Objects o) {
  open_section(name);
  i32(o.count);
  for (int i = 0; i < o.count; i++) object(d, &o.items[i]);
}

static void group(Group g) {
  i32(g.count);
  for (int i = 0; i < g.count; i++) { i32(g.records[i].type); for (int k = 0; k < 3; k++) i32(g.records[i].pos[k]); }
}

static void list(const List *l) { i32((long)l->n); for (size_t i = 0; i < l->n; i++) f64(l->v[i]); }

// The mesh of a whole theatre: every object in its nearest form, then the clouds; every third one
// marked as a wreck to check that too.
static void theatre_mesh(const ClassicData *d, int t) {
  const Placement3 *place = &d->world.theatres[t];
  const int total = place->scenery.count + place->cloud_count;
  MeshRecord *records = ort_alloc((size_t)total * sizeof *records);
  int n = 0;
  for (int i = 0; i < total; i++) {
    const bool cloud = i >= place->scenery.count;
    const Object *o = cloud ? &d->cloud : &d->scenery.items[place->scenery.records[i].type];
    const int16_t *pos = cloud ? place->clouds[i - place->scenery.count] : place->scenery.records[i].pos;
    int model = -1;
    for (int k = 0; k < OBJECT_LEVELS; k++) if (o->levels[k].model >= 0) model = o->levels[k].model;
    if (model >= 0) records[n++] = (MeshRecord){ &d->models[model], { pos[0], pos[1], pos[2] }, i % 3 == 0, 0, false, 0 };
  }
  double colours[50][3] = { { 0 } };
  for (int i = 0; i < 50; i++) colours[i][0] = i * 255;
  Mesh mesh;
  mesh_build(&mesh, records, n, (const double (*)[3])colours);
  char name[32];
  snprintf(name, sizeof name, "mesh-%d", t);
  open_section(name);
  list(&mesh.ground); list(&mesh.ground_lines); list(&mesh.ground_points); list(&mesh.solid); list(&mesh.lines); list(&mesh.points); list(&mesh.shadows);
  i32(mesh.nruns);
  for (int i = 0; i < mesh.nruns; i++) { i32(mesh.runs[i].kind); i32(mesh.runs[i].first); i32(mesh.runs[i].count); }
  mesh_free(&mesh);
}

static void resources(const Game *game) {
  open_section("directory");
  for (int a = 0; a < 2; a++) {
    i32(game->archive[a].count);
    for (int i = 0; i < game->archive[a].count; i++) { const Entry *e = &game->archive[a].entries[i]; i32((long)e->offset); i32(e->type); i32(e->packed); }
  }
  for (int a = 0; a < 2; a++) for (int i = 0; i < game->archive[a].count; i++) {
    char name[32];
    snprintf(name, sizeof name, "res-%d-%02d", a, i);
    open_section(name);
    jmp_buf jump;
    if (ORT_TRY(jump)) { const Bytes b = retal_resource(game, a, i); bytes(b.data, b.size); }
    else bytes("unreadable", 10);
    ORT_END();
  }
}

int main(int argc, char **argv) {
  if (argc != 3) { fputs("openretal_dump <project folder> <output folder>\n", stderr); return 1; }
  out_dir = argv[2];
  static Game game;
  static ClassicData data;
  static Notes notes;
  char error[700];
  if (!files_open_game(argv[1], &game, &notes, error, sizeof error) || !load_classic_checked(&data, &game, error, sizeof error)) {
    fprintf(stderr, "%s\n", error);
    return 1;
  }
  resources(&game);

  open_section("palettes");
  for (int n = 1; n <= 16; n++) { const Palette p = retal_palette(game.img, n); bytes(p.rgb, sizeof p.rgb); }
  for (int t = 0; t < THEATRE_COUNT; t++) bytes(data.palettes[t].rgb, sizeof data.palettes[t].rgb);
  bytes(data.face_colours, sizeof data.face_colours);

  open_section("font");
  for (int c = 0; c < 128; c++) if (data.font.has[c]) { i32(c); bytes(data.font.rows[c], FONT_ROWS); }
  open_section("names");
  for (int i = 0; i < 10; i++) str(data.names.hud[i]);
  for (int i = 0; i < 10; i++) str(data.names.panel[i]);
  open_section("texts");
  const Texts *t = &data.text;
  const char *const words[] = { t->eject, t->infrared, t->radar, t->splash, t->closing, t->structure, t->outside,
    t->vector, t->for_zone, t->outcome, t->ejected, t->altitude, t->ejecting, t->crashed, t->score, t->kills };
  for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) str(words[i]);

  open_section("library-scenery"); raw_library(&data.world.scenery);
  open_section("library-units"); raw_library(&data.world.units);
  for (int i = 0; i < 2; i++) {
    const Library lib = world_parse_library(retal_resource(&game, 1, i ? 11 : 8), "library");
    open_section(i ? "library-wrecks" : "library-player"); raw_library(&lib);
  }
  open_section("cloud-model"); raw_model(data.world.cloud);
  open_section("theatres");
  for (int k = 0; k < THEATRE_COUNT; k++) {
    const Placement3 *p = &data.world.theatres[k];
    group(p->scenery);
    i32(p->cloud_count);
    for (int i = 0; i < p->cloud_count; i++) for (int c = 0; c < 3; c++) i32(p->clouds[i][c]);
    i32(p->mission_count);
    for (int i = 0; i < p->mission_count; i++) group(p->missions[i]);
    i32(p->end);
  }

  objects(&data, "objects-scenery", data.scenery);
  objects(&data, "objects-units", data.units);
  objects(&data, "objects-wrecks", data.wrecks);
  objects(&data, "objects-weapons", data.weapons);
  objects(&data, "objects-decoys", data.decoys);
  open_section("objects-single"); object(&data, &data.cloud); object(&data, &data.plane); object(&data, &data.aircraft);

  open_section("explosions");
  for (int s = 0; s < EXPLOSION_SIZES; s++) for (int f = 0; f < EXPLOSION_FRAMES; f++) sprite(data.explosions[s][f]);
  open_section("pictures");
  sprite(data.cockpit); sprite(data.screens); sprite(data.eject);
  for (int k = 0; k < THEATRE_COUNT; k++) { i32((long)data.map_bytes[k]); bytes(data.maps[k].px, data.map_bytes[k]); }
  sprite(data.corner_left); sprite(data.corner_right); sprite(data.hud_bar); sprite(data.canopy); sprite(data.pilot);

  for (int k = 0; k < THEATRE_COUNT; k++) theatre_mesh(&data, k);
  fclose(out);
  printf("%d sections written\n", sections);
  return 0;
}
