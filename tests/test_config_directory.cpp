#define _POSIX_C_SOURCE 200809L

#include "config_directory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
#if defined(_WIN32)
  _putenv("APPDATA=C:\\x2-config-test");
#elif defined(__APPLE__)
  setenv("HOME", "/x2-home-test", 1);
#else
  setenv("XDG_CONFIG_HOME", "/x2-config-test", 1);
#endif
  const char *path = x2::config::config_directory();
  if (!path || !path[0]) {
    fprintf(stderr, "config directory was not resolved: %s\n",
            path ? path : "(null)");
    return 1;
  }
#if defined(_WIN32)
  if (strcmp(path, "C:\\x2-config-test\\xmen2") != 0) {
#elif defined(__APPLE__)
  if (strcmp(path, "/x2-home-test/Library/Application Support/xmen2") != 0) {
#else
  if (strcmp(path, "/x2-config-test/xmen2") != 0) {
#endif
    fprintf(stderr, "unexpected config directory: %s\n", path);
    return 1;
  }
#if defined(_WIN32)
  const char *folder = "C:\\x2-launcher-test";
  const char *under = "C:\\x2-launcher-test\\xmen2";
#else
  const char *folder = "/x2-launcher-test";
  const char *under = "/x2-launcher-test/xmen2";
#endif
  if (x2::config::config_directory_use("relative/folder") ||
      x2::config::config_directory_use("") ||
      !x2::config::config_directory_use(folder)) {
    fprintf(stderr, "a launcher's folder must be an absolute path\n");
    return 1;
  }
  path = x2::config::config_directory();
  if (!path || strcmp(path, under) != 0) {
    fprintf(stderr, "the launcher's folder was not used: %s\n",
            path ? path : "(null)");
    return 1;
  }
  printf("config_directory: %s\n", path);
  return 0;
}
