/* RmlUi's file reads answered from ui_resources.h, by the last part of the
   path it asks for: the overlay's documents name only the port's own files, and
   the bug report's form the pictures of its report. */
#pragma once

#include <RmlUi/Core/FileInterface.h>

#include <filesystem>

namespace x2::ui {

class UiResourceFiles final : public Rml::FileInterface {
public:
  /* The folder of the report on show, read before the built-in files; empty
     for none. */
  void set_report(std::filesystem::path folder);

  Rml::FileHandle Open(const Rml::String &path) override;
  void Close(Rml::FileHandle file) override;
  size_t Read(void *buffer, size_t size, Rml::FileHandle file) override;
  bool Seek(Rml::FileHandle file, long offset, int origin) override;
  size_t Tell(Rml::FileHandle file) override;

private:
  std::filesystem::path report_;
};

} // namespace x2::ui
