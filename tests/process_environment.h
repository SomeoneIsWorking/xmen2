#pragma once

#include <stdlib.h>

/* Sets, or with NULL removes, a variable of the test's own process, for code
   under test that reads its configuration from there. */
inline void process_environment_set(const char *name, const char *value) {
#if defined(_WIN32)
  _putenv_s(name, value ? value : "");
#else
  if (value)
    setenv(name, value, 1);
  else
    unsetenv(name);
#endif
}
