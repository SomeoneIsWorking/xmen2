#ifndef X2_LOADING_DOCUMENT_HPP
#define X2_LOADING_DOCUMENT_HPP

namespace Rml {
class Context;
class ElementDocument;
class Element;
} // namespace Rml

namespace x2::ui {

/* "Loading" and a bar at the bottom of the screen, while a load is long
 * enough to look like a hang (src/native/load_screen.h). */
class LoadingDocument {
public:
  bool load(Rml::Context *context);
  void shutdown();
  static bool wanted();
  void update();

private:
  Rml::ElementDocument *document_ = nullptr;
  Rml::Element *fill_ = nullptr;
  bool visible_ = false;
};

} // namespace x2::ui

#endif
