#include "own_build.hpp"

#include "game_update.hpp"

#if defined(__linux__)
#include <cstddef>
#include <cstdint>
#include <elf.h>
#include <link.h>
#include <string_view>
#endif

namespace x2::native {

#if defined(__linux__)
namespace {

std::size_t padded(std::size_t size) { return (size + 3u) & ~std::size_t{3u}; }

std::string hex(const std::uint8_t *bytes, std::size_t count) {
  constexpr const char *kDigits = "0123456789abcdef";
  std::string text;
  for (std::size_t i = 0; i < count; ++i) {
    text += kDigits[bytes[i] >> 4u];
    text += kDigits[bytes[i] & 15u];
  }
  return text;
}

/* The linker's build id among the notes of a loaded segment. */
std::string build_id(const std::uint8_t *notes, std::size_t size) {
  std::size_t at = 0;
  while (at + sizeof(ElfW(Nhdr)) <= size) {
    const auto *note = reinterpret_cast<const ElfW(Nhdr) *>(notes + at);
    const std::size_t name = at + sizeof *note;
    const std::size_t value = name + padded(note->n_namesz);
    const std::size_t next = value + padded(note->n_descsz);
    if (next > size) {
      break;
    }
    if (note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4u &&
        std::string_view(reinterpret_cast<const char *>(notes + name), 3u) ==
            "GNU") {
      return hex(notes + value, note->n_descsz);
    }
    at = next;
  }
  return {};
}

struct Search {
  std::uintptr_t inside;
  std::string id;
};

/* The program is an executable here and a library on Android, so it is the
   module this function lies in. */
int look(dl_phdr_info *module, std::size_t, void *context) {
  auto &search = *static_cast<Search *>(context);
  bool ours = false;
  std::string id;
  for (int i = 0; i < module->dlpi_phnum; ++i) {
    const ElfW(Phdr) &part = module->dlpi_phdr[i];
    const std::uintptr_t start = module->dlpi_addr + part.p_vaddr;
    if (part.p_type == PT_LOAD && search.inside - start < part.p_memsz) {
      ours = true;
    }
    if (part.p_type == PT_NOTE && id.empty()) {
      id =
          build_id(reinterpret_cast<const std::uint8_t *>(start), part.p_memsz);
    }
  }
  if (ours) {
    search.id = id;
  }
  return ours ? 1 : 0;
}

} // namespace

std::string own_build() {
  Search search{reinterpret_cast<std::uintptr_t>(&own_build), {}};
  dl_iterate_phdr(look, &search);
  return search.id.empty() ? game_update_own_version() : search.id;
}
#else
std::string own_build() { return game_update_own_version(); }
#endif

} // namespace x2::native
