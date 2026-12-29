#ifndef X2_SEVEN_ZIP_HPP
#define X2_SEVEN_ZIP_HPP

#include <filesystem>
#include <string>
#include <vector>

namespace x2::mods {

/* Unpacks a 7z archive into `destination`, a fresh folder, and lists its files
   relative to it. False with `error` when it is damaged, asks for a password,
   is too large, or names a file outside the folder; what was unpacked so far
   is then the caller's to remove. */
bool unpack_seven_zip(const std::filesystem::path &archive,
                      const std::filesystem::path &destination,
                      std::vector<std::string> &files, std::string &error);

} // namespace x2::mods

#endif
