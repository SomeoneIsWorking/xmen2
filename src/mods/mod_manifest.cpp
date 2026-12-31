#include "mod_manifest.hpp"

#include "mod_layout.hpp"

#include <algorithm>
#include <map>
#include <string_view>

namespace x2::mods {
namespace {

constexpr std::string_view kFiles = "files/";
constexpr std::string_view kHeroes = "heroes.xmlb";
constexpr std::uint8_t kForm = 1u;
/* As for a mod's archive (mod_library.cpp). */
constexpr std::size_t kMostFiles = 20000u;
constexpr std::uint64_t kLargestFile = 256ULL * 1024 * 1024;
constexpr std::uint64_t kLargestMod = 2048ULL * 1024 * 1024;
constexpr std::uint64_t kLargestHeroes = 1024ULL * 1024;

/* The places are what laying out an archive would have made of them. */
bool a_mods_places(const Manifest &manifest) {
  std::vector<std::string> names;
  for (const ManifestFile &file : manifest) {
    if (file.place == kHeroes) {
      if (file.size > kLargestHeroes) {
        return false;
      }
    } else if (file.place.starts_with(kFiles)) {
      names.push_back(file.place.substr(kFiles.size()));
    } else {
      return false;
    }
  }
  const ModLayout layout = lay_out_mod(names);
  return layout.refused.empty() && layout.files.size() == names.size() &&
         std::ranges::all_of(layout.files, [](const PlacedFile &file) {
           return file.source == file.place;
         });
}

/* The length of the UTF-8 character `text` starts with; 0 when it is none. */
std::size_t character(std::string_view text) {
  const auto first = static_cast<unsigned char>(text.front());
  const std::size_t length = first < 0x80u                     ? 1u
                             : first >= 0xc2u && first < 0xe0u ? 2u
                             : first >= 0xe0u && first < 0xf0u ? 3u
                             : first >= 0xf0u && first < 0xf5u ? 4u
                                                               : 0u;
  if (length == 0u || text.size() < length) {
    return 0u;
  }
  for (std::size_t i = 1; i < length; ++i) {
    if ((static_cast<unsigned char>(text[i]) & 0xc0u) != 0x80u) {
      return 0u;
    }
  }
  /* Half a pair, or longer than it needs to be: Windows refuses those. */
  const auto second = length > 2u ? static_cast<unsigned char>(text[1]) : 0x80u;
  if ((first == 0xe0u && second < 0xa0u) ||
      (first == 0xedu && second > 0x9fu) ||
      (first == 0xf0u && second < 0x90u) ||
      (first == 0xf4u && second > 0x8fu)) {
    return 0u;
  }
  return length;
}

} // namespace

Digest digest_of(std::span<const std::uint8_t> bytes) {
  return lucent::content::sha256(std::as_bytes(bytes));
}

Bytes write_manifest(const Manifest &manifest) {
  Bytes out{kForm};
  put(out, static_cast<std::uint32_t>(manifest.size()));
  for (const ManifestFile &file : manifest) {
    put_text(out, file.place);
    put(out, file.size);
    put(out, std::span(file.digest));
  }
  return out;
}

std::optional<Manifest> read_manifest(std::span<const std::uint8_t> bytes) {
  ByteReader reader(bytes);
  const auto form = reader.number<std::uint8_t>();
  const auto count = reader.number<std::uint32_t>();
  if (!reader.good() || form != kForm || count == 0u || count > kMostFiles) {
    return std::nullopt;
  }
  Manifest manifest;
  std::uint64_t total = 0u;
  for (std::uint32_t i = 0; i < count; ++i) {
    ManifestFile file;
    file.place = reader.text();
    file.size = reader.number<std::uint64_t>();
    file.digest = reader.array<Digest>();
    if (!reader.good() || file.size > kLargestFile ||
        (!manifest.empty() && manifest.back().place >= file.place)) {
      return std::nullopt;
    }
    total += file.size;
    manifest.push_back(std::move(file));
  }
  if (!reader.finished() || total > kLargestMod || !a_mods_places(manifest)) {
    return std::nullopt;
  }
  return manifest;
}

Bytes write_set(const ModSet &set) {
  Bytes out{kForm};
  put(out, static_cast<std::uint8_t>(set.size()));
  for (const SharedMod &mod : set) {
    put_text(out, mod.name);
    put(out, std::span(mod.digest));
    put(out, mod.manifest_size);
    put(out, mod.size);
    out.push_back(mod.offered ? 1u : 0u);
  }
  return out;
}

std::optional<ModSet> read_set(std::span<const std::uint8_t> bytes) {
  ByteReader reader(bytes);
  const auto form = reader.number<std::uint8_t>();
  const auto count = reader.number<std::uint8_t>();
  if (!reader.good() || form != kForm || count > kMostSharedMods) {
    return std::nullopt;
  }
  ModSet set;
  for (unsigned i = 0; i < count; ++i) {
    SharedMod mod;
    mod.name = reader.text();
    mod.digest = reader.array<Digest>();
    mod.manifest_size = reader.number<std::uint32_t>();
    mod.size = reader.number<std::uint64_t>();
    mod.offered = reader.number<std::uint8_t>() == 1u;
    if (!reader.good() || mod.manifest_size > kLargestManifest ||
        mod.size > kLargestMod) {
      return std::nullopt;
    }
    mod.name = mod_folder_name(std::move(mod.name));
    set.push_back(std::move(mod));
  }
  return reader.finished() ? std::optional(std::move(set)) : std::nullopt;
}

Digest played_with(std::span<const Manifest> mods) {
  std::map<std::string, Digest> files;
  Bytes heroes;
  for (const Manifest &mod : mods) {
    for (const ManifestFile &file : mod) {
      if (file.place == kHeroes) {
        put(heroes, std::span(file.digest));
      } else {
        files[file.place] = file.digest;
      }
    }
  }
  Bytes all;
  put(all, static_cast<std::uint32_t>(files.size()));
  for (const auto &[place, digest] : files) {
    put_text(all, place);
    put(all, std::span(digest));
  }
  put(all, std::span<const std::uint8_t>(heroes));
  return digest_of(all);
}

std::string mod_folder_name(std::string name) {
  std::string out;
  for (std::string_view left = name; !left.empty();) {
    const std::size_t length = character(left);
    if (out.size() + std::max<std::size_t>(length, 1u) > kLongestModName) {
      break;
    }
    const char c = left.front();
    const bool plain =
        length > 1u ||
        (length == 1u && static_cast<unsigned char>(c) >= 0x20u && c != 0x7f &&
         std::string_view("<>:\"/\\|?*_").find(c) == std::string_view::npos);
    out += plain ? left.substr(0, length) : std::string_view(" ");
    left.remove_prefix(std::max<std::size_t>(length, 1u));
  }
  const std::size_t from = out.find_first_not_of(" .");
  const std::size_t to = out.find_last_not_of(" .");
  return from == std::string::npos ? "Mod" : out.substr(from, to - from + 1u);
}

} // namespace x2::mods
