#include "world.h"

#include <string.h>

enum { HEADER = 36 };
const char *const THEATRE_NAMES[THEATRE_COUNT] = { "Arizona", "Pacific", "Middle East", "Europe" };

// Object header: 2 levels of (distance word, dot colour byte), 4 levels of
// (distance word, offset word counted from that distance word) leading to a
// model or to FF + dot colour; 3 size words; code, points, strength, wreck.
// Distances fall from level to level, so the last level is the nearest one.
RawObject world_parse_object(Bytes data, const char *what) {
  RawObject o = { 0 };
  const uint8_t *d = data.data;
  ort_need(data.size, 0, HEADER, what);
  for (int i = 0; i < 2; i++) o.levels[i] = (RawLevel){ rd16(d + 3 * i), d[3 * i + 2], NULL };
  for (int i = 0; i < 4; i++) {
    const int p = 6 + 4 * i;
    const size_t at = (size_t)p + rd16(d + p + 2);
    if (at < HEADER) ort_fail("%s: level of detail points into the header", what);
    ort_need(data.size, at, 2, what);
    const int distance = rd16(d + p);
    o.levels[2 + i] = d[at] == 0xff ? (RawLevel){ distance, d[at + 1], NULL } : (RawLevel){ distance, 0, retal_parse_model(data, at, true) };
  }
  for (int i = 0; i < 3; i++) o.size[i] = rd16(d + 22 + 2 * i);
  o.code = rd16(d + 28);
  o.points = rds16(d + 30);
  o.strength = rds16(d + 32);
  o.wreck = rd16(d + 34);
  return o;
}

// A library: (length word, object) ... zero word.
Library world_parse_library(Bytes data, const char *name) {
  Library lib = { 0 };
  size_t p = 0;
  for (;;) {
    ort_need(data.size, p, 2, name);
    const size_t length = rd16(data.data + p);
    if (!length) break;
    ort_need(data.size, p + 2, length, name);
    p += 2 + length;
    lib.count++;
  }
  lib.objects = ort_alloc((size_t)lib.count * sizeof *lib.objects);
  p = 0;
  for (int i = 0; i < lib.count; i++) {
    const size_t length = rd16(data.data + p);
    lib.objects[i] = world_parse_object((Bytes){ data.data + p + 2, length }, name);
    p += 2 + length;
  }
  return lib;
}

static Group read_group(Bytes data, size_t *p) {
  Group g = { 0 };
  size_t at = *p;
  for (;;) {
    ort_need(data.size, at, 1, "placement group");
    if (data.data[at] == 0xff) break;
    ort_need(data.size, at, 7, "placement record");
    at += 7;
    g.count++;
  }
  g.records = ort_alloc((size_t)g.count * sizeof *g.records);
  for (int i = 0; i < g.count; i++) {
    const uint8_t *r = data.data + *p + 7 * (size_t)i;
    g.records[i] = (Placed){ r[0], { rds16(r + 1), rds16(r + 3), rds16(r + 5) } };
  }
  *p = at + 1;
  return g;
}

// The game moves scenery and mission objects half a map when it loads them, but
// not clouds. Take that half map off here, so that all positions share one frame.
static int16_t half_map(int16_t v) { return (int16_t)(v < 0 ? v + 32768 : v - 32768); }

// Scenery records up to FF; count byte and cloud points; mission groups up to
// the end. A single byte may be left over.
Placement3 world_parse_placement(Bytes data) {
  Placement3 out = { 0 };
  size_t p = 0;
  out.scenery = read_group(data, &p);
  ort_need(data.size, p, 1, "cloud count");
  const int count = data.data[p++];
  ort_need(data.size, p, 6 * (size_t)count, "cloud points");
  out.cloud_count = count;
  out.clouds = ort_alloc((size_t)count * sizeof *out.clouds);
  for (int i = 0; i < count; i++) {
    const uint8_t *c = data.data + p + 6 * (size_t)i;
    out.clouds[i][0] = half_map(rds16(c));
    out.clouds[i][1] = rds16(c + 2);
    out.clouds[i][2] = half_map(rds16(c + 4));
  }
  p += 6 * (size_t)count;
  Group *groups = ort_alloc((data.size + 1) * sizeof *groups);
  while (data.size > p + 1) groups[out.mission_count++] = read_group(data, &p);
  out.missions = groups;
  out.end = (int)p;
  return out;
}

static void check_types(Group g, const Library *lib, const char *what) {
  for (int i = 0; i < g.count; i++) if (g.records[i].type >= lib->count) ort_fail("%s: type %d is not in a library of %d objects", what, g.records[i].type, lib->count);
}

void world_load(World *world, const Game *game) {
  const Library player = world_parse_library(retal_resource(game, 1, 8), "RETAL.01 #8");
  world->scenery = world_parse_library(retal_resource(game, 1, 9), "RETAL.01 #9");
  world->units = world_parse_library(retal_resource(game, 1, 10), "RETAL.01 #10");
  const Model *cloud = NULL;
  if (player.count > 4) for (int i = 0; i < OBJECT_LEVELS; i++) if (player.objects[4].levels[i].model) cloud = player.objects[4].levels[i].model;
  if (!cloud) ort_fail("no cloud model (object 4 of #8)");
  world->cloud = cloud;
  for (int t = 0; t < THEATRE_COUNT; t++) {
    Placement3 *place = &world->theatres[t];
    *place = world_parse_placement(retal_resource(game, 1, 12 + t));
    check_types(place->scenery, &world->scenery, THEATRE_NAMES[t]);
    for (int i = 0; i < place->mission_count; i++) check_types(place->missions[i], &world->units, THEATRE_NAMES[t]);
  }
}
