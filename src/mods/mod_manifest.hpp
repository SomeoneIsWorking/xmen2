#ifndef X2_MOD_MANIFEST_HPP
#define X2_MOD_MANIFEST_HPP

#include "byte_text.hpp"

#include <lucent/content.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/* What a mod holds and which mods a game is played with, as one copy tells
   another (plan 286). What is read here comes from a stranger. */
namespace x2::mods {

using Digest = lucent::content::Sha256;

Digest digest_of(std::span<const std::uint8_t> bytes);

struct ManifestFile {
  /* In the mod's folder: "files/data/talents/cable.engb" or "heroes.xmlb". */
  std::string place;
  std::uint64_t size = 0u;
  Digest digest{};

  bool operator==(const ManifestFile &) const = default;
};

/* By place, so that the same mod has the same digest everywhere. */
using Manifest = std::vector<ManifestFile>;

/* A friend may be given it: every file is data in one of the game's own
   formats, never a program or a script, and its place is a plain name inside
   the mod's folder on every system. */
bool may_be_shared(const Manifest &manifest);

/* `bytes`, the start of a file, begin a program or a script. */
bool starts_a_program(std::span<const std::uint8_t> bytes);

Bytes write_manifest(const Manifest &manifest);
/* None when it is damaged, too large, or may not be shared. */
std::optional<Manifest> read_manifest(std::span<const std::uint8_t> bytes);

struct SharedMod {
  /* As its owner sees it. */
  std::string name;
  /* The manifest's digest and size. */
  Digest digest{};
  std::uint32_t manifest_size = 0u;
  /* Of all its files. */
  std::uint64_t size = 0u;
  /* Its owner lets it be taken. */
  bool offered = false;

  bool operator==(const SharedMod &) const = default;
};

/* The mods of a game in the order they count, a later one winning. */
using ModSet = std::vector<SharedMod>;

inline constexpr std::size_t kMostSharedMods = 64u;
inline constexpr std::size_t kLongestModName = 80u;
/* Of one mod, and of all that are copied for one game. */
inline constexpr std::size_t kMostModFiles = 20000u;
inline constexpr std::uint64_t kLargestModBytes = 2048ULL * 1024 * 1024;
/* A set's document is never larger. */
inline constexpr std::size_t kLargestSet = 16u * 1024u;
inline constexpr std::size_t kLargestManifest = 4u * 1024u * 1024u;

Bytes write_set(const ModSet &set);
std::optional<ModSet> read_set(std::span<const std::uint8_t> bytes);

/* What the game reads when it is played with `mods`, in the order they count:
   the same for two copies whose games are the same, however their mods are
   named or cut. */
Digest played_with(std::span<const Manifest> mods);

/* `name` as a folder can have it on every system and as a menu shows it, with
   nothing the game reads as an order for its text; "Mod" when nothing of it is
   left. */
std::string mod_folder_name(std::string_view name);

} // namespace x2::mods

#endif
