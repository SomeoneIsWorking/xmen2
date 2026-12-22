#include "save_adoption.h"

namespace x2::save {

namespace fs = std::filesystem;

namespace {

bool holds_saves(const fs::path &folder) {
  std::error_code none;
  for (const fs::directory_entry &entry : fs::directory_iterator(folder, none))
    if (entry.path().extension() == ".save")
      return true;
  return false;
}

fs::path beside(const fs::path &folder, const char *suffix) {
  fs::path out = folder;
  out += suffix;
  return out;
}

void adopt(const fs::path &own, const fs::path &folder) {
  const fs::path copy = beside(folder, ".copying");
  const fs::path before = beside(folder, ".before");
  /* A start stopped between the two renames below. */
  if (!fs::exists(folder) && fs::exists(before))
    fs::rename(before, folder);
  fs::remove_all(copy);
  fs::create_directories(copy);
  for (const fs::directory_entry &entry : fs::directory_iterator(own))
    if (entry.is_regular_file())
      fs::copy_file(entry.path(), copy / entry.path().filename());
  if (fs::exists(folder)) {
    fs::copy(folder, copy,
             fs::copy_options::recursive |
                 fs::copy_options::overwrite_existing);
    fs::remove_all(before);
    fs::rename(folder, before);
  }
  fs::rename(copy, folder);
  fs::remove_all(before);
}

} // namespace

SaveAdoption save_adopt(const fs::path &own, const fs::path &folder,
                        std::string *why) {
  if (holds_saves(folder) || !holds_saves(own))
    return SaveAdoption::Kept;
  try {
    adopt(own, folder);
  } catch (const fs::filesystem_error &error) {
    *why = error.what();
    return SaveAdoption::Failed;
  }
  return SaveAdoption::Adopted;
}

} // namespace x2::save
