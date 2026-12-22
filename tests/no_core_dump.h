/* For the child of a test that dies on purpose. */
#ifndef X2_TESTS_NO_CORE_DUMP_H
#define X2_TESTS_NO_CORE_DUMP_H

#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

/* One byte, not zero: when Linux pipes dumps to a crash handler it starts the
   handler even at zero, and skips it at exactly one. */
static inline void no_core_dump(void) {
#if defined(__unix__) || defined(__APPLE__)
  const struct rlimit one_byte = {1, 1};
  (void)setrlimit(RLIMIT_CORE, &one_byte);
#endif
}

#endif
