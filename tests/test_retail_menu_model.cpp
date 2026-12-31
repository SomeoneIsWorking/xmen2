/*
 * The retail menu model, read by the shipping reader from a fake guest image
 * laid out at the offsets external/xmen2-decomp/docs/notes/menus.md records.
 */
#include "retail_menu_model.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

int failures;
int checks;

void check(bool ok, const std::string &what) {
  ++checks;
  if (!ok) {
    ++failures;
    std::printf("FAIL: %s\n", what.c_str());
  }
}

/* Sparse guest memory: a read succeeds only over bytes that were written. */
class FakeGuest final : public x2::native::GuestMemoryView {
public:
  bool read(std::uint32_t address, void *out,
            std::size_t bytes) const override {
    auto *dst = static_cast<std::uint8_t *>(out);
    for (std::size_t i = 0; i < bytes; ++i) {
      const auto found = bytes_.find(address + static_cast<std::uint32_t>(i));
      if (found == bytes_.end()) {
        return false;
      }
      dst[i] = found->second;
    }
    return true;
  }

  void put(std::uint32_t address, const void *data, std::size_t bytes) {
    const auto *src = static_cast<const std::uint8_t *>(data);
    for (std::size_t i = 0; i < bytes; ++i) {
      bytes_[address + static_cast<std::uint32_t>(i)] = src[i];
    }
  }
  void zero(std::uint32_t address, std::size_t bytes) {
    for (std::size_t i = 0; i < bytes; ++i) {
      bytes_[address + static_cast<std::uint32_t>(i)] = 0u;
    }
  }
  void u32(std::uint32_t address, std::uint32_t value) {
    put(address, &value, sizeof value);
  }
  void i16(std::uint32_t address, std::int16_t value) {
    put(address, &value, sizeof value);
  }
  void f32(std::uint32_t address, float value) {
    put(address, &value, sizeof value);
  }
  void text(std::uint32_t address, const std::string &value) {
    put(address, value.c_str(), value.size() + 1u);
  }

private:
  std::map<std::uint32_t, std::uint8_t> bytes_;
};

bool read_back(const FakeGuest &guest, std::uint32_t address,
               std::uint32_t *out) {
  return guest.read(address, out, sizeof *out);
}

/* The image is mapped away from its linked base, so every static must be
   rebased rather than read at its linked address. */
constexpr std::uint32_t kImage = 0x01000000u;
constexpr std::uint32_t kLinked = 0x00400000u;
constexpr std::uint32_t kManager = 0x20000000u;
constexpr std::uint32_t kMenu = 0x21000000u;
constexpr std::uint32_t kPool2 = 0x22000000u;
constexpr std::uint32_t kItems = 0x23000000u;
constexpr std::uint32_t kItemStride = 0x324u;
constexpr std::uint32_t kTextBoxString = 0x24000000u;

constexpr std::uint32_t kVtText = 0x006a10ccu;
constexpr std::uint32_t kVtModel = 0x006a0304u;
constexpr std::uint32_t kVtBar = 0x006a042cu;
constexpr std::uint32_t kVtBinary = 0x006a04b4u;
constexpr std::uint32_t kVtTextBox = 0x006a1154u;
constexpr std::uint32_t kVtMenuOptions = 0x0069ebd4u;
constexpr std::uint32_t kVtMenuTeam = 0x006a2c94u;
constexpr std::uint32_t kVtCharSummary = 0x006a0244u;
constexpr std::uint32_t kVtMenuShop = 0x0069eb4cu;
constexpr std::uint32_t kVtListBox = 0x006a062cu;
constexpr std::uint32_t kVtMenuCodex = 0x0069e6d4u;
constexpr std::uint32_t kVtListCodex = 0x006a0724u;
constexpr std::uint32_t kVtSkills = 0x006a0f14u;
constexpr std::uint32_t kListStore = 0x25000000u;
/* CMenuOptions::onMouse. */
constexpr std::uint32_t kOptionsOnMouse = 0x005cb5f0u;

std::uint32_t rebased(std::uint32_t linked) {
  return linked - kLinked + kImage;
}

/* The menu at kMenu is of class `vtable`, whose onMouse slot holds
   `on_mouse`. */
void menu_vtable(FakeGuest *guest, std::uint32_t vtable,
                 std::uint32_t on_mouse) {
  guest->u32(kMenu, rebased(vtable));
  guest->u32(rebased(vtable) + 0x80u, rebased(on_mouse));
}

/* handle_str<2>: generation in the top byte, slot in the low bits. */
class Pool2 {
public:
  explicit Pool2(FakeGuest *guest) : guest_(guest) {
    guest_->zero(kPool2, 0x1008u);
    guest_->u32(kPool2, 5u);
    guest_->u32(rebased(0x00a0a81cu), kPool2);
  }
  std::uint32_t add(const std::string &value) {
    const std::uint32_t slot = next_slot_++;
    guest_->u32(kPool2 + 4u + slot * 4u, cursor_);
    guest_->text(kPool2 + 0x1008u + cursor_, value);
    cursor_ += static_cast<std::uint32_t>(value.size()) + 1u;
    return 0x05000000u | slot;
  }

private:
  FakeGuest *guest_;
  std::uint32_t next_slot_ = 7u;
  std::uint32_t cursor_ = 2u;
};

struct ItemSpec {
  std::uint32_t vtable;
  std::string name;
  std::string text;
  std::uint8_t flags;
  std::string use;
  std::string left;
  std::string right;
  std::int16_t box[5]; /* +0x70 x, +0x72 y, +0x74 w, +0x76 h, +0x7a hz */
  std::uint32_t getter;
};

std::uint32_t item_address(unsigned slot) {
  return kItems + slot * kItemStride;
}

void put_item(FakeGuest *guest, Pool2 *pool, unsigned slot,
              const ItemSpec &spec) {
  const std::uint32_t at = item_address(slot);
  guest->zero(at, kItemStride);
  guest->u32(at, rebased(spec.vtable));
  guest->u32(at + 0x04u, kMenu);
  guest->u32(at + 0x08u, pool->add(spec.name));
  if (!spec.use.empty()) {
    guest->u32(at + 0x24u, pool->add(spec.use));
  }
  if (!spec.left.empty()) {
    guest->u32(at + 0x28u, pool->add(spec.left));
  }
  if (!spec.right.empty()) {
    guest->u32(at + 0x2cu, pool->add(spec.right));
  }
  guest->u32(at + 0x34u, spec.getter);
  guest->put(at + 0x54u, &spec.flags, 1u);
  guest->i16(at + 0x70u, spec.box[0]);
  guest->i16(at + 0x72u, spec.box[1]);
  guest->i16(at + 0x74u, spec.box[2]);
  guest->i16(at + 0x76u, spec.box[3]);
  guest->i16(at + 0x7au, spec.box[4]);
  if (!spec.text.empty()) {
    guest->u32(at + 0x9cu, pool->add(spec.text));
  }
}

void link(FakeGuest *guest, unsigned slot, int up, int down) {
  const std::uint32_t at = item_address(slot);
  guest->u32(at + 0x64u, up < 0 ? 0u : item_address(static_cast<unsigned>(up)));
  guest->u32(at + 0x68u,
             down < 0 ? 0u : item_address(static_cast<unsigned>(down)));
}

/* The gamevar registry: node 3 names "sfxvolume" with getter 0x00490010. */
void put_registry(FakeGuest *guest) {
  const std::uint32_t registry = rebased(0x007acad0u);
  const std::uint32_t pool0 = rebased(0x00a0a820u);
  guest->zero(registry, 0x5ac + 0x46 * 8);
  guest->zero(pool0, 4u + 0x2000u * 4u);
  guest->u32(pool0 + 4u + 0x5b3u * 4u, 0u);
  guest->text(pool0 + 0x8008u, "sfxvolume");
  guest->u32(registry + 0x1cu + 3u * 0x10u, 0x5b3u);
  guest->u32(registry + 0x5acu + 3u * 8u, 0x00490010u);
}

/*
 * An options-shaped menu. Slots are deliberately out of navigation order and
 * have a released hole at slot 2 whose array entry is stale.
 *   slot 0  label_accept    text, up 4, down 3 (loops to the top)
 *   slot 1  backdrop        model, enabled, no links
 *   slot 2  (released; stale pointer to slot 1)
 *   slot 3  label_effects   text, start active, focused, left/right cmds
 *   slot 4  label_subtitles text, up 5, down 0
 *   slot 5  label_hidden    text, hidden; up 3, down 4 (skipped by the step)
 *   slot 6  fx_vol          bar, never focus, getter of sfxvolume, fill 0.8
 *   slot 7  subtitles_val   binary showing "On"
 *   slot 8  help            text box
 */
FakeGuest build_options() {
  FakeGuest guest;
  Pool2 pool(&guest);
  guest.u32(rebased(0x008aff18u), kManager);
  guest.u32(rebased(0x008b13ecu), 0u);
  guest.u32(kManager + 0x86090u, kMenu);
  guest.zero(kMenu, 0x1800u);
  menu_vtable(&guest, kVtMenuOptions, kOptionsOnMouse);
  guest.text(kMenu + 0x0cu, "options");
  guest.u32(kMenu + 0x2f4u, pool.add("$MENU_BACK Back"));
  guest.u32(kMenu + 0x324u, item_address(3));
  guest.u32(kMenu + 0x18d8u, 1u);    /* the controls page */
  const std::uint32_t live = 0x1fbu; /* slots 0,1,3..8 */
  guest.u32(kMenu + 0x15f0u, live);
  guest.u32(kMenu + 0x1608u, 8u);
  for (unsigned slot = 0; slot < 9u; ++slot) {
    guest.u32(kMenu + 0x160cu + slot * 4u,
              slot == 2u ? item_address(1) : item_address(slot));
  }
  put_item(&guest, &pool, 0,
           {kVtText,
            "label_accept",
            "Accept",
            0x08u,
            "saveoptions",
            "",
            "",
            {120, 60, 80, 13, 6},
            0u});
  put_item(
      &guest, &pool, 1,
      {kVtModel, "backdrop", "", 0x08u, "", "", "", {0, 0, 512, 384, 0}, 0u});
  put_item(&guest, &pool, 3,
           {kVtText,
            "label_effects_volume",
            "Effects Volume",
            0x0bu,
            "",
            "setdecrement sfxvolume",
            "setincrement sfxvolume",
            {29, 254, 130, 13, 6},
            0u});
  put_item(&guest, &pool, 4,
           {kVtText,
            "label_subtitles",
            "Subtitles",
            0x08u,
            "setincrement subtitles",
            "",
            "",
            {29, 218, 130, 13, 6},
            0u});
  put_item(&guest, &pool, 5,
           {kVtText,
            "label_hidden",
            "Hidden",
            0x0cu,
            "x",
            "",
            "",
            {29, 236, 130, 13, 6},
            0u});
  put_item(&guest, &pool, 6,
           {kVtBar,
            "fx_vol",
            "",
            0x28u,
            "",
            "",
            "",
            {272, 31, 138, 8, 3},
            0x00490010u});
  guest.f32(item_address(6) + 0x40u, 0.8F);
  put_item(&guest, &pool, 7,
           {kVtBinary,
            "subtitles",
            "On",
            0x28u,
            "",
            "",
            "",
            {300, 218, 40, 13, 6},
            0x00490240u});
  put_item(
      &guest, &pool, 8,
      {kVtTextBox, "help", "", 0x28u, "", "", "", {10, 10, 400, 40, 20}, 0u});
  guest.u32(item_address(8) + 0xb0u, kTextBoxString);
  guest.text(kTextBoxString, std::string("Caf\xe9"));
  link(&guest, 3, 0, 5);
  link(&guest, 5, 3, 4);
  link(&guest, 4, 5, 0);
  link(&guest, 0, 4, 3);
  put_registry(&guest);
  return guest;
}

const x2::menu::MenuItem *find(const x2::menu::MenuSnapshot &menu,
                               const std::string &name) {
  for (const auto &item : menu.items) {
    if (item.name == name) {
      return &item;
    }
  }
  return nullptr;
}

std::vector<std::string> row_names(const x2::menu::MenuSnapshot &menu) {
  std::vector<std::string> names;
  for (const int row : menu.rows) {
    names.push_back(menu.items[static_cast<std::size_t>(row)].name);
  }
  return names;
}

void test_reads_the_options_menu() {
  const FakeGuest guest = build_options();
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::ok, "the menu reads");
  check(menu.name == "options", "the menu's name");
  check(menu.menu_class == "CMenuOptions", "the menu's class from its vtable");
  check(menu.on_mouse == kOptionsOnMouse,
        "the class's onMouse at its linked address");
  check(menu.desctext[0] == "$MENU_BACK Back", "the menu's desctext1");
  check(menu.items.size() == 8u,
        "the released slot is not an item, the stale pointer notwithstanding");

  const auto *effects = find(menu, "label_effects_volume");
  check(effects != nullptr, "the start row is read");
  if (effects == nullptr) {
    return;
  }
  check(effects->item_class == x2::menu::ItemClass::text, "a text item");
  check(effects->label == "Effects Volume", "its displayed text");
  check(effects->focused && effects->start_active(), "focused, start active");
  check(effects->has_left_right() && effects->use_command.empty(),
        "a left/right value row with no use command");
  check(effects->rect.left == 29 && effects->rect.right == 29 + 130 - 1 &&
            effects->rect.bottom == 254 + 3 &&
            effects->rect.top == 254 - 13 + 3 - 1,
        "the RECT CMenuItem::onMouse tests");

  const std::vector<std::string> expected = {"label_effects_volume",
                                             "label_subtitles", "label_accept"};
  check(row_names(menu) == expected,
        "rows in up/down order from the start row, the hidden row skipped");
  check(menu.focused >= 0 &&
            menu.items[static_cast<std::size_t>(menu.focused)].name ==
                "label_effects_volume",
        "the focused item");

  const auto *bar = find(menu, "fx_vol");
  check(bar != nullptr && bar->fill && *bar->fill > 0.79F && *bar->fill < 0.81F,
        "the bar's drawn level");
  check(effects->value_item >= 0 &&
            menu.items[static_cast<std::size_t>(effects->value_item)].name ==
                "fx_vol",
        "the volume row pairs with the bar showing its game variable");
  const auto *subtitles = find(menu, "label_subtitles");
  check(subtitles != nullptr && subtitles->value_item < 0,
        "a command naming no registered variable pairs with nothing");
  const auto *binary = find(menu, "subtitles");
  check(binary != nullptr && binary->label == "On",
        "a binary item shows its current text");
  const auto *help = find(menu, "help");
  check(help != nullptr && help->label == "Caf\xc3\xa9",
        "a text box's string, carried as UTF-8");
  const auto *hidden = find(menu, "label_hidden");
  check(hidden != nullptr && hidden->hidden() && !hidden->navigable,
        "a hidden item is not navigable");
}

void test_dynamic_text() {
  FakeGuest guest = build_options();
  const std::uint32_t at = item_address(4);
  guest.u32(at + 0xa0u, 3u);
  guest.text(rebased(0x008adab8u) + 3u * 0x20u, "Slot 1: Genosha");
  guest.u32(rebased(0x008add9cu), 1u << 3);
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::ok, "reads with dynamic");
  const auto *row = find(menu, "label_subtitles");
  check(row != nullptr && row->label == "Slot 1: Genosha",
        "a live dynamic_text buffer is the label");
  guest.u32(rebased(0x008add9cu), 0u);
  check(model.read(&menu) == x2::menu::ReadStatus::ok, "reads again");
  row = find(menu, "label_subtitles");
  check(row != nullptr && row->label.empty(),
        "a released dynamic_text slot reads as empty, as getText returns it");
}

void test_popup() {
  FakeGuest guest = build_options();
  constexpr std::uint32_t kPopup = 0x25000000u;
  guest.u32(rebased(0x008b13ecu), kPopup);
  guest.u32(kPopup + 0x403cu, 1u);
  const std::uint8_t hidden = 0u;
  const std::uint8_t shown = 1u;
  guest.put(kPopup + 0x18u + 0x155du, &hidden, 1u);
  guest.put(kPopup + 0x18u + 0x1560u + 0x155du, &shown, 1u);
  /* Page 1: two entries, the second selected and the first alone enabled. */
  constexpr std::uint32_t kPage = kPopup + 0x18u + 0x1560u;
  const std::int8_t counts[4] = {2, 2, 0, 1};
  guest.put(kPage + 0x1558u, counts, sizeof counts);
  guest.put(kPage, "Choose", 7u);
  guest.put(kPage + 8u * 0x80u, "Easy", 5u);
  guest.put(kPage + 9u * 0x80u, "Hard", 5u);
  guest.u32(kPage + 0x130cu, 1u);
  /* Its text box: a title line and a footer line, rects {top, bottom, left,
     right}. */
  constexpr std::uint32_t kTextBox = 0x26000000u;
  guest.u32(kPopup + 0x4050u, kTextBox);
  guest.u32(kTextBox + 0x21844u, 2u);
  const std::int32_t title[4] = {300, 290, 10, 200};
  guest.put(kTextBox + 0x43cu + 4u, title, sizeof title);
  guest.put(kTextBox + 0x43cu + 0x14u, "Choose", 7u);
  const std::int32_t back[4] = {40, 30, 20, 80};
  guest.put(kTextBox + 0x43cu + 0x214u + 4u, back, sizeof back);
  guest.put(kTextBox + 0x43cu + 0x214u + 0x14u, "$MENU_BACK Back", 16u);
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::ok && menu.popup_up,
        "the current popup's shown flag");
  check(menu.popup && menu.popup->title == "Choose", "the page's title");
  check(menu.popup && menu.popup->entries.size() == 2u &&
            menu.popup->entries[1] == "Hard" && menu.popup->selected == 1,
        "the shown page's entries and selection");
  check(menu.popup && menu.popup->enabled.size() == 2u &&
            menu.popup->enabled[0] && !menu.popup->enabled[1],
        "an entry's enabled bit");
  check(menu.popup && menu.popup->footers.size() == 1u &&
            menu.popup->footers[0].label == "$MENU_BACK Back" &&
            menu.popup->footers[0].rect.left == 20 &&
            menu.popup->footers[0].rect.top == 40 &&
            menu.popup->footers[0].rect.right == 80 &&
            menu.popup->footers[0].rect.bottom == 30,
        "only the text box's token lines, with the rect onMouse tests");
  guest.u32(kPopup + 0x403cu, 0xffffffffu);
  check(model.read(&menu) == x2::menu::ReadStatus::ok && !menu.popup_up,
        "an index outside 0..2 reads popup 0, as isUp does");
}

void test_no_menu_and_faults() {
  FakeGuest guest = build_options();
  guest.u32(kManager + 0x86090u, 0u);
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::no_menu, "no menu is up");
  guest.u32(rebased(0x008aff18u), 0u);
  check(model.read(&menu) == x2::menu::ReadStatus::no_manager,
        "no manager yet");

  FakeGuest broken = build_options();
  broken.u32(kMenu + 0x1608u, 176u);
  x2::menu::RetailMenuModel broken_model(broken, kImage);
  check(broken_model.read(&menu) == x2::menu::ReadStatus::unreadable,
        "a count past 175 is refused");
  check(broken_model.failed_address() == kMenu + 0x1608u,
        "naming the count's address");

  FakeGuest missing = build_options();
  missing.u32(kMenu + 0x160cu + 4u * 4u, 0x30000000u);
  x2::menu::RetailMenuModel missing_model(missing, kImage);
  check(missing_model.read(&menu) == x2::menu::ReadStatus::unreadable,
        "an unmapped item is a fault, not a shorter menu");
  check(missing_model.failed_address() == 0x30000000u, "naming the item");
}

constexpr std::uint32_t kVtListChars = 0x006a0cecu;
constexpr std::uint32_t kHeroTable = 0x26000000u;
constexpr std::uint32_t kHeroStats = 0x27000000u;

struct HeroSpec {
  const char *name;
  const char *display;
  std::uint8_t level;
  std::int16_t unlock_id;
  bool unlocked;
  /* 0 none, 1 alive, 2 dead. */
  int stats;
};

/* The character table: record n at table + 4 + n * 0x4f8, the unlock bits
   at 0x0072c530 + 0x1c0, and a mission (index 2) whose bonus of 2 levels
   names its hero in handle_str<0> as `bonus_hero`. */
void put_heroes(FakeGuest *guest, const std::vector<HeroSpec> &heroes,
                const char *bonus_hero) {
  guest->u32(rebased(0x0071770cu), kHeroTable);
  guest->zero(kHeroTable, 4u + 31u * 0x4f8u);
  guest->u32(kHeroTable + 0x9b20u, 0x1fu);
  const std::uint32_t unlocks = rebased(0x0072c530u) + 0x1c0u;
  guest->zero(unlocks, 0x28u);
  for (std::size_t n = 0; n < heroes.size(); ++n) {
    const HeroSpec &spec = heroes[n];
    const std::uint32_t record =
        kHeroTable + 4u + static_cast<std::uint32_t>(n) * 0x4f8u;
    guest->text(record + 0x150u, spec.name);
    guest->text(record + 0x170u, spec.display);
    guest->put(record + 0x1cu, &spec.level, 1u);
    guest->i16(record + 0x28eu, spec.unlock_id);
    if (spec.unlocked) {
      std::uint32_t word = 0;
      const std::uint32_t at =
          unlocks + static_cast<std::uint32_t>(spec.unlock_id >> 5) * 4u;
      read_back(*guest, at, &word);
      guest->u32(at, word | (1u << (spec.unlock_id & 31)));
    }
    if (spec.stats != 0) {
      const std::uint32_t stats =
          kHeroStats + static_cast<std::uint32_t>(n) * 0x40u;
      guest->zero(stats, 0x40u);
      guest->f32(stats + 0x28u, spec.stats == 2 ? -1.0e6F : 78.0F);
      const std::uint8_t flags = 1u;
      guest->put(stats + 0x34u, &flags, 1u);
      guest->u32(record + 0xc0u, stats);
    }
  }
  const std::uint8_t mission = bonus_hero != nullptr ? 2u : 0xffu;
  guest->put(rebased(0x00782728u), &mission, 1u);
  if (bonus_hero != nullptr) {
    const std::uint32_t pool0 = rebased(0x00a0a820u);
    guest->u32(pool0 + 4u + 0x5b4u * 4u, 0x10u);
    guest->text(pool0 + 0x8008u + 0x10u, bonus_hero);
    guest->u32(rebased(0x00784e48u) + 2u * 0x78u, 0x5b4u);
    guest->u32(rebased(0x00784e50u) + 2u * 0x78u, 2u);
  }
}

/* A team-shaped menu: the party as four char summaries, the second lit, in
   the detail mode the class keeps at menu+0x18d8, and the roster carousel
   over three heroes, Wolverine fallen and Deadpool locked. */
FakeGuest build_team(std::uint32_t mode) {
  FakeGuest guest;
  Pool2 pool(&guest);
  guest.u32(rebased(0x008aff18u), kManager);
  guest.u32(rebased(0x008b13ecu), 0u);
  guest.u32(kManager + 0x86090u, kMenu);
  guest.zero(kMenu, 0x1900u);
  menu_vtable(&guest, kVtMenuTeam, x2::menu::kMenuOnMouse);
  guest.text(kMenu + 0x0cu, "team");
  guest.u32(kMenu + 0x15f0u, 0x1fu);
  guest.u32(kMenu + 0x1608u, 5u);
  guest.u32(kMenu + 0x18d8u, mode);
  guest.u32(kMenu + 0x18e8u, 0xffffffffu);
  const char *heroes[] = {"Magneto", "Cyclops", "Phoenix", "Storm"};
  for (unsigned slot = 0; slot < 4u; ++slot) {
    guest.u32(kMenu + 0x160cu + slot * 4u, item_address(slot));
    put_item(&guest, &pool, slot,
             {kVtCharSummary,
              "char_summary0" + std::to_string(slot + 1u),
              heroes[slot],
              static_cast<std::uint8_t>(slot == 1u ? 0x29u : 0x28u),
              "",
              "",
              "",
              {364, static_cast<std::int16_t>(313 - 80 * slot), 116, 59, 0},
              0u});
  }
  const std::uint8_t masks = 1u;
  guest.put(item_address(3) + 0xbcu, &masks, 1u);
  guest.u32(kMenu + 0x160cu + 4u * 4u, item_address(4));
  put_item(&guest, &pool, 4,
           {kVtListChars,
            "roster_portrait01",
            "",
            0x01u,
            "",
            "",
            "",
            {41, 658, 58, 60, 0},
            0u});
  guest.i16(item_address(4) + 0xacu, 2);
  guest.u32(item_address(4) + 0xbcu, kListStore);
  guest.zero(kListStore, 0x88u);
  guest.u32(kListStore + 0x84u, 3u);
  const std::uint8_t ids[3] = {40u, 41u, 42u};
  guest.put(kListStore, ids, sizeof ids);
  const std::uint32_t records = rebased(0x008a83f4u);
  const char *roster[] = {"Wolverine", "sabretooth_hero", "Deadpool"};
  for (std::uint32_t i = 0; i < 3u; ++i) {
    guest.zero(records + ids[i] * 0x70u, 0x70u);
    guest.text(records + ids[i] * 0x70u, roster[i]);
  }
  put_registry(&guest);
  put_heroes(&guest,
             {{"default", "defaultman", 1, 0, true, 0},
              {"Magneto", "Magneto", 3, 9, true, 1},
              {"Cyclops", "Cyclops", 4, 3, true, 1},
              {"Phoenix", "Jean Grey", 2, 11, true, 1},
              {"Storm", "Storm", 5, 15, true, 1},
              {"Wolverine", "Wolverine", 7, 18, true, 2},
              {"sabretooth_hero", "Sabretooth", 3, 70, true, 1},
              {"Deadpool", "DeadPool", 1, 40, false, 1}},
             "SABRETOOTH_HERO");
  const std::uint32_t phoenix = kHeroTable + 4u + 3u * 0x4f8u + 0xc4u;
  guest.text(phoenix, "power5");
  guest.text(phoenix + 0x15u, "power2");
  guest.text(phoenix + 3u * 0x15u, "power9");
  return guest;
}

void test_team_menu() {
  const FakeGuest guest = build_team(0u);
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::ok, "the team menu reads");
  check(menu.menu_class == "CMenuTeam", "CMenuTeam from its vtable");
  check(menu.mode && *menu.mode == 0u, "the team's party mode");
  const auto *cyclops = find(menu, "char_summary02");
  check(cyclops != nullptr &&
            cyclops->item_class == x2::menu::ItemClass::char_summary &&
            cyclops->label == "Cyclops" &&
            (cyclops->flags & x2::menu::kItemFocusLit) != 0u,
        "a char summary's hero name and the lit selection");
  const auto *storm = find(menu, "char_summary04");
  check(storm != nullptr && (storm->flags & x2::menu::kItemFocusLit) == 0u,
        "an unselected hero is not lit");
  const auto *phoenix = find(menu, "char_summary03");
  check(phoenix != nullptr && phoenix->hero &&
            phoenix->hero->display_name == "Jean Grey" &&
            phoenix->hero->level == 2 && !phoenix->hero->fallen,
        "a summary's hero by the name the card draws, record+0x170");
  check(phoenix != nullptr && phoenix->hero &&
            phoenix->hero->power_slots[0] == "power5" &&
            phoenix->hero->power_slots[1] == "power2" &&
            phoenix->hero->power_slots[2].empty() &&
            phoenix->hero->power_slots[3] == "power9",
        "the powers a hero's four slots hold, record+0xc4 + i*0x15");
  check(phoenix != nullptr && !phoenix->masks_locked && storm != nullptr &&
            storm->masks_locked,
        "a summary masks locked names when its +0xbc bit 0 is set");
  const auto *roster = find(menu, "roster_portrait01");
  check(roster != nullptr && roster->list_box &&
            roster->list_box->selected == 2 &&
            roster->list_box->entries.size() == 3u &&
            roster->heroes.size() == 3u,
        "the roster carousel reads as a list box with a record per entry");
  if (roster != nullptr && roster->heroes.size() == 3u && roster->heroes[0] &&
      roster->heroes[1] && roster->heroes[2]) {
    check(roster->heroes[0]->fallen && roster->heroes[0]->level == 7 &&
              roster->heroes[0]->unlocked,
          "a hero whose stats are flagged and at no health is fallen");
    check(roster->heroes[1]->display_name == "Sabretooth" &&
              roster->heroes[1]->level == 5,
          "the active mission's hero gets its level bonus, names compared "
          "without case");
    check(!roster->heroes[2]->unlocked && !roster->heroes[2]->fallen,
          "a hero whose unlock bit is clear is locked");
  } else {
    check(false, "every roster entry has a character record");
  }

  const FakeGuest details = build_team(2u);
  x2::menu::RetailMenuModel details_model(details, kImage);
  check(details_model.read(&menu) == x2::menu::ReadStatus::ok && menu.mode &&
            *menu.mode == 2u,
        "a detail tab's mode");
  check(!menu.assigning_skill, "no skill being assigned at -1");
  FakeGuest assigning = build_team(3u);
  assigning.u32(kMenu + 0x18e8u, 2u);
  x2::menu::RetailMenuModel assigning_model(assigning, kImage);
  check(assigning_model.read(&menu) == x2::menu::ReadStatus::ok &&
            menu.assigning_skill == 2,
        "the skill entry being assigned to a power slot, menu+0x18e8");

  const FakeGuest options = build_options();
  x2::menu::RetailMenuModel options_model(options, kImage);
  check(options_model.read(&menu) == x2::menu::ReadStatus::ok && menu.mode &&
            *menu.mode == 1u && !menu.assigning_skill,
        "Options' page, menu+0x18d8, and no skill being assigned");
}

/* A shop-shaped menu: one list box of three entries drawn from the shared
   record table, the second selected, the window scrolled by one. */
FakeGuest build_list_menu(std::uint32_t entries, std::uint32_t menu_class,
                          std::uint32_t list_vtable) {
  FakeGuest guest;
  Pool2 pool(&guest);
  guest.u32(rebased(0x008aff18u), kManager);
  guest.u32(rebased(0x008b13ecu), 0u);
  guest.u32(kManager + 0x86090u, kMenu);
  guest.zero(kMenu, 0x1900u);
  menu_vtable(&guest, menu_class, x2::menu::kMenuOnMouse);
  guest.text(kMenu + 0x0cu, "shop");
  guest.u32(kMenu + 0x15f0u, 0x01u);
  guest.u32(kMenu + 0x1608u, 1u);
  guest.u32(kMenu + 0x160cu, item_address(0));
  guest.u32(kMenu + 0x324u, item_address(0));
  put_item(&guest, &pool, 0,
           {list_vtable,
            "list",
            "",
            0x0bu,
            "",
            "",
            "",
            {215, 329, 268, 185, 97},
            0u});
  const std::uint32_t at = item_address(0);
  guest.i16(at + 0xacu, 1);
  guest.u32(at + 0xbcu, kListStore);
  guest.i16(at + 0xd8u, 1);
  const std::uint8_t rows = 23u;
  guest.put(at + 0xdbu, &rows, 1u);
  guest.u32(at + 0xe0u, 8u);
  guest.zero(kListStore, 0x88u);
  guest.u32(kListStore + 0x84u, entries);
  const std::uint8_t ids[3] = {26u, 27u, 0xffu};
  guest.put(kListStore, ids, sizeof ids);
  const std::uint32_t records = rebased(0x008a83f4u);
  guest.zero(records + 26u * 0x70u, 0x70u);
  guest.text(records + 26u * 0x70u, "Magneto: Level Advance");
  guest.zero(records + 27u * 0x70u, 0x70u);
  guest.text(records + 27u * 0x70u, "Med Kit\t3\tof 9");
  guest.zero(records + 0xffu * 0x70u, 0x70u);
  guest.put(records + 0xffu * 0x70u,
            "An entry name long enough that the getter cuts it at 63 bytes "
            "and no further",
            0x40u);
  put_registry(&guest);
  return guest;
}

FakeGuest build_shop(std::uint32_t entries) {
  return build_list_menu(entries, kVtMenuShop, kVtListBox);
}

void test_shop_list_box() {
  const FakeGuest guest = build_shop(3u);
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::ok, "the shop reads");
  check(menu.menu_class == "CMenuShop", "CMenuShop from its vtable");
  const auto *list = find(menu, "list");
  check(list != nullptr && list->list_box.has_value(),
        "a list box carries its entries");
  if (list == nullptr || !list->list_box) {
    return;
  }
  const x2::menu::ListBoxState &box = *list->list_box;
  check(box.entries.size() == 3u, "one entry per record id");
  check(box.entries.size() == 3u &&
            box.entries[0] == "Magneto: Level Advance" &&
            box.entries[1] == "Med Kit",
        "an entry's text, cut at its first tab");
  check(box.columns.size() == 3u && box.columns[0].empty() &&
            box.columns[1] == std::vector<std::string>{"3", "of 9"} &&
            box.value(1) == "3 of 9" && box.value(0).empty(),
        "an entry's further columns split at its tabs, and as one line");
  check(box.entries.size() == 3u && box.entries[2].size() == 63u,
        "an entry's text is at most what the getter copies");
  check(box.selected == 1 && box.top == 1, "the selection and window top");
  check(box.visible_rows == 23 && box.row_height == 8, "the window's rows");
  check(box.hit.bottom == 329 && box.hit.top == 143 && box.hit.left == 215 &&
            box.hit.right == 482,
        "the list's own hit box has no half-depth lift");
  check(list->rect.bottom == 377, "while the item's base box keeps it");

  const FakeGuest options = build_options();
  x2::menu::RetailMenuModel options_model(options, kImage);
  check(options_model.read(&menu) == x2::menu::ReadStatus::ok &&
            find(menu, "label_accept") != nullptr &&
            !find(menu, "label_accept")->list_box,
        "a text item has no list");

  const FakeGuest overflow = build_shop(0x85u);
  x2::menu::RetailMenuModel overflow_model(overflow, kImage);
  check(overflow_model.read(&menu) == x2::menu::ReadStatus::unreadable &&
            overflow_model.failed_address() == kListStore + 0x84u,
        "a count past the store is a fault naming the count");
}

void test_codex_list() {
  FakeGuest guest = build_list_menu(3u, kVtMenuCodex, kVtListCodex);
  guest.u32(kMenu + 0x18d8u, 1u);
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::ok, "the codex reads");
  check(menu.menu_class == "CMenuCodex", "CMenuCodex from its vtable");
  check(menu.mode && *menu.mode == 1u, "the codex's description mode");
  const auto *list = find(menu, "list");
  check(list != nullptr && list->list_box &&
            list->list_box->entries.size() == 3u &&
            list->list_box->entries[0] == "Magneto: Level Advance" &&
            list->list_box->selected == 1,
        "a ListCodex reads as the list box it extends");
}

void test_skill_list() {
  FakeGuest guest = build_list_menu(3u, kVtMenuTeam, kVtSkills);
  guest.u32(kMenu + 0x18d8u, 3u);
  const std::uint32_t records = rebased(0x008a83f4u);
  guest.text(records + 27u * 0x70u,
             "Polarized Shield\t~42Boost~~\t\xd9\xd8\xd7");
  x2::menu::RetailMenuModel model(guest, kImage);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::ok, "the skills tab reads");
  const auto *list = find(menu, "list");
  check(list != nullptr && list->item_class == x2::menu::ItemClass::skills &&
            list->list_box && list->list_box->columns.size() == 3u &&
            list->list_box->entries[1] == "Polarized Shield" &&
            list->list_box->columns[1] ==
                std::vector<std::string>{"~42Boost~~",
                                         "\xc3\x99\xc3\x98\xc3\x97"},
        "a CMenuItemSkills reads as the list box it extends, rank glyphs "
        "and all");
}

void test_linked_base_is_not_read() {
  const FakeGuest guest = build_options();
  x2::menu::RetailMenuModel model(guest, kLinked);
  x2::menu::MenuSnapshot menu;
  check(model.read(&menu) == x2::menu::ReadStatus::unreadable,
        "the manager is read through the mapped base only");
}

} // namespace

int main() {
  test_reads_the_options_menu();
  test_dynamic_text();
  test_popup();
  test_no_menu_and_faults();
  test_linked_base_is_not_read();
  test_team_menu();
  test_shop_list_box();
  test_codex_list();
  test_skill_list();
  std::printf("%d/%d check(s) passed\n", checks - failures, checks);
  return failures == 0 ? 0 : 1;
}
