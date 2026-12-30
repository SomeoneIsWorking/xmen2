#include "ui_resource_files.hpp"

#include "ui_resources.h"
#include "x2_log.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <system_error>
#include <utility>
#include <vector>

namespace x2::ui {
namespace {

struct OpenResource {
  UiResource resource;
  size_t at;
  std::vector<char> from_disk; /* what `resource` points at, if not built in */
};

OpenResource *resource_of(Rml::FileHandle file) {
  return reinterpret_cast<OpenResource *>(file);
}

Rml::FileHandle handle_of(std::unique_ptr<OpenResource> open) {
  return reinterpret_cast<Rml::FileHandle>(open.release());
}

} // namespace

void UiResourceFiles::set_report(std::filesystem::path folder) {
  report_ = std::move(folder);
}

Rml::FileHandle UiResourceFiles::Open(const Rml::String &path) {
  const size_t slash = path.find_last_of("/\\");
  const Rml::String name =
      slash == Rml::String::npos ? path : path.substr(slash + 1);
  std::error_code none;
  if (!report_.empty() &&
      std::filesystem::is_regular_file(report_ / name, none)) {
    std::ifstream file(report_ / name, std::ios::binary);
    auto open = std::make_unique<OpenResource>();
    open->from_disk.assign(std::istreambuf_iterator<char>(file), {});
    open->resource = {open->from_disk.data(), open->from_disk.size()};
    return handle_of(std::move(open));
  }
  const UiResource found = find_ui_resource(name);
  if (!found.data) {
    x2_log_error("RMLUI: a document asked for %s, which is not built in.\n",
                 path.c_str());
    return 0;
  }
  return handle_of(std::make_unique<OpenResource>(OpenResource{found, 0, {}}));
}

void UiResourceFiles::Close(Rml::FileHandle file) {
  const std::unique_ptr<OpenResource> closed(resource_of(file));
}

size_t UiResourceFiles::Read(void *buffer, size_t size, Rml::FileHandle file) {
  OpenResource &open = *resource_of(file);
  const size_t count = std::min(size, open.resource.size - open.at);
  std::memcpy(buffer, open.resource.data + open.at, count);
  open.at += count;
  return count;
}

bool UiResourceFiles::Seek(Rml::FileHandle file, long offset, int origin) {
  OpenResource &open = *resource_of(file);
  const long size = static_cast<long>(open.resource.size);
  const long from = origin == SEEK_SET   ? 0
                    : origin == SEEK_END ? size
                                         : static_cast<long>(open.at);
  const long to = from + offset;
  if (to < 0 || to > size) {
    return false;
  }
  open.at = static_cast<size_t>(to);
  return true;
}

size_t UiResourceFiles::Tell(Rml::FileHandle file) {
  return resource_of(file)->at;
}

} // namespace x2::ui
