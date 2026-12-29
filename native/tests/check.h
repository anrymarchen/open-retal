#ifndef ORT_CHECK_H
#define ORT_CHECK_H
#include <stdio.h>

static int failures = 0;
#define CHECK_INT(got, want) do { const long long g_ = (got), w_ = (want); if (g_ != w_) { \
  printf("%s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #got, g_, w_); failures++; } } while (0)

#endif
