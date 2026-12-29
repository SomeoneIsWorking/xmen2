#ifndef X2_OPTIONS_SCREEN_ART_HPP
#define X2_OPTIONS_SCREEN_ART_HPP

#include "../input/options_screen_layout.hpp"
#include "menu_scene.hpp"
#include "option_card.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

/* The game's own art Options is built from: the Review
   screen's framed panel on its hinges, its selection bar and scroll arrows,
   and the Objectives screen's hinged cards. */
namespace x2::native {

/* Every model the screen loads, for the package that keeps it loaded. */
std::span<const std::string_view> options_screen_models();

class OptionsScreenArt {
public:
  void load(guest::GuestCall &call, menu_scene::Vectors &vectors, int topics);
  void release(guest::GuestCall &call);

  /* The screen as laid out, behind text at `depth`: the topic `lit`, the plate
     of each shown row, the one at `selected` lit (-1 for none), the panel
     `open` of the way out from its left end, 0 to 1. */
  void show(guest::GuestCall &call, menu_scene::Vectors &vectors,
            const input::OptionsScreenLayout &layout, float depth, int lit,
            const std::vector<input::SceneBox> &plates, int selected,
            float open);
  void hide(guest::GuestCall &call);

private:
  struct Model {
    std::uint32_t entity = 0u;
    menu_scene::Art art;
    bool attached = false;
  };
  static Model model(guest::GuestCall &call, menu_scene::Vectors &vectors,
                     std::string_view name);
  static void attach(guest::GuestCall &call, Model &model);
  static void hinge(guest::GuestCall &call, menu_scene::Vectors &vectors,
                    Model &model, float edge, float z, float depth);
  static void arrow(guest::GuestCall &call, menu_scene::Vectors &vectors,
                    Model &model, const input::SceneBox &box, float depth,
                    bool turned);
  std::vector<Model *> models();

  /* The panel over a second of itself: its glass is clear enough for the
     scene behind to compete with the text. */
  Model panel_;
  Model backing_;
  Model selection_;
  Model above_;
  Model below_;
  std::array<Model, 2> hinges_;
  /* As many as the most rows shown so far. */
  std::vector<Model> plates_;
  std::vector<OptionCard> cards_;
};

} // namespace x2::native

#endif
