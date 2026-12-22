#ifndef X2_RETAIL_MENU_MODEL_HPP
#define X2_RETAIL_MENU_MODEL_HPP

#include "guest_image_reader.hpp"
#include "retail_hero_table.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/*
 * The active retail CMenu read out of guest memory as plain data: its items,
 * their displayed text, flags and hit boxes, and the rows in the order the
 * game's own up/down navigation visits them. Every field and its evidence is
 * in external/xmen2-decomp/docs/notes/menus.md. Checked reads only, no guest
 * call, no lock, so it is safe from any host thread.
 */
namespace x2::menu {

/* The item classes the factory FUN_005bf220 builds, named from RTTI. */
enum class ItemClass : std::uint8_t {
  unknown,
  item,
  text,
  text_box,
  model,
  actor_model,
  effect,
  bar,
  binary,
  list,
  list_box,
  list_codex,
  list_items,
  list_cycle,
  list_chars,
  char_summary,
  skills,
};

const char *item_class_name(ItemClass item_class);
/* The class of the item whose vtable is `vtable` in the image at
   `image_base`. */
ItemClass classify_item(std::uint32_t vtable, std::uint32_t image_base);
/* The name of the menu class whose vtable is `vtable`, or "unknown". */
const char *classify_menu(std::uint32_t vtable, std::uint32_t image_base);

/* The RECT CMenuItem::onMouse (FUN_005bc1b0) tests, in scene units. */
struct SceneRect {
  int left = 0;
  int top = 0;
  int right = 0;
  int bottom = 0;
};

/* The RECT from an item's box fields (+0x70 left, +0x72 top, +0x74 width,
   +0x76 height, +0x7a local top): the box lifted by half its local top. */
SceneRect item_hit_rect(int left, int top, int width, int height,
                        int local_top);

/* menu+0x2f4: the menu's desctext1..5 prompts, handle_str<2> handles
   (FUN_005bc6d0 called from CMenu::parse, FUN_005ad830). */
inline constexpr std::uint32_t kMenuDesctext = 0x2f4u;
/* menu+0x324: the focused item. */
inline constexpr std::uint32_t kMenuFocus = 0x324u;
/* menu+0x18d8: the page a paged menu shows (CMenuPDA's rows or icons,
   CMenuOptions' settings or controls, CMenuTeam's party or a hero). */
inline constexpr std::uint32_t kMenuPage = 0x18d8u;

/* item+0x54. */
inline constexpr std::uint8_t kItemFocusLit = 0x01u;
inline constexpr std::uint8_t kItemStartActive = 0x02u;
inline constexpr std::uint8_t kItemHidden = 0x04u;
inline constexpr std::uint8_t kItemEnabled = 0x08u;
inline constexpr std::uint8_t kItemNavigationSkip = 0x10u;
inline constexpr std::uint8_t kItemNeverFocus = 0x20u;

/* A CMenuItemListBox's entries and the window it shows them through. */
struct ListBoxState {
  /* What the box's entry getter (0x005c23c0) returns: the entry record's
     text up to its first tab. */
  std::vector<std::string> entries;
  /* Each entry's further columns: the record's text after its first tab,
     split at the tabs; none for a one-column entry. */
  std::vector<std::vector<std::string>> columns;
  /* First entry in the window, item+0xd8. */
  int top = 0;
  /* item+0xac; -1 when none. */
  int selected = -1;
  /* Rows the window holds, item+0xdb. */
  int visible_rows = 0;
  /* item+0xe0, in scene units. */
  int row_height = 0;
  /* An entry's further columns as one line, single spaces between. */
  std::string value(std::size_t entry) const {
    std::string out;
    if (entry >= columns.size()) {
      return out;
    }
    for (const std::string &column : columns[entry]) {
      if (!out.empty()) {
        out.push_back(' ');
      }
      out += column;
    }
    return out;
  }
  /* The box the list's own onMouse (0x005c0e10) tests, without the base
     class's half-depth lift. Row k spans `row_height` down from
     bottom - k * row_height. */
  SceneRect hit;
};

struct MenuItem {
  std::uint32_t address = 0;
  unsigned slot = 0;
  ItemClass item_class = ItemClass::unknown;
  std::string name;
  /* What CMenuItemText::getText (or the text box's) returns, as UTF-8. Raw:
     style escapes such as "~05" and prompt tokens such as "$MENU_BACK" are the
     game's own. */
  std::string label;
  std::string use_command;
  std::string left_command;
  std::string right_command;
  SceneRect rect;
  std::uint8_t flags = 0;
  bool focused = false;
  /* CMenuItem::nextInDirection's test (0x005bccd0): enabled, neither hidden
     nor flag 0x10. */
  bool navigable = false;
  /* CMenuItemBar's drawn level, item+0x40. */
  std::optional<float> fill;
  /* A list box's entries; set for ItemClass::list_box, list_codex,
     list_chars and skills. */
  std::optional<ListBoxState> list_box;
  /* A hero card's record, found by its label (CMenuItemCharSummary). */
  std::optional<native::HeroRecord> hero;
  /* CMenuItemCharSummary+0xbc bit 0: the card masks a locked hero's name. */
  bool masks_locked = false;
  /* A CMenuItemListChars' records, one per entry; nullopt for an entry the
     character table lacks. */
  std::vector<std::optional<native::HeroRecord>> heroes;
  /* The item showing the game variable this row's command changes. */
  int value_item = -1;
  int link_left = -1;
  int link_right = -1;
  int link_up = -1;
  int link_down = -1;

  bool enabled() const { return (flags & kItemEnabled) != 0u; }
  bool hidden() const { return (flags & kItemHidden) != 0u; }
  bool never_focus() const { return (flags & kItemNeverFocus) != 0u; }
  bool start_active() const { return (flags & kItemStartActive) != 0u; }
  bool has_left_right() const {
    return !left_command.empty() || !right_command.empty();
  }
};

/* CMenu::onMouse: focuses the hit item and never steps one. */
inline constexpr std::uint32_t kMenuOnMouse = 0x005ae0a0u;

/* A footer of the CPopupDialog's text box: its label, `$MENU_` token
   included, and the box its onMouse hit-tests, in the scene plane. */
struct PopupFooter {
  std::string label;
  SceneRect rect;
};

/* The shown CPopupDialog page (external/xmen2-decomp/docs/notes/menus.md, "The
 * popup"). */
struct PopupSnapshot {
  /* The page's title; a message popup's whole message. */
  std::string title;
  std::vector<std::string> entries;
  /* Per entry: its bit at page+0x130c, clear for one the game greys and
     refuses (Hard before the game is beaten). */
  std::vector<bool> enabled;
  int first_shown = 0;
  int visible = 0;
  int selected = -1;
  std::vector<PopupFooter> footers;
};

/* What CMenuImageViewer shows: the review mode it pages through (-1 for
   none, which hides Previous and Next) and the image's name. */
struct ViewerSnapshot {
  int review_mode = -1;
  std::string image;
};

struct MenuSnapshot {
  std::uint32_t address = 0;
  std::string name;
  std::string menu_class;
  /* The class's onMouse (vtable +0x80) at its preferred address. */
  std::uint32_t on_mouse = 0;
  /* The menu's own desctext1..5 attributes (menu+0x2f4). */
  std::array<std::string, 5> desctext;
  /* Live items, in name-slot order. */
  std::vector<MenuItem> items;
  /* Indices into `items`, in up/down navigation order. */
  std::vector<int> rows;
  int focused = -1;
  /* A CPopupDialog is shown; it takes the pointer before any menu does. */
  bool popup_up = false;
  /* Its page, while popup_up. */
  std::optional<PopupSnapshot> popup;
  /* The class's own screen state, for the classes that keep one. CMenuTeam:
     0 the party, 1 the roster, 2..6 a hero's detail tabs. CMenuShop: bit 0
     set for the stash. CMenuCodex: 1 while the description is shown. */
  std::optional<std::uint32_t> mode;
  /* CMenuTeam's skill list entry being assigned to a power slot
     (menu+0x18e8); nullopt when none. */
  std::optional<int> assigning_skill;
  /* CMenuImageViewer's image, while it is the active menu. */
  std::optional<ViewerSnapshot> viewer;
};

enum class ReadStatus : std::uint8_t {
  ok,
  no_manager,
  no_menu,
  unreadable,
};

const char *read_status_name(ReadStatus status);

class RetailMenuModel {
public:
  /* `image_base` is where XMen2.exe is mapped. */
  RetailMenuModel(const native::GuestMemoryView &memory,
                  std::uint32_t image_base);

  ReadStatus read(MenuSnapshot *out);
  /* The same read for the CMenu at `menu`, active or not; popup_up is left
     unset. */
  ReadStatus read_menu(std::uint32_t menu, MenuSnapshot *out);

  /* The name of the item at `item`. */
  bool read_item_name(std::uint32_t item, std::string *out);

  /* The guest address the last unreadable read failed at. */
  std::uint32_t failed_address() const { return reader_.failed_address(); }

private:
  bool read_popup(bool *up, std::optional<PopupSnapshot> *page);
  bool registry_getter(const std::string &name, std::uint32_t *getter);
  bool read_item(std::uint32_t address, unsigned slot, MenuItem *out,
                 std::array<std::uint32_t, 4> *links, std::uint32_t *getter);
  bool read_label(const std::uint8_t *header, ItemClass item_class,
                  std::string *out);
  bool read_list_box(std::uint32_t address, const std::uint8_t *header,
                     ListBoxState *out);
  int step(const MenuSnapshot &menu, int from, int direction) const;
  void order_rows(MenuSnapshot *menu) const;
  void order_chain(MenuSnapshot *menu, int anchor) const;
  bool pair_values(MenuSnapshot *menu,
                   const std::vector<std::uint32_t> &getters);
  bool attach_heroes(MenuSnapshot *menu);

  native::GuestImageReader reader_;
};

/* The running game's menu, through LiveGuestMemory. */
ReadStatus read_live_menu(MenuSnapshot *out, std::uint32_t *failed_address);
/* The running game's item at `item`'s name; "" when it cannot be read. */
std::string read_live_item_name(std::uint32_t item);

} // namespace x2::menu

#endif
