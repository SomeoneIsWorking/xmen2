#include "loading_document.hpp"

#include "load_screen.h"

#include <RmlUi/Core.h>

namespace x2::ui {
namespace {

constexpr const char *kMarkup =
    "<rml><head><title>Loading</title><style>"
    "body { width: 100%; height: 100%; margin: 0; overflow: hidden;"
    " pointer-events: none; font-family: LatoLatin; }"
    "#loading { position: absolute; left: 35%; width: 30%; bottom: 7%;"
    " box-sizing: border-box; padding: 8dp 14dp 12dp 14dp;"
    " border-radius: 10dp; background-color: rgba(10, 18, 29, 70%); }"
    "#word { display: block; text-align: center;"
    " color: rgba(244, 249, 255, 96%); font-size: 18dp; font-weight: bold;"
    " letter-spacing: 1dp; margin-bottom: 7dp; }"
    "#track { display: block; height: 8dp; border-radius: 4dp;"
    " background-color: rgba(220, 238, 255, 25%); }"
    "#fill { display: block; height: 8dp; width: 0%; border-radius: 4dp;"
    " background-color: rgba(220, 238, 255, 95%); }"
    "</style></head><body><div id='loading'><span id='word'>Loading</span>"
    "<div id='track'><div id='fill'></div></div></div></body></rml>";

} // namespace

bool LoadingDocument::load(Rml::Context *context) {
  document_ = context->LoadDocumentFromMemory(kMarkup);
  if (!document_) {
    return false;
  }
  fill_ = document_->GetElementById("fill");
  if (!fill_) {
    return false;
  }
  document_->Hide();
  visible_ = false;
  return true;
}

void LoadingDocument::shutdown() {
  document_ = nullptr;
  fill_ = nullptr;
  visible_ = false;
}

bool LoadingDocument::wanted() {
  return native::load_screen_progress().has_value();
}

void LoadingDocument::update() {
  if (!document_ || !fill_) {
    return;
  }
  const auto progress = native::load_screen_progress();
  if (progress.has_value() != visible_) {
    visible_ = progress.has_value();
    if (visible_) {
      document_->Show();
    } else {
      document_->Hide();
    }
  }
  if (progress) {
    fill_->SetProperty(Rml::PropertyId::Width,
                       Rml::Property(*progress * 100.0F, Rml::Unit::PERCENT));
  }
}

} // namespace x2::ui
