#include "game_build.h"

#include "crc32.hpp"
#include "host_files.h"
#include "install_requirements.h"

#include <array>
#include <cstdio>
#include <memory>
#include <vector>

namespace x2::native {
namespace {

struct CloseFile {
  void operator()(FILE *file) const { host_fclose(file); }
};
using File = std::unique_ptr<FILE, CloseFile>;

/* A patched copy keeps nearly every page; another build keeps none. */
constexpr std::size_t kPagesNeeded = kGameCodePageCount / 2;

constexpr std::size_t kPeOffsetField = 0x3c;
constexpr std::size_t kFileHeaderSize = 24;
constexpr std::size_t kSectionHeaderSize = 40;

std::uint32_t little16(const unsigned char *bytes) {
  return bytes[0] | static_cast<std::uint32_t>(bytes[1]) << 8;
}

std::uint32_t little32(const unsigned char *bytes) {
  return little16(bytes) | little16(bytes + 2) << 16;
}

template <std::size_t Size>
bool read_at(FILE *file, std::uint32_t offset,
             std::array<unsigned char, Size> &bytes) {
  return std::fseek(file, static_cast<long>(offset), SEEK_SET) == 0 &&
         std::fread(bytes.data(), 1, Size, file) == Size;
}

struct Section {
  std::uint32_t rva;
  std::uint32_t file_size;
  std::uint32_t file_offset;
};

std::vector<Section> read_sections(FILE *file) {
  std::array<unsigned char, 4> pe_offset{};
  std::array<unsigned char, kFileHeaderSize> header{};
  if (!read_at(file, kPeOffsetField, pe_offset) ||
      !read_at(file, little32(pe_offset.data()), header))
    return {};
  const std::uint32_t count = little16(&header[6]);
  std::uint32_t at =
      little32(pe_offset.data()) + kFileHeaderSize + little16(&header[20]);
  std::vector<Section> sections;
  for (std::uint32_t i = 0; i < count; ++i, at += kSectionHeaderSize) {
    std::array<unsigned char, kSectionHeaderSize> section{};
    if (!read_at(file, at, section))
      break;
    sections.push_back({.rva = little32(&section[12]),
                        .file_size = little32(&section[16]),
                        .file_offset = little32(&section[20])});
  }
  return sections;
}

bool holds_page(FILE *file, const std::vector<Section> &sections,
                const GameCodePage &page) {
  for (const Section &section : sections) {
    if (page.rva < section.rva || page.rva - section.rva >= section.file_size)
      continue;
    std::array<unsigned char, kGameCodePageSize> bytes{};
    return read_at(file, section.file_offset + (page.rva - section.rva),
                   bytes) &&
           crc32_of(bytes.data(), bytes.size()) == page.crc32;
  }
  return false;
}

std::uint32_t file_crc32(FILE *file) {
  std::vector<unsigned char> chunk(64UL * 1024);
  std::uint32_t crc = 0;
  std::rewind(file);
  while (const std::size_t count =
             std::fread(chunk.data(), 1, chunk.size(), file))
    crc = crc32_of(chunk.data(), count, crc);
  return crc;
}

} // namespace

std::string game_build_refusal(const char *path) {
  const File file{host_fopen(path, "rb")};
  if (!file)
    return "Cannot read the selected XMen2.exe.";
  const std::vector<Section> sections = read_sections(file.get());
  std::size_t held = 0;
  for (const GameCodePage &page : kGameCodePages)
    held += holds_page(file.get(), sections, page) ? 1 : 0;
  if (held >= kPagesNeeded)
    return {};
  std::array<char, 16> crc{};
  std::snprintf(crc.data(), crc.size(), "%08X", file_crc32(file.get()));
  return std::string{"This XMen2.exe is a different version of the game "
                     "(CRC32 "} +
         crc.data() + "), which cannot run here. The one needed is:" +
         X2_ACCEPTED_GAME_FILES;
}

} // namespace x2::native
