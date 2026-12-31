// The original's words, read from the player's X.EXE (port of src/classic/text.js): none of them
// are kept in this repository.
#ifndef ORT_TEXT_H
#define ORT_TEXT_H
#include "load.h"

// The string at an offset into the program image, at most room - 1 characters.
void text_read(Bytes img, size_t at, char *out, size_t room);
// The same with the game's line breaks (code 4) kept as '\n'; for words without position codes before them.
void text_read_lines(Bytes img, size_t at, char *out, size_t room);
// The words from `at` to `end`, with the program's short forms written out.
void text_read_part(Bytes img, size_t at, size_t end, char *out, size_t room);
// A page of words: every line break kept as '\n', those within the program's short forms too.
void text_read_page(Bytes img, size_t at, char *out, size_t room);
void text_load(Bytes img, Texts *out);

#endif
