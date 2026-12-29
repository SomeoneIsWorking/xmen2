/* ZIPs of a stand-in installation for the install tests. */
#pragma once

#include "install_fixture.hpp"
#include "install_requirements.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <zlib.h>

namespace install_fixture {

inline void u16(std::vector<unsigned char> &bytes, unsigned value) {
  bytes.push_back(static_cast<unsigned char>(value));
  bytes.push_back(static_cast<unsigned char>(value >> 8));
}

inline void u32(std::vector<unsigned char> &bytes, unsigned value) {
  u16(bytes, value);
  u16(bytes, value >> 16);
}

inline void entry(std::vector<unsigned char> &archive,
                  std::vector<unsigned char> &central, std::string_view name,
                  std::string_view content) {
  const unsigned crc =
      crc32(0, reinterpret_cast<const Bytef *>(content.data()), content.size());
  const unsigned local_offset = archive.size();
  u32(archive, 0x04034b50);
  u16(archive, 20);
  u16(archive, 0);
  u16(archive, 0);
  u16(archive, 0);
  u16(archive, 0);
  u32(archive, crc);
  u32(archive, content.size());
  u32(archive, content.size());
  u16(archive, name.size());
  u16(archive, 0);
  archive.insert(archive.end(), name.begin(), name.end());
  archive.insert(archive.end(), content.begin(), content.end());

  u32(central, 0x02014b50);
  u16(central, 20);
  u16(central, 20);
  u16(central, 0);
  u16(central, 0);
  u16(central, 0);
  u16(central, 0);
  u32(central, crc);
  u32(central, content.size());
  u32(central, content.size());
  u16(central, name.size());
  u16(central, 0);
  u16(central, 0);
  u16(central, 0);
  u16(central, 0);
  u32(central, 0);
  u32(central, local_offset);
  central.insert(central.end(), name.begin(), name.end());
}

inline void
write_archive(const std::filesystem::path &path,
              const std::vector<std::pair<std::string, std::string>> &files) {
  std::vector<unsigned char> archive;
  std::vector<unsigned char> central;
  for (const auto &[name, content] : files)
    entry(archive, central, name, content);
  const unsigned central_offset = archive.size();
  archive.insert(archive.end(), central.begin(), central.end());
  u32(archive, 0x06054b50);
  u16(archive, 0);
  u16(archive, 0);
  u16(archive, files.size());
  u16(archive, files.size());
  u32(archive, central.size());
  u32(archive, central_offset);
  u16(archive, 0);
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  output.write(reinterpret_cast<const char *>(archive.data()), archive.size());
}

inline std::vector<std::pair<std::string, std::string>>
complete_install(std::string_view directory,
                 std::string_view executable_contents) {
  std::vector<std::pair<std::string, std::string>> files;
  for (unsigned i = 0; i < X2_INSTALL_REQUIRED_IMAGE_COUNT; ++i) {
    const std::string name = x2_install_required_images[i];
    files.emplace_back(std::string(directory) + "/" + name,
                       name == "XMen2.exe" ? std::string(executable_contents)
                                           : "required");
  }
  for (unsigned i = 0; i < X2_INSTALL_REQUIRED_CONTENT_COUNT; ++i) {
    files.emplace_back(std::string(directory) + "/" +
                           x2_install_required_content[i],
                       "required content");
  }
  return files;
}

} // namespace install_fixture
