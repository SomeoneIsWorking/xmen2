#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif

#include "save_catalog.h"

#include "platform_posix.h"
#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define lstat stat
#endif
#include <unistd.h>

static char test_dir[] = "scratch/save-catalog-test-XXXXXX";
static int checks;

#define CHECK(c)                                                               \
  do {                                                                         \
    assert(c);                                                                 \
    checks++;                                                                  \
  } while (0)

static void path_for(char *path, size_t capacity, const char *leaf) {
  int length = snprintf(path, capacity, "%s/%s", test_dir, leaf);
  CHECK(length > 0 && (size_t)length < capacity);
}

static void clear_test_dir(void) {
  struct dirent *entry;
  struct stat st;
  char path[256];
  DIR *dir = opendir(test_dir);

  if (!dir)
    return;
  while ((entry = readdir(dir)) != NULL) {
    if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
      continue;
    path_for(path, sizeof path, entry->d_name);
    CHECK(lstat(path, &st) == 0);
    if (S_ISDIR(st.st_mode))
      CHECK(rmdir(path) == 0);
    else
      CHECK(unlink(path) == 0);
  }
  CHECK(closedir(dir) == 0);
}

static void cleanup(void) {
  if (!test_dir[0])
    return;
  clear_test_dir();
  CHECK(rmdir(test_dir) == 0);
  test_dir[0] = '\0';
}

static void write_file(const char *leaf, const char *contents) {
  char path[256];
  FILE *file;

  path_for(path, sizeof path, leaf);
  file = fopen(path, "wb");
  CHECK(file != NULL);
  CHECK(fputs(contents, file) >= 0);
  CHECK(fclose(file) == 0);
}

static void set_mtime(const char *leaf, int64_t seconds, long nanoseconds) {
  struct timespec times[2];
  char path[256];

  path_for(path, sizeof path, leaf);
#if defined(_WIN32)
  (void)times;
  /* 100 ns ticks since 1601, NTFS's resolution. */
  const uint64_t ticks =
      (uint64_t)(seconds + INT64_C(11644473600)) * UINT64_C(10000000) +
      (uint64_t)nanoseconds / 100u;
  FILETIME when;
  when.dwLowDateTime = (DWORD)ticks;
  when.dwHighDateTime = (DWORD)(ticks >> 32);
  HANDLE file = CreateFileA(path, FILE_WRITE_ATTRIBUTES, 0, NULL, OPEN_EXISTING,
                            FILE_ATTRIBUTE_NORMAL, NULL);
  CHECK(file != INVALID_HANDLE_VALUE);
  CHECK(SetFileTime(file, NULL, &when, &when));
  CHECK(CloseHandle(file));
#else
  times[0].tv_sec = (time_t)seconds;
  times[0].tv_nsec = nanoseconds;
  times[1] = times[0];
  CHECK(utimensat(AT_FDCWD, path, times, 0) == 0);
#endif
}

static x2::save::SaveCandidate latest(void) {
  x2::save::SaveCandidate candidate;
  CHECK(x2::save::save_catalog_latest(test_dir, &candidate) == 1);
  return candidate;
}

static void test_exact_regular_leaves(void) {
  x2::save::SaveCandidate candidate;
  char path[256];

  write_file("saveslot0.save.new", "partial");
  write_file("saveslot10.save", "out of range");
  write_file("saveslotx.save", "malformed");
  write_file("Saveslot0.save", "wrong case");
  write_file("autosave0.save.new", "partial autosave");
  write_file("autosave5.save", "out of range");
  write_file("autosave.save", "unnumbered");
  write_file("other.save", "unrelated");
  path_for(path, sizeof path, "saveslot1.save");
  CHECK(mkdir(path, 0700) == 0);
#if !defined(_WIN32)
  path_for(path, sizeof path, "saveslot2.save");
  CHECK(symlink("other.save", path) == 0);
#endif

  CHECK(x2::save::save_catalog_latest(test_dir, &candidate) == 0);
  clear_test_dir();
}

static void test_sparse_slots_and_nanoseconds(void) {
  x2::save::SaveCandidate candidate;

  write_file("saveslot0.save", "slot zero");
  write_file("saveslot4.save", "slot four");
  write_file("saveslot9.save", "slot nine");
  write_file("autosave3.save", "autosave");
  set_mtime("saveslot0.save", 10, 900);
  set_mtime("saveslot4.save", 20, 100);
  set_mtime("saveslot9.save", 20, 200);
  set_mtime("autosave3.save", 19, 999999900);

  candidate = latest();
  CHECK(!strcmp(candidate.leaf, "saveslot9.save"));
  CHECK(candidate.mtime_ns == INT64_C(20000000200));
  clear_test_dir();
}

static void test_equal_time_tie_is_by_leaf(void) {
  x2::save::SaveCandidate candidate;

  write_file("autosave3.save", "auto");
  write_file("saveslot2.save", "two");
  write_file("saveslot9.save", "nine");
  set_mtime("autosave3.save", 30, 700);
  set_mtime("saveslot2.save", 30, 700);
  set_mtime("saveslot9.save", 30, 700);

  candidate = latest();
  CHECK(!strcmp(candidate.leaf, "saveslot9.save"));
  clear_test_dir();
}

static void test_newest_corrupt_file_is_opaque(void) {
  x2::save::SaveCandidate candidate;

  write_file("saveslot3.save", "plausible old save");
  write_file("autosave3.save", "not a valid game save");
  set_mtime("saveslot3.save", 40, 0);
  set_mtime("autosave3.save", 41, 0);

  candidate = latest();
  CHECK(!strcmp(candidate.leaf, "autosave3.save"));
  clear_test_dir();
}

static void test_autosave_slots_rotate(void) {
  x2::save::SaveCandidate present[x2::save::kAutosaveSlots];
  char next[x2::save::kSaveLeafCapacity];

  CHECK(x2::save::save_catalog_autosaves(test_dir, present) == 0);
  CHECK(x2::save::save_catalog_next_autosave(test_dir, next));
  CHECK(!strcmp(next, "autosave0.save"));
  write_file("autosave0.save", "a");
  write_file("autosave2.save", "c");
  write_file("saveslot0.save", "manual");
  set_mtime("autosave0.save", 50, 0);
  set_mtime("autosave2.save", 51, 0);
  CHECK(x2::save::save_catalog_autosaves(test_dir, present) == 2);
  CHECK(!strcmp(present[0].leaf, "autosave2.save"));
  CHECK(!strcmp(present[1].leaf, "autosave0.save"));
  CHECK(x2::save::save_catalog_next_autosave(test_dir, next));
  CHECK(!strcmp(next, "autosave1.save"));
  write_file("autosave1.save", "b");
  write_file("autosave3.save", "d");
  write_file("autosave4.save", "e");
  set_mtime("autosave1.save", 49, 0);
  set_mtime("autosave3.save", 53, 0);
  set_mtime("autosave4.save", 54, 0);
  CHECK(x2::save::save_catalog_autosaves(test_dir, present) == 5);
  CHECK(!strcmp(present[0].leaf, "autosave4.save"));
  CHECK(!strcmp(present[4].leaf, "autosave1.save"));
  CHECK(x2::save::save_catalog_next_autosave(test_dir, next));
  CHECK(!strcmp(next, "autosave1.save"));
  clear_test_dir();
}

int main(void) {
  x2::save::SaveCandidate candidate;
  char missing[256];

  if (mkdir("scratch", 0700) != 0 && errno != EEXIST)
    return 2;
  if (!mkdtemp(test_dir))
    return 2;
  atexit(cleanup);

  CHECK(x2::save::save_catalog_latest(NULL, &candidate) == -1);
  CHECK(x2::save::save_catalog_latest(test_dir, NULL) == -1);
  snprintf(missing, sizeof missing, "%s/first-run", test_dir);
  CHECK(x2::save::save_catalog_latest(missing, &candidate) == 0);
  write_file("not-a-directory", "opaque");
  path_for(missing, sizeof missing, "not-a-directory");
  CHECK(x2::save::save_catalog_latest(missing, &candidate) == -1);
  clear_test_dir();
  test_exact_regular_leaves();
  test_sparse_slots_and_nanoseconds();
  test_autosave_slots_rotate();
  test_equal_time_tie_is_by_leaf();
  test_newest_corrupt_file_is_opaque();

  cleanup();
  printf("save_catalog: %d checks passed\n", checks);
  return 0;
}
