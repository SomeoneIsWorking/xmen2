#include "hero_entries.hpp"

#include "mod_layout.hpp"

#include <algorithm>
#include <utility>

namespace x2::mods {
namespace {

constexpr std::string_view kStandIn = "default";

std::string_view trimmed(std::string_view text) {
  constexpr std::string_view kSpace = " \t\r\n";
  const std::size_t from = text.find_first_not_of(kSpace);
  return from == std::string_view::npos
             ? std::string_view()
             : text.substr(from, text.find_last_not_of(kSpace) - from + 1u);
}

std::string name_of(const Node &hero) {
  return small_letters(hero.get("name").value_or(""));
}

} // namespace

std::vector<Node> hero_entries(std::string_view text) {
  std::vector<Node> found;
  std::vector<Node> open;
  while (!text.empty()) {
    const std::size_t end = std::min(text.find('\n'), text.size());
    std::string_view line = trimmed(text.substr(0, end));
    text.remove_prefix(std::min(end + 1u, text.size()));
    if (line.ends_with('{')) {
      const std::string_view name = trimmed(line.substr(0, line.size() - 1u));
      if (!open.empty() || small_letters(name) == "stats") {
        open.push_back({std::string(name), {}, {}});
      }
    } else if (open.empty()) {
      continue;
    } else if (line.starts_with('}')) {
      Node done = std::move(open.back());
      open.pop_back();
      if (!open.empty()) {
        open.back().children.push_back(std::move(done));
      } else if (!name_of(done).empty()) {
        found.push_back(std::move(done));
      }
    } else if (const std::size_t at = line.find('=');
               at != std::string_view::npos) {
      std::string_view value = trimmed(line.substr(at + 1u));
      if (value.ends_with(';')) {
        value = trimmed(value.substr(0, value.size() - 1u));
      }
      open.back().attrs.emplace_back(trimmed(line.substr(0, at)), value);
    }
  }
  return found;
}

HeroesWithFiles heroes_with_files(std::vector<Node> heroes,
                                  const FileThere &there) {
  constexpr std::string_view kCostume = "skin_";
  const auto model = [](const std::string &name) {
    return "actors/" + small_letters(name) + ".igb";
  };
  HeroesWithFiles out;
  for (Node &hero : heroes) {
    const std::string skin(hero.get("skin").value_or(""));
    std::string file = model(skin);
    if (there(file)) {
      file = model(std::string(hero.get("characteranims").value_or("")));
    }
    if (!there(file)) {
      out.lacking.push_back(
          std::string(hero.get("charactername").value_or(*hero.get("name"))) +
          " (" + file + ")");
      continue;
    }
    /* "skin_aoa = 02" of 1801 is 1802. */
    const std::string number =
        skin.substr(0, skin.size() - std::min<std::size_t>(skin.size(), 2u));
    std::erase_if(hero.attrs, [&](const auto &attr) {
      return attr.first.starts_with(kCostume) &&
             !there(model(number + attr.second));
    });
    out.heroes.push_back(std::move(hero));
  }
  return out;
}

HeroesPlaced place_heroes(Node &list, const std::vector<Node> &heroes) {
  HeroesPlaced placed;
  const auto place_of = [&](std::string_view name) {
    return std::ranges::find(list.children, name, name_of);
  };
  const auto behind = [&placed](const Node &hero) {
    const auto same = std::ranges::find(placed.more, name_of(hero), name_of);
    if (same != placed.more.end()) {
      *same = hero;
    } else if (placed.more.size() < kMostMoreHeroes) {
      placed.more.push_back(hero);
    } else {
      placed.left_out.emplace_back(
          hero.get("charactername").value_or(*hero.get("name")));
    }
  };
  /* A mod may bring a longer list of its own. */
  while (list.children.size() > kGameHeroes) {
    placed.more.insert(placed.more.begin(), std::move(list.children.back()));
    list.children.pop_back();
  }
  while (placed.more.size() > kMostMoreHeroes) {
    placed.left_out.push_back(name_of(placed.more.back()));
    placed.more.pop_back();
  }
  for (const Node &hero : heroes) {
    auto at = place_of(name_of(hero));
    if (at == list.children.end()) {
      at = place_of(kStandIn);
      if (at != list.children.end()) {
        placed.added = static_cast<std::size_t>(at - list.children.begin());
      }
    }
    if (at == list.children.end()) {
      behind(hero);
      continue;
    }
    *at = hero;
    placed.at.push_back(static_cast<std::size_t>(at - list.children.begin()));
  }
  return placed;
}

} // namespace x2::mods
