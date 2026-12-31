#include "options_screen_art.hpp"

namespace x2::native {
namespace {

constexpr std::string_view kPanel = "ui/models/m_review_panel";
/* Dark, with an edge of gold and steel ends, and nothing inside: at a row's
   height a line within it is seen on some rows only. */
constexpr std::string_view kPlate = "ui/models/m_svs_list_panel";
constexpr std::string_view kSelection = "ui/models/m_review_list_selection";
constexpr std::string_view kArrow = "ui/models/m_review_list_arrow";
constexpr std::string_view kHinge = "ui/models/m_team_side_hinge";
constexpr std::array<std::string_view, 11> kModels{
    kPanel,
    kPlate,
    kSelection,
    kArrow,
    kHinge,
    "ui/models/m_pda_side_hinge",
    "ui/models/m_pda_option_screen",
    "ui/models/m_pda_option_focus",
    "ui/models/m_pda_option_nofocus",
    "ui/models/m_pda_option_light_on",
    "ui/models/m_pda_option_light_off"};

/* How far each part sits behind the text. */
constexpr float kBackingDepth = 45.0F;
constexpr float kPanelDepth = 30.0F;
constexpr float kHingeDepth = 20.0F;
constexpr float kCardDepth = 5.0F;
constexpr float kSelectionDepth = 4.0F;
constexpr float kPlateDepth = 6.0F;
/* Art is shown at the end of its play-in. */
constexpr float kSettled = 0.999F;
/* The hinges' places down the panel's sides, and how much of their width
   lies over it. */
constexpr float kHingeAt = 0.2F;
constexpr float kHingeOver = 0.25F;
constexpr float kHalfTurn = 3.14159265F;

} // namespace

std::span<const std::string_view> options_screen_models() { return kModels; }

OptionsScreenArt::Model OptionsScreenArt::model(guest::GuestCall &call,
                                                menu_scene::Vectors &vectors,
                                                std::string_view name) {
  Model out;
  out.entity = menu_scene::load_model(call, name);
  out.art = menu_scene::bounds(call, vectors, out.entity);
  menu_scene::stretch(call, vectors, out.entity, {}, {}, 0.0F);
  return out;
}

std::vector<OptionsScreenArt::Model *> OptionsScreenArt::models() {
  std::vector<Model *> out{&panel_, &backing_, &selection_, &above_, &below_};
  for (Model &hinge : hinges_) {
    out.push_back(&hinge);
  }
  for (Model &plate : plates_) {
    out.push_back(&plate);
  }
  return out;
}

void OptionsScreenArt::load(guest::GuestCall &call,
                            menu_scene::Vectors &vectors, int topics) {
  panel_ = model(call, vectors, kPanel);
  backing_ = model(call, vectors, kPanel);
  selection_ = model(call, vectors, kSelection);
  above_ = model(call, vectors, kArrow);
  below_ = model(call, vectors, kArrow);
  for (Model &hinge : hinges_) {
    hinge = model(call, vectors, kHinge);
  }
  cards_.resize(static_cast<std::size_t>(topics));
  for (OptionCard &card : cards_) {
    card.load(call, vectors, true);
  }
}

void OptionsScreenArt::release(guest::GuestCall &call) {
  hide(call);
  for (Model *model : models()) {
    menu_scene::release(call, model->entity);
    *model = {};
  }
  plates_.clear();
  for (OptionCard &card : cards_) {
    card.release(call);
  }
  cards_.clear();
}

void OptionsScreenArt::hide(guest::GuestCall &call) {
  for (Model *model : models()) {
    if (model->attached) {
      menu_scene::detach(call, model->entity);
      model->attached = false;
    }
  }
  for (OptionCard &card : cards_) {
    card.hide(call);
  }
}

void OptionsScreenArt::attach(guest::GuestCall &call, Model &model) {
  if (model.entity == 0u) {
    return;
  }
  menu_scene::show_phase(call, model.entity, kSettled);
  menu_scene::attach(call, model.entity);
  model.attached = true;
}

/* Off the panel's right side at `edge`, half turned as the art's right end is
   the one that holds. */
void OptionsScreenArt::hinge(guest::GuestCall &call,
                             menu_scene::Vectors &vectors, Model &model,
                             float edge, float z, float depth) {
  const input::SceneBox &box = model.art.box;
  const float over = kHingeOver * box.width();
  menu_scene::place(
      call, vectors, model.entity,
      {edge - over + box.right, z + 0.5F * (box.bottom + box.top)},
      depth - model.art.front, 1.0F, 1.0F, kHalfTurn);
  attach(call, model);
}

void OptionsScreenArt::arrow(guest::GuestCall &call,
                             menu_scene::Vectors &vectors, Model &model,
                             const input::SceneBox &box, float depth,
                             bool turned) {
  const input::SceneBox &art = model.art.box;
  if (!(art.width() > 0.0F) || !(art.height() > 0.0F)) {
    return;
  }
  const float sx = box.width() / art.width();
  const float sz = box.height() / art.height();
  const float side = turned ? -1.0F : 1.0F;
  menu_scene::place(call, vectors, model.entity,
                    {0.5F * (box.left + box.right) -
                         side * 0.5F * (art.left + art.right) * sx,
                     0.5F * (box.bottom + box.top) -
                         side * 0.5F * (art.bottom + art.top) * sz},
                    depth - model.art.front, sx, sz, turned ? kHalfTurn : 0.0F);
  attach(call, model);
}

void OptionsScreenArt::show(guest::GuestCall &call,
                            menu_scene::Vectors &vectors,
                            const input::OptionsScreenLayout &layout,
                            float depth, int lit,
                            const std::vector<input::SceneBox> &plates,
                            int selected, float open) {
  hide(call);
  input::SceneBox panel = layout.panel;
  panel.right = panel.left + open * panel.width();
  menu_scene::stretch(call, vectors, backing_.entity, backing_.art, panel,
                      depth + kBackingDepth);
  attach(call, backing_);
  menu_scene::stretch(call, vectors, panel_.entity, panel_.art, panel,
                      depth + kPanelDepth);
  attach(call, panel_);
  const float drop = kHingeAt * panel.height();
  const std::array<float, 2> heights{panel.top - drop, panel.bottom + drop};
  for (std::size_t i = 0; i < heights.size(); ++i) {
    hinge(call, vectors, hinges_[i], panel.right, heights[i],
          depth + kHingeDepth);
  }
  for (std::size_t i = 0; i < cards_.size() && i < layout.topics.size(); ++i) {
    cards_[i].show(call, vectors, layout.topics[i], depth + kCardDepth,
                   static_cast<int>(i) == lit);
  }
  if (open < 1.0F) {
    return;
  }
  while (plates_.size() < plates.size()) {
    plates_.push_back(model(call, vectors, kPlate));
  }
  for (std::size_t i = 0; i < plates.size(); ++i) {
    const bool lit_row = static_cast<int>(i) == selected;
    Model &plate = lit_row ? selection_ : plates_[i];
    menu_scene::stretch(call, vectors, plate.entity, plate.art, plates[i],
                        depth + (lit_row ? kSelectionDepth : kPlateDepth));
    attach(call, plate);
  }
  if (layout.lines.more_above) {
    arrow(call, vectors, above_, layout.more_above, depth, false);
  }
  if (layout.lines.more_below) {
    arrow(call, vectors, below_, layout.more_below, depth, true);
  }
}

} // namespace x2::native
