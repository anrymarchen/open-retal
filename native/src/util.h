// Small things the library needs: memory, errors, files, hashes. No SDL.
#ifndef ORT_UTIL_H
#define ORT_UTIL_H
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// Memory for game data. It is loaded once and kept until the program ends, so nothing is freed.
void *ort_alloc(size_t bytes);

// Errors in reading the player's files. A loading function sets a jump point with ORT_TRY;
// anything below it may call ort_fail, which comes back there with the message.
extern jmp_buf *ort_handler;
extern char ort_message[512];
_Noreturn void ort_fail(const char *format, ...);
#define ORT_TRY(jump) (ort_handler = &(jump), setjmp(jump) == 0)
#define ORT_END() (ort_handler = NULL)

typedef struct { uint8_t *data; size_t size; } Bytes;

// Fails when [at, at+n) is not inside size bytes.
void ort_need(size_t size, size_t at, size_t n, const char *what);

// Paths are UTF-8 on every system.
FILE *ort_fopen(const char *path, const char *mode);
bool ort_read_file(const char *path, size_t limit, Bytes *out);
// Calls each(name, is_directory, context) for every entry of a folder; false if it cannot be read.
bool ort_list(const char *dir, void (*each)(const char *name, bool is_dir, void *context), void *context);

void ort_sha256(const uint8_t *data, size_t size, char hex[65]);

static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline int16_t rds16(const uint8_t *p) { return (int16_t)rd16(p); }
static inline uint32_t rd24(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16); }

#endif
