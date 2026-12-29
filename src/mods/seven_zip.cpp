#include "seven_zip.hpp"

#include "mod_layout.hpp"

#include <7z.h>
#include <7zAlloc.h>
#include <7zCrc.h>

#include <array>
#include <cstdint>
#include <fstream>
#include <span>
#include <system_error>

namespace x2::mods {
namespace {

/* A mod's whole archive unpacked, and one packed block of it, which the
   decoder holds in memory. */
constexpr std::uint64_t kMostUnpacked = 2ULL * 1024 * 1024 * 1024;
constexpr std::uint64_t kMostBlock = 768ULL * 1024 * 1024;
constexpr std::uint32_t kMostFiles = 20000;
constexpr std::size_t kLookAhead = 1u << 18;

const ISzAlloc kMain = {SzAlloc, SzFree};
const ISzAlloc kTemporary = {SzAllocTemp, SzFreeTemp};

/* The archive as the decoder reads it. `calls` stays first: the decoder hands
   back its address. */
struct FileStream {
  ISeekInStream calls{};
  std::ifstream file;
};

FileStream &stream_of(ISeekInStreamPtr calls) {
  return *reinterpret_cast<FileStream *>(const_cast<ISeekInStream *>(calls));
}

SRes read_file(ISeekInStreamPtr calls, void *out, std::size_t *size) {
  std::ifstream &file = stream_of(calls).file;
  file.clear();
  file.read(static_cast<char *>(out), static_cast<std::streamsize>(*size));
  *size = static_cast<std::size_t>(file.gcount());
  return file.bad() ? SZ_ERROR_READ : SZ_OK;
}

SRes seek_file(ISeekInStreamPtr calls, Int64 *at, ESzSeek from) {
  std::ifstream &file = stream_of(calls).file;
  file.clear();
  file.seekg(*at, from == SZ_SEEK_SET   ? std::ios::beg
                  : from == SZ_SEEK_CUR ? std::ios::cur
                                        : std::ios::end);
  *at = file.tellg();
  return file.fail() ? SZ_ERROR_READ : SZ_OK;
}

std::string utf8(std::span<const UInt16> text) {
  std::string out;
  for (std::size_t i = 0; i < text.size() && text[i] != 0u; ++i) {
    std::uint32_t c = text[i];
    if (c >= 0xD800u && c < 0xDC00u && i + 1u < text.size()) {
      c = 0x10000u + ((c - 0xD800u) << 10u) + (text[++i] - 0xDC00u);
    }
    const auto tail = [&](unsigned shift) {
      out.push_back(static_cast<char>(0x80u | ((c >> shift) & 0x3Fu)));
    };
    if (c < 0x80u) {
      out.push_back(static_cast<char>(c));
    } else if (c < 0x800u) {
      out.push_back(static_cast<char>(0xC0u | (c >> 6u)));
      tail(0u);
    } else if (c < 0x10000u) {
      out.push_back(static_cast<char>(0xE0u | (c >> 12u)));
      tail(6u);
      tail(0u);
    } else {
      out.push_back(static_cast<char>(0xF0u | ((c >> 18u) & 7u)));
      tail(12u);
      tail(6u);
      tail(0u);
    }
  }
  return out;
}

class Archive {
public:
  Archive() {
    SzArEx_Init(&db_);
    stream_.calls.Read = read_file;
    stream_.calls.Seek = seek_file;
    LookToRead2_CreateVTable(&look_, False);
    look_.realStream = &stream_.calls;
    look_.buf = buffer_.data();
    look_.bufSize = buffer_.size();
    LookToRead2_INIT(&look_)
  }
  ~Archive() {
    ISzAlloc_Free(&kMain, block_);
    SzArEx_Free(&db_, &kMain);
  }
  Archive(const Archive &) = delete;
  Archive &operator=(const Archive &) = delete;

  SRes open(const std::filesystem::path &path) {
    stream_.file.open(path, std::ios::binary);
    return stream_.file ? SzArEx_Open(&db_, &look_.vt, &kMain, &kTemporary)
                        : SZ_ERROR_READ;
  }

  bool too_large() const {
    if (db_.NumFiles > kMostFiles) {
      return true;
    }
    std::uint64_t all = 0;
    for (UInt32 i = 0; i < db_.db.NumFolders; ++i) {
      const std::uint64_t block = SzAr_GetFolderUnpackSize(&db_.db, i);
      all += block;
      if (block > kMostBlock || all > kMostUnpacked) {
        return true;
      }
    }
    return false;
  }

  UInt32 count() const { return db_.NumFiles; }
  bool folder(UInt32 i) const { return SzArEx_IsDir(&db_, i) != 0; }

  std::string name(UInt32 i) const {
    std::vector<UInt16> text(SzArEx_GetFileNameUtf16(&db_, i, nullptr));
    SzArEx_GetFileNameUtf16(&db_, i, text.data());
    return utf8(text);
  }

  SRes read(UInt32 i, std::span<const Byte> *out) {
    std::size_t offset = 0;
    std::size_t size = 0;
    const SRes result =
        SzArEx_Extract(&db_, &look_.vt, i, &block_index_, &block_, &block_size_,
                       &offset, &size, &kMain, &kTemporary);
    if (result == SZ_OK) {
      *out = size == 0u ? std::span<const Byte>()
                        : std::span<const Byte>(block_ + offset, size);
    }
    return result;
  }

private:
  FileStream stream_;
  std::vector<Byte> buffer_ = std::vector<Byte>(kLookAhead);
  CLookToRead2 look_{};
  CSzArEx db_{};
  UInt32 block_index_ = 0xFFFFFFFFu;
  Byte *block_ = nullptr;
  std::size_t block_size_ = 0;
};

const char *words(SRes result) {
  switch (result) {
  case SZ_ERROR_UNSUPPORTED:
    return "It is packed in a way that cannot be read here, or needs a "
           "password. Unpack it, then add its folder.";
  case SZ_ERROR_MEM:
    return "There is not enough memory to unpack it.";
  default:
    return "The file is damaged or not complete.";
  }
}

} // namespace

bool unpack_seven_zip(const std::filesystem::path &path,
                      const std::filesystem::path &destination,
                      std::vector<std::string> &files, std::string &error) {
  static const bool ready = (CrcGenerateTable(), true);
  (void)ready;
  Archive archive;
  if (const SRes result = archive.open(path); result != SZ_OK) {
    error = words(result);
    return false;
  }
  if (archive.too_large()) {
    error = "It is too large for a mod.";
    return false;
  }
  for (UInt32 i = 0; i < archive.count(); ++i) {
    if (archive.folder(i)) {
      continue;
    }
    const std::string name = safe_relative(archive.name(i));
    if (name.empty()) {
      error = "It holds a file that leads out of its folder.";
      return false;
    }
    std::span<const Byte> content;
    if (const SRes result = archive.read(i, &content); result != SZ_OK) {
      error = words(result);
      return false;
    }
    const std::filesystem::path at =
        destination /
        std::filesystem::path(std::u8string(name.begin(), name.end()));
    std::error_code failed;
    std::filesystem::create_directories(at.parent_path(), failed);
    std::ofstream out(at, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(content.data()),
              static_cast<std::streamsize>(content.size()));
    out.close();
    if (!out) {
      error = "It could not be unpacked. The disk may be full.";
      return false;
    }
    files.push_back(name);
  }
  return true;
}

} // namespace x2::mods
