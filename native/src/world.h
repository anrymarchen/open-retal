// The game world (port of tools/trial/world.js): object libraries (RETAL.01 #8-#10) and theatre
// placement (#12-#15). Layouts found in the data; the game files are only read.
#ifndef ORT_WORLD_H
#define ORT_WORLD_H
#include "retal.h"

enum { OBJECT_LEVELS = 6, THEATRE_COUNT = 4 };
typedef struct { int distance, dot; Model *model; } RawLevel; // model: NULL for a dot level (dot is then used)
typedef struct {
  RawLevel levels[OBJECT_LEVELS];
  int size[3]; // half sizes of its box
  int code, points, strength;
  int wreck; // bit 15: replaced by the object with this code when destroyed
} RawObject;
typedef struct { RawObject *objects; int count; } Library;

typedef struct { uint16_t type; int16_t pos[3]; } Placed; // a mission adds types past 255
typedef struct { Placed *records; int count; } Group;
typedef struct {
  Group scenery;
  int16_t (*clouds)[3];
  int cloud_count;
  Group *missions;
  int mission_count;
  int end;
} Placement3;

typedef struct {
  Library scenery, units;
  const Model *cloud;
  Placement3 theatres[THEATRE_COUNT];
} World;

extern const char *const THEATRE_NAMES[THEATRE_COUNT];

RawObject world_parse_object(Bytes data, const char *what);
Library world_parse_library(Bytes data, const char *name);
Placement3 world_parse_placement(Bytes data);
void world_load(World *world, const Game *game);

#endif
