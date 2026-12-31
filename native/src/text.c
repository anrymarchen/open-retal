// A string's characters are 7 bit; a byte from 68h up stands for a phrase (pointer table at
// 5CE8h + 2 * byte); bit 7 marks the last character; a byte under 20h is a control code.
// Offsets are into the program image (the file without its 512 byte header) of the second DOS
// release; retal_at finds them in the others.
#include "text.h"

#include <string.h>

#include "retal.h"

enum { PHRASES = 0x5ce8, SLOTS = 0xb461 };

static unsigned byte(Bytes img, size_t at) { return at < img.size ? img.data[at] : 0; }
static unsigned word(Bytes img, size_t at) { return byte(img, at) | (byte(img, at + 1) << 8); }

static void append(Bytes img, size_t at, int depth, char *out, size_t room, size_t *length) {
  size_t p = at;
  while ((byte(img, p) & 0x7f) < 0x20 && p < at + 4) p++; // codes before the words
  for (const size_t end = p + 80; p < end; p++) {
    const unsigned c = byte(img, p) & 0x7f;
    if (c < 0x20) break;
    if (c >= 0x68 && depth < 4) append(img, word(img, retal_at(img, PHRASES) + 2 * c), depth + 1, out, room, length);
    else if (*length + 1 < room) out[(*length)++] = (char)c;
    if (byte(img, p) & 0x80) break;
  }
  out[*length] = 0;
}

void text_read(Bytes img, size_t at, char *out, size_t room) {
  size_t length = 0;
  out[0] = 0;
  append(img, at, 0, out, room, &length);
}

void text_read_lines(Bytes img, size_t at, char *out, size_t room) {
  size_t length = 0;
  out[0] = 0;
  for (const size_t end = at + 120; at < end; at++) {
    const unsigned c = byte(img, at) & 0x7f;
    if (c == 4 && length + 1 < room) out[length++] = '\n';
    else if (c >= 0x68) append(img, word(img, retal_at(img, PHRASES) + 2 * c), 1, out, room, &length);
    else if (c >= 0x20 && length + 1 < room) out[length++] = (char)c;
    if (byte(img, at) & 0x80) break;
  }
  out[length] = 0;
}

void text_read_part(Bytes img, size_t at, size_t end, char *out, size_t room) {
  size_t length = 0;
  out[0] = 0;
  for (; at < end; at++) {
    const unsigned c = byte(img, at) & 0x7f;
    if (c >= 0x68) append(img, word(img, retal_at(img, PHRASES) + 2 * c), 1, out, room, &length);
    else if (c >= 0x20 && length + 1 < room) out[length++] = (char)c;
  }
  out[length] = 0;
}

static void page(Bytes img, size_t at, int depth, char *out, size_t room, size_t *length) {
  for (const size_t end = at + 400; at < end; at++) {
    const unsigned c = byte(img, at) & 0x7f;
    if (c >= 0x68) { if (depth < 4) page(img, word(img, retal_at(img, PHRASES) + 2 * c), depth + 1, out, room, length); }
    else if ((c >= 0x20 || c == 4) && *length + 1 < room) out[(*length)++] = c == 4 ? '\n' : (char)c;
    if (byte(img, at) & 0x80) break;
  }
  out[*length] = 0;
}

void text_read_page(Bytes img, size_t at, char *out, size_t room) {
  size_t length = 0;
  page(img, at, 0, out, room, &length);
}

void text_load(Bytes img, Texts *t) {
  // Panel messages, by slot number. The first byte of most is their column.
  const struct { char *out; unsigned slot; } messages[] = {
    { t->eject, 0x08 }, { t->infrared, 0x0a }, { t->radar, 0x0c }, { t->splash, 0x0e }, { t->closing, 0x14 }, { t->done, 0x16 }, { t->diagnostics, 0x18 }, { t->no_landing, 0x22 }, { t->go_back, 0x24 }, { t->structure, 0x26 }, { t->outside, 0x28 } };
  const struct { char *out; unsigned at; } strings[] = {
    { t->vector, 0xabf9 }, { t->for_zone, 0xac01 }, { t->outcome, 0xf7c9 }, { t->ejected, 0xf804 }, { t->altitude, 0xaa10 },
    { t->ejecting, 0xaa1a }, { t->crashed, 0xf85d }, { t->score, 0xf904 }, { t->kills, 0xf4a7 },
    { t->quit, 0x9641 }, { t->end, 0x964f } };
  for (size_t i = 0; i < sizeof messages / sizeof messages[0]; i++) text_read(img, word(img, retal_at(img, SLOTS + messages[i].slot)), messages[i].out, sizeof t->eject);
  // March 1991 knows no end of a mission in the air: the next message has moved up into its place.
  if (!strcmp(t->no_landing, t->go_back)) t->no_landing[0] = 0;
  for (size_t i = 0; i < sizeof strings / sizeof strings[0]; i++) text_read(img, retal_at(img, strings[i].at), strings[i].out, sizeof t->vector);
}
