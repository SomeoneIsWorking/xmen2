/* A launcher's empty save folder starts from the player's own saves: whole or
   not at all, never over a save, and never touching the originals. */
#include "save_adoption.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

namespace fs = std::filesystem;
using x2::save::save_adopt;
using x2::save::SaveAdoption;

namespace {

using Files = std::map<std::string, std::string>;
int g_failed;

void check(bool ok, const char *what) {
  if (!ok) {
    ++g_failed;
    std::printf("FAIL: %s\n", what);
  }
}

void write(const fs::path &folder, const Files &files) {
  fs::create_directories(folder);
  for (const auto &[name, text] : files)
    std::ofstream(folder / name, std::ios::binary) << text;
}

Files read(const fs::path &folder) {
  Files out;
  for (const fs::directory_entry &entry :
       fs::recursive_directory_iterator(folder)) {
    if (!entry.is_regular_file())
      continue;
    std::ifstream file(entry.path(), std::ios::binary);
    out[entry.path().lexically_relative(folder).generic_string()] = {
        std::istreambuf_iterator<char>(file), {}};
  }
  return out;
}

} // namespace

int main(int argc, char **argv) {
  const fs::path root =
      fs::path(argc > 1 ? argv[1] : ".") / "save-adoption-test";
  fs::remove_all(root);
  const fs::path own = root / "own" / "Save";
  const fs::path there = root / "launcher" / "Activision" / "Save";
  const Files mine = {{"autosave0.save", "level nine"},
                      {"saveslot0.save", "level ten"},
                      {"settings.dat", "volumes"}};
  std::string why;

  check(save_adopt(own, there, &why) == SaveAdoption::Kept &&
            !fs::exists(there),
        "a player with no saves gets no folder");
  write(own, mine);
  check(save_adopt(own, there, &why) == SaveAdoption::Adopted &&
            read(there) == mine,
        "an absent folder gets every save");
  check(read(own) == mine, "the originals are as they were");
  check(read(root / "launcher").size() == mine.size(),
        "nothing is left beside the folder");

  write(there, {{"autosave0.save", "level eleven"}});
  const Files played = read(there);
  check(save_adopt(own, there, &why) == SaveAdoption::Kept &&
            read(there) == played,
        "a folder with a save is never written to");

  /* Started once before this existed: settings, and no save. */
  fs::remove_all(there);
  write(there, {{"settings.dat", "quiet"}});
  check(save_adopt(own, there, &why) == SaveAdoption::Adopted &&
            read(there) == Files{{"autosave0.save", "level nine"},
                                 {"saveslot0.save", "level ten"},
                                 {"settings.dat", "quiet"}},
        "a file already there wins over the player's own");

  /* Stopped while copying, and between putting the old folder aside and the
     new one in place. */
  fs::remove_all(there);
  write(there.parent_path() / "Save.copying", {{"autosave0.save", "level"}});
  write(there.parent_path() / "Save.before", {{"settings.dat", "quiet"}});
  check(save_adopt(own, there, &why) == SaveAdoption::Adopted &&
            read(there).at("autosave0.save") == "level nine" &&
            read(there).at("settings.dat") == "quiet" &&
            read(root / "launcher").size() == mine.size(),
        "a stopped copy is made again from the start");

  /* A folder that cannot be made. */
  const fs::path blocked = root / "file" / "Save";
  std::ofstream(root / "file") << "not a folder";
  why.clear();
  check(save_adopt(own, blocked, &why) == SaveAdoption::Failed && !why.empty(),
        "a copy that cannot be made says why");
  check(save_adopt(own, own, &why) == SaveAdoption::Kept && read(own) == mine,
        "the player's own folder is not copied onto itself");
  fs::remove_all(root);
  std::printf("save_adoption: %s\n", g_failed ? "FAILED" : "passed");
  return g_failed ? 1 : 0;
}
