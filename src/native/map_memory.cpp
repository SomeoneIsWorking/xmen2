/* The game remembers the five maps visited last and forgets the one before them
   (external/xmen2-decomp/docs/notes/map_records.md). What it forgets is kept
   here, and handed back when it looks that map up again. The kept maps go with
   a save in a file of their own, named after the records in that save. */
#include "map_memory.hpp"

#include "../save/kept_maps.hpp"
#include "../save/save_directory.h"
#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_memory.h"
#include "guest_modules.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <lucent/log_c.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;
namespace fs = std::filesystem;
using guest::GuestCall;
using guest::GuestText;

constexpr const char *kModule = "XMen2.exe";

constexpr std::uint32_t kRecords = 5u;
constexpr std::uint32_t kRecordBytes = 0x55e0u;
constexpr std::uint32_t kCount = 0x1ad64u;
constexpr std::uint32_t kLatest = 0x1afd8u;
/* A record. */
constexpr std::uint32_t kEntries = 0x4u;
constexpr std::uint32_t kEntryBytes = 0x18u;
constexpr std::uint32_t kEntryCount = 0x4808u;
constexpr std::uint32_t kMostEntries = 0x300u;
constexpr std::uint32_t kNumbered = 0x480cu;
constexpr std::uint32_t kNumberedMost = 0x100u;
constexpr std::uint32_t kUnnumbered = 0x4a10u;
constexpr std::uint32_t kUnnumberedCount = 0x4c6cu;
constexpr std::uint32_t kUnnumberedMost = 300u;
constexpr std::uint32_t kTime = 0x55d8u;
/* An entry holds an item when both are set. */
constexpr std::uint32_t kEntryItem = 0x10u;
constexpr std::uint32_t kEntryOwns = 0x11u;
/* The table of names. */
constexpr std::uint32_t kNameOffsets = 0x4u;
constexpr std::uint32_t kNameTexts = 0x2008u;
constexpr std::uint32_t kNameIndex = 0x7ffu;
/* A save's stream: its bytes, then the place in them. */
constexpr std::uint32_t kStreamBytes = 0x2fc00u;

save::KeptMaps g_kept;

std::string name_of(const CPU &cpu, std::uint32_t handle) {
  if (handle == 0u)
    return {};
  const std::uint32_t table =
      GuestCall(cpu).cdecl_call(exe_linked(exe::NameTable_Get));
  const std::uint32_t offset =
      RD32(table + kNameOffsets + (handle & kNameIndex) * 4u);
  return std::string(guest::guest_string(table + kNameTexts + offset));
}

std::uint32_t handle_of(const CPU &cpu, const std::string &name) {
  if (name.empty())
    return 0u;
  const GuestText text(name);
  if (!text)
    return 0u;
  const std::uint32_t table =
      GuestCall(cpu).cdecl_call(exe_linked(exe::NameTable_Get));
  return GuestCall(cpu).thiscall(
      exe_linked(exe::NameTable_Intern), table,
      {text.address(), static_cast<std::uint32_t>(name.size() + 1u), 1u});
}

std::uint32_t word(const std::vector<std::uint8_t> &bytes, std::uint32_t at) {
  std::uint32_t value = 0u;
  std::memcpy(&value, bytes.data() + at, sizeof value);
  return value;
}
void set_word(std::vector<std::uint8_t> &bytes, std::uint32_t at,
              std::uint32_t value) {
  std::memcpy(bytes.data() + at, &value, sizeof value);
}

/* An item lies in the game's own pool, which takes it back with the record: the
   entry of one that lay on the ground goes with it. */
void leave_items_out(std::vector<std::uint8_t> &record) {
  const auto holds_item = [&](std::uint16_t entry) {
    const std::uint32_t at = kEntries + entry * kEntryBytes;
    return entry < kMostEntries && (record[at + kEntryItem] & 1u) != 0u &&
           (record[at + kEntryOwns] & 1u) != 0u;
  };
  const auto entry_at = [&](std::uint32_t at) {
    std::uint16_t entry = 0u;
    std::memcpy(&entry, record.data() + at, sizeof entry);
    return entry;
  };
  const auto set_entry = [&](std::uint32_t at, std::uint16_t entry) {
    std::memcpy(record.data() + at, &entry, sizeof entry);
  };
  for (std::uint32_t i = 0; i < kNumberedMost; ++i) {
    if (holds_item(entry_at(kNumbered + i * 2u)))
      set_entry(kNumbered + i * 2u, 0u);
  }
  const std::uint32_t count =
      std::min(word(record, kUnnumberedCount), kUnnumberedMost);
  std::uint32_t left = 0u;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint16_t entry = entry_at(kUnnumbered + i * 2u);
    if (!holds_item(entry))
      set_entry(kUnnumbered + left++ * 2u, entry);
  }
  for (std::uint32_t i = left; i < count; ++i)
    set_entry(kUnnumbered + i * 2u, 0u);
  set_word(record, kUnnumberedCount, left);
  for (std::uint16_t entry = 0; entry < kMostEntries; ++entry) {
    if (holds_item(entry))
      std::fill_n(record.begin() + kEntries + entry * kEntryBytes, kEntryBytes,
                  std::uint8_t{0});
  }
}

void keep(const CPU &cpu, std::uint32_t at) {
  save::KeptMap map;
  map.name = name_of(cpu, RD32(at));
  if (map.name.empty())
    return;
  const auto *bytes = guest_memory_as<const std::uint8_t>(at);
  map.record.assign(bytes, bytes + kRecordBytes);
  leave_items_out(map.record);
  set_word(map.record, 0u, 0u);
  const std::uint32_t entries =
      std::min(word(map.record, kEntryCount), kMostEntries);
  for (std::uint32_t i = 0; i < entries; ++i) {
    const std::uint32_t entry = kEntries + i * kEntryBytes;
    map.entries.push_back({name_of(cpu, word(map.record, entry)),
                           name_of(cpu, word(map.record, entry + 4u))});
    set_word(map.record, entry, 0u);
    set_word(map.record, entry + 4u, 0u);
  }
  lucent_log_info("maps", "%s is kept beside the game's five.",
                  map.name.c_str());
  g_kept.keep(std::move(map));
}

/* The record the game would replace: the one with the lowest time. */
std::uint32_t oldest(std::uint32_t owner) {
  std::uint32_t index = 0u;
  for (std::uint32_t i = 1; i < kRecords; ++i) {
    if (RDF32(owner + i * kRecordBytes + kTime) <
        RDF32(owner + index * kRecordBytes + kTime))
      index = i;
  }
  return index;
}

/* Puts a kept map among the game's own, and says where. */
std::uint32_t put_back(const CPU &cpu, std::uint32_t owner,
                       const save::KeptMap &map) {
  std::uint32_t index = RD32(owner + kCount);
  if (index >= kRecords) {
    index = oldest(owner);
    const std::uint32_t at = owner + index * kRecordBytes;
    keep(cpu, at);
    GuestCall(cpu).thiscall(exe_linked(exe::MapRecord_Clear), at, {1u});
    GuestCall(cpu).thiscall(exe_linked(exe::MapRecords_PackNames), owner,
                            {index});
  } else {
    WR32(owner + kCount, index + 1u);
  }
  const std::uint32_t at = owner + index * kRecordBytes;
  std::copy(map.record.begin(), map.record.end(),
            guest_memory_as<std::uint8_t>(at));
  WR32(at, handle_of(cpu, map.name));
  for (std::uint32_t i = 0; i < map.entries.size(); ++i) {
    const std::uint32_t entry = at + kEntries + i * kEntryBytes;
    WR32(entry, handle_of(cpu, map.entries[i][0]));
    WR32(entry + 4u, handle_of(cpu, map.entries[i][1]));
  }
  WR32(at + kTime, RD32(owner + kLatest));
  lucent_log_info("maps", "%s is as it was left.", map.name.c_str());
  return index;
}

/* ---- the files ---- */

fs::path folder() {
  const char *saves = save::retail_save_directory();
  return saves ? fs::path(saves).parent_path() / "Maps" : fs::path();
}

/* Where the records are in the stream, and what they are. */
struct Written {
  std::uint32_t from = 0u;
  std::uint32_t bytes = 0u;
  std::uint64_t digest = 0u;

  std::string file_name() const {
    std::array<char, 48> name{};
    std::snprintf(name.data(), name.size(), "%05x-%05x-%016llx.maps", from,
                  bytes, static_cast<unsigned long long>(digest));
    return name.data();
  }
};

std::uint32_t place(std::uint32_t stream) {
  return RD32(stream + kStreamBytes) - stream;
}

Written written(std::uint32_t stream, std::uint32_t from) {
  const std::uint32_t to = place(stream);
  if (from >= to || to > kStreamBytes)
    return {};
  return {from, to - from,
          save::digest_of(
              {guest_memory_as<const std::uint8_t>(stream + from), to - from})};
}

std::vector<std::uint8_t> bytes_of(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

void write_kept(const Written &save) {
  const fs::path to = folder();
  if (g_kept.size() == 0u || save.bytes == 0u || to.empty())
    return;
  std::error_code error;
  fs::create_directories(to, error);
  const std::vector<std::uint8_t> bytes = g_kept.packed();
  const fs::path path = to / save.file_name();
  fs::path partial = path;
  partial += ".new";
  std::ofstream file(partial, std::ios::binary | std::ios::trunc);
  file.write(reinterpret_cast<const char *>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  file.close();
  if (file)
    fs::rename(partial, path, error);
  if (!file || error)
    lucent_log_error("maps", "%zu kept map(s) could not be saved: %s",
                     g_kept.size(), error.message().c_str());
}

/* A save that was replaced or deleted leaves its file behind. Asked when a save
   is read: every save on the disk is whole then. */
void remove_orphans() {
  const fs::path from = folder();
  std::error_code error;
  if (from.empty() || !fs::is_directory(from, error))
    return;
  std::vector<std::vector<std::uint8_t>> saves;
  for (const auto &entry :
       fs::directory_iterator(save::retail_save_directory(), error)) {
    if (entry.path().extension() == ".save")
      saves.push_back(bytes_of(entry.path()));
  }
  std::vector<fs::path> orphans;
  for (const auto &entry : fs::directory_iterator(from, error)) {
    const std::string name = entry.path().filename().string();
    Written save;
    if (std::sscanf(name.c_str(), "%5x-%5x-", &save.from, &save.bytes) != 2)
      continue;
    const bool used =
        std::ranges::any_of(saves, [&](const std::vector<std::uint8_t> &bytes) {
          /* The game puts its own header in front of the stream. */
          if (bytes.size() < kStreamBytes)
            return false;
          const std::size_t at = bytes.size() - kStreamBytes + save.from;
          if (at + save.bytes > bytes.size())
            return false;
          save.digest = save::digest_of({bytes.data() + at, save.bytes});
          return save.file_name() == name;
        });
    if (!used)
      orphans.push_back(entry.path());
  }
  for (const fs::path &path : orphans)
    fs::remove(path, error);
}

void read_kept(const Written &save) {
  const fs::path from = folder();
  std::error_code error;
  if (save.bytes == 0u || from.empty())
    return;
  const fs::path path = from / save.file_name();
  if (!fs::exists(path, error))
    return;
  if (g_kept.unpack(bytes_of(path)))
    lucent_log_info("maps", "%zu map(s) kept beside the save.", g_kept.size());
  else
    lucent_log_error("maps", "%s is damaged; its maps start anew.",
                     path.filename().string().c_str());
}

/* ---- the game ---- */

/* thiscall find(name), ret 4. */
void find(CPU *cpu) {
  const std::uint32_t owner = cpu->reg[kX86pEcx];
  const std::uint32_t name = RD32(cpu->reg[kX86pEsp] + 4u);
  if (const auto map = g_kept.take(guest::guest_string(name))) {
    cpu->reg[kX86pEax] = put_back(*cpu, owner, *map);
    cpu->reg[kX86pEsp] += 8u;
    return;
  }
  x86_guest_body(cpu, kModule, exe::MapRecords_Find);
}

/* thiscall has(name), ret 4: asks only, so nothing is put back for it. */
void has(CPU *cpu) {
  const std::uint32_t name = RD32(cpu->reg[kX86pEsp] + 4u);
  if (g_kept.has(guest::guest_string(name))) {
    cpu->reg[kX86pEax] = 1u;
    cpu->reg[kX86pEsp] += 8u;
    return;
  }
  x86_guest_body(cpu, kModule, exe::MapManager_HasRecord);
}

/* thiscall store(name): the map as it is now takes the place of what was
   remembered of it, or of the oldest map. */
void store(CPU *cpu) {
  const std::uint32_t owner = cpu->reg[kX86pEcx];
  const std::uint32_t name = RD32(cpu->reg[kX86pEsp] + 4u);
  const std::string_view text = guest::guest_string(name);
  if (!text.empty()) {
    g_kept.take(text);
    if (RD32(owner + kCount) >= kRecords &&
        static_cast<std::int32_t>(GuestCall(*cpu).thiscall(
            exe_linked(exe::MapRecords_Find), owner, {name})) < 0)
      keep(*cpu, owner + oldest(owner) * kRecordBytes);
  }
  x86_guest_body(cpu, kModule, exe::MapRecords_Store);
}

void clear(CPU *cpu) {
  g_kept.clear();
  x86_guest_body(cpu, kModule, exe::MapRecords_Clear);
}

/* thiscall write(stream), ret 4. */
void write_save(CPU *cpu) {
  const std::uint32_t stream = RD32(cpu->reg[kX86pEsp] + 4u);
  const std::uint32_t from = place(stream);
  x86_guest_body(cpu, kModule, exe::MapManager_WriteSave);
  write_kept(written(stream, from));
}

__attribute__((constructor)) void map_memory_register() {
  x86_register_override(kModule, exe::MapRecords_Find, find);
  x86_register_override(kModule, exe::MapManager_HasRecord, has);
  x86_register_override(kModule, exe::MapRecords_Store, store);
  x86_register_override(kModule, exe::MapRecords_Clear, clear);
  x86_register_override(kModule, exe::MapManager_WriteSave, write_save);
}

} // namespace

std::uint32_t map_memory_save_begins(std::uint32_t stream) {
  return place(stream);
}

void map_memory_save_read(std::uint32_t stream, std::uint32_t from) {
  g_kept.clear();
  read_kept(written(stream, from));
  remove_orphans();
}

} // namespace x2::native
