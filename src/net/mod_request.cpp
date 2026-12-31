#include "mod_request.hpp"

#include <algorithm>

namespace x2::net::mod_request {
namespace {

std::string megabytes(std::uint64_t bytes) {
  constexpr std::uint64_t kMega = 1024u * 1024u;
  return bytes < kMega ? "less than 1 MB"
                       : std::to_string((bytes + kMega / 2u) / kMega) + " MB";
}

std::string names_of(const mods::ModSet &missing) {
  constexpr std::size_t kNamed = 3u;
  std::string names;
  for (std::size_t i = 0; i < std::min(missing.size(), kNamed); ++i) {
    names += (i == 0u ? "" : ", ") + missing[i].name;
  }
  if (missing.size() > kNamed) {
    names += " and " + std::to_string(missing.size() - kNamed) + " more";
  }
  return names;
}

} // namespace

std::string question(const std::string &host, const mods::ModSet &missing) {
  std::uint64_t size = 0u;
  for (const mods::SharedMod &mod : missing) {
    size += mod.size;
  }
  return host + " plays with mods that are not here: " + names_of(missing) +
         " (" + megabytes(size) + "). Copy them from " + host +
         "? Files from another player are only safe from somebody trusted.";
}

std::vector<Wanted> lists(const mods::ModSet &missing, int answer) {
  std::vector<Wanted> wanted;
  if (answer == kYes) {
    for (const mods::SharedMod &mod : missing) {
      wanted.push_back({mod.digest, mod.manifest_size});
    }
  }
  return wanted;
}

std::optional<std::vector<Wanted>>
files(const mods::ModSet &missing, std::span<const mods::Manifest> manifests) {
  if (missing.size() != manifests.size()) {
    return std::nullopt;
  }
  std::vector<Wanted> wanted;
  for (std::size_t i = 0; i < missing.size(); ++i) {
    std::uint64_t size = 0u;
    for (const mods::ManifestFile &file : manifests[i]) {
      size += file.size;
      wanted.push_back({file.digest, file.size});
    }
    if (size != missing[i].size || wanted.size() > mods::kMostModFiles) {
      return std::nullopt;
    }
  }
  return wanted;
}

} // namespace x2::net::mod_request
