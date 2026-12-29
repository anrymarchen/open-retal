#include "util.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

jmp_buf *ort_handler = NULL;
char ort_message[512];

void *ort_alloc(size_t bytes) {
  void *p = calloc(1, bytes ? bytes : 1);
  if (!p) { fputs("openretal: out of memory\n", stderr); exit(1); }
  return p;
}

_Noreturn void ort_fail(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(ort_message, sizeof ort_message, format, args);
  va_end(args);
  if (!ort_handler) { fprintf(stderr, "openretal: %s\n", ort_message); exit(1); }
  longjmp(*ort_handler, 1);
}

void ort_need(size_t size, size_t at, size_t n, const char *what) {
  if (at > size || n > size - at) ort_fail("%s: %zu bytes at %zu is outside %zu bytes", what, n, at, size);
}

#ifdef _WIN32
static bool wide(const char *utf8, wchar_t *out, int count) { return MultiByteToWideChar(CP_UTF8, 0, utf8, -1, out, count) > 0; }

FILE *ort_fopen(const char *path, const char *mode) {
  wchar_t p[2048], m[8];
  return wide(path, p, 2048) && wide(mode, m, 8) ? _wfopen(p, m) : NULL;
}

bool ort_list(const char *dir, void (*each)(const char *, bool, void *), void *context) {
  char pattern[2048];
  wchar_t w[2048];
  snprintf(pattern, sizeof pattern, "%s/*", dir);
  if (!wide(pattern, w, 2048)) return false;
  WIN32_FIND_DATAW found;
  HANDLE h = FindFirstFileW(w, &found);
  if (h == INVALID_HANDLE_VALUE) return false;
  do {
    char name[1024];
    if (WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof name, NULL, NULL) <= 0) continue;
    if (strcmp(name, ".") && strcmp(name, "..")) each(name, (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, context);
  } while (FindNextFileW(h, &found));
  FindClose(h);
  return true;
}
#else
FILE *ort_fopen(const char *path, const char *mode) { return fopen(path, mode); }

bool ort_list(const char *dir, void (*each)(const char *, bool, void *), void *context) {
  DIR *d = opendir(dir);
  if (!d) return false;
  for (struct dirent *e; (e = readdir(d)) != NULL;) {
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    char path[2048];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    each(e->d_name, stat(path, &st) == 0 && S_ISDIR(st.st_mode), context);
  }
  closedir(d);
  return true;
}
#endif

bool ort_read_file(const char *path, size_t limit, Bytes *out) {
  FILE *f = ort_fopen(path, "rb");
  if (!f) return false;
  long size = -1;
  if (!fseek(f, 0, SEEK_END)) size = ftell(f);
  bool ok = size >= 0 && (size_t)size <= limit && !fseek(f, 0, SEEK_SET);
  if (ok) {
    out->size = (size_t)size;
    out->data = ort_alloc(out->size);
    ok = fread(out->data, 1, out->size, f) == out->size;
  }
  fclose(f);
  return ok;
}

static uint32_t ror(uint32_t v, int n) { return (v >> n) | (v << (32 - n)); }

void ort_sha256(const uint8_t *data, size_t size, char hex[65]) {
  static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
  uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
  const size_t blocks = (size + 9 + 63) / 64;
  for (size_t n = 0; n < blocks; n++) {
    uint8_t block[64] = { 0 };
    for (size_t i = 0; i < 64; i++) {
      const size_t at = n * 64 + i;
      if (at < size) block[i] = data[at];
      else if (at == size) block[i] = 0x80;
      if (n == blocks - 1 && i >= 56) block[i] = (uint8_t)(((uint64_t)size * 8) >> (8 * (63 - i)));
    }
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; i++) w[i] = ((uint32_t)block[4 * i] << 24) | ((uint32_t)block[4 * i + 1] << 16) | ((uint32_t)block[4 * i + 2] << 8) | block[4 * i + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10));
    memcpy(v, h, sizeof v);
    for (int i = 0; i < 64; i++) {
      const uint32_t a = v[0], e = v[4];
      const uint32_t t1 = v[7] + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + K[i] + w[i];
      const uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]));
      memmove(v + 1, v, 7 * sizeof v[0]);
      v[4] += t1;
      v[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
  }
  for (int i = 0; i < 8; i++) snprintf(hex + 8 * i, 9, "%08x", (unsigned)h[i]);
}
