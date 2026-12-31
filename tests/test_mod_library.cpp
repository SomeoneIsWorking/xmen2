/* A downloaded mod becomes files the game opens and a hero in its list, and
   one that cannot be used is refused without touching what is there. */
#include "added_hero.hpp"
#include "hero_entries.hpp"
#include "mod_layout.hpp"
#include "mod_library.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
using namespace x2::mods;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

static std::string content(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

static Node hero(const char *name) { return {"stats", {{"name", name}}, {}}; }

static void a_download_is_ready_to_play(const fs::path &root,
                                        const fs::path &archive) {
  ModLibrary library(root);
  std::string why;
  const auto name = library.add(archive, why);
  CHECK(name && *name == "hero mod" && why.empty());
  LoadedMods loaded = library.load();
  /* The bonus look is not the one in play, and the game's folders are found in
     any letters. */
  CHECK(loaded.files.size() == 2u);
  CHECK(content(loaded.files.at("actors/9901.igb")) == "look one");
  CHECK(content(loaded.files.at("data/talents/tester.engb")) == "powers");
  CHECK(loaded.heroes.size() == 1u);
  CHECK(loaded.heroes[0].get("charactername") == "Test Er");
  CHECK(loaded.heroes[0].children.size() == 1u);

  CHECK(library.set_on(*name, false) && library.load().empty());
  CHECK(library.set_on(*name, true) && !library.load().empty());

  CHECK(library.remove(*name) && library.list().empty());
  library.prepare();
  CHECK(!fs::exists(root / *name));
}

static void a_bad_file_leaves_the_mod_alone(const fs::path &root,
                                            const fs::path &archive) {
  ModLibrary library(root);
  std::string why;
  CHECK(library.add(archive, why));
  const fs::path broken = root.parent_path() / "hero_mod.7z";
  const std::string whole = content(archive);
  std::ofstream(broken, std::ios::binary) << whole.substr(0, 100);
  CHECK(!library.add(broken, why) && !why.empty());
  std::ofstream(broken, std::ios::binary) << "Rar!\x1a\x07";
  CHECK(!library.add(broken, why) && why.find("RAR") != std::string::npos);
  CHECK(library.load().files.size() == 2u);
}

static void a_mod_put_in_the_folder_is_taken_in(const fs::path &root,
                                                const fs::path &archive) {
  fs::create_directories(root);
  fs::copy_file(archive, root / "hero_mod.7z");
  ModLibrary library(root);
  library.prepare();
  CHECK(library.list().size() == 1u);
  /* openSU finds the folder by the archive's name. */
  CHECK(library.list()[0].name == "hero_mod");
  CHECK(library.list()[0].archive == "hero_mod.7z");
  /* A newer one takes its place, and stays off. */
  CHECK(library.set_on("hero_mod", false));
  std::string why;
  CHECK(library.unpack(library.archives().at(0), why));
  CHECK(library.list().size() == 1u && !library.list()[0].on);
  CHECK(library.remove("hero_mod"));
  library.prepare();
  library.prepare();
  CHECK(library.list().empty() && library.archives().empty());

  /* One an earlier release unpacked is not there twice. */
  CHECK(library.add(archive, why) == "hero mod");
  fs::copy_file(archive, root / "hero_mod.7z");
  library.prepare();
  CHECK(library.list().size() == 1u);
}

static void put(const fs::path &file, const std::string &text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}
static void put_hero(const fs::path &mod, const std::string &name,
                     const std::string &skin) {
  put(mod / "Actors" / (skin + "01.igb"), name);
  put(mod / "Readme" / "herostat.txt",
      "stats {\nname = " + name + " ;\nskin = " + skin + "01 ;\n}\n");
}

/* A folder with many unpacked mods in it, one right in it, one deeper than the
   others and one in two versions: each hero comes with the files of the hero's
   own mod. */
static void a_folder_of_mods_brings_every_heros_files(const fs::path &root) {
  const fs::path folder = root.parent_path() / "My heroes";
  put_hero(folder, "Moon", "71");
  put_hero(folder / "Sun mod", "Sun", "72");
  put_hero(folder / "Star" / "Star v2" / "Star", "Star", "73");
  put_hero(folder / "Star old", "Star", "74");
  put(folder / "Sun mod" / "Extra" / "Actors" / "7201.igb", "other look");
  ModLibrary library(root);
  std::string why;
  CHECK(library.add(folder, why) && why.empty());
  const LoadedMods loaded = library.load();
  CHECK(loaded.heroes.size() == 3u && loaded.files.size() == 3u);
  for (const Node &one : loaded.heroes) {
    const std::string file = "actors/" + std::string(*one.get("skin")) + ".igb";
    CHECK(content(loaded.files.at(file)) == *one.get("name"));
  }
}

/* Unpacked by hand into the library's own folder. */
static void a_folder_put_there_by_hand_is_taken_in(const fs::path &root) {
  put_hero(root / "Moon mod" / "Moon", "Moon", "71");
  put(root / "Moon mod" / "Bonus" / "wallpaper.jpg", "picture");
  put(root / "Holiday" / "beach.jpg", "picture");
  ModLibrary library(root);
  library.prepare();
  const auto mods = library.list();
  CHECK(mods.size() == 1u && mods[0].name == "Moon mod" && mods[0].on);
  const LoadedMods loaded = library.load();
  CHECK(loaded.heroes.size() == 1u && loaded.files.size() == 1u);
  CHECK(content(loaded.files.at("actors/7101.igb")) == "Moon");
  CHECK(content(root / "Moon mod" / "Bonus" / "wallpaper.jpg") == "picture");
  CHECK(content(root / "Holiday" / "beach.jpg") == "picture");
}

static void a_hero_without_a_model_is_left_out() {
  const auto one = [](const char *name, const char *skin) {
    return Node{"stats",
                {{"name", name},
                 {"skin", skin},
                 {"characteranims", "71_Moon"},
                 {"skin_aoa", "02"},
                 {"skin_70s", "03"}},
                {}};
  };
  const HeroesWithFiles out = heroes_with_files(
      {one("Moon", "7101"), one("Sun", "7201")}, [](const std::string &place) {
        return place == "actors/7101.igb" || place == "actors/71_moon.igb" ||
               place == "actors/7102.igb";
      });
  CHECK(out.heroes.size() == 1u && out.heroes[0].get("name") == "Moon");
  CHECK(out.heroes[0].get("skin_aoa") && !out.heroes[0].get("skin_70s"));
  CHECK((out.lacking == std::vector<std::string>{"Sun (actors/7201.igb)"}));
}

static void what_cannot_work_is_refused() {
  CHECK(!lay_out_mod({"Mod/XMen2.exe", "Mod/Data/a.xmlb"}).refused.empty());
  CHECK(!lay_out_mod({"1101.igb"}).refused.empty());
  CHECK(!lay_out_mod({"Data/../../../a"}).refused.empty());
  CHECK(
      !lay_out_mod({"Red/Actors/1.igb", "Blue/actors/1.igb"}).refused.empty());
  CHECK(lay_out_mod({"Look/Actors/1.igb", "Face/hud/1.igb"}).files.size() ==
        2u);
}

/* The numbers are what an older save, one played on with Cable in it, and a
   save of his own held. */
static void an_older_save_gives_no_hero_the_stand_ins_numbers() {
  const HeroNumbers own{16u, 16u, 16u, 20u};
  CHECK(hero_in_save({1u, 1u, 1u, 1u}, own, 1u, 1u) == HeroInSave::StandIn);
  CHECK(hero_in_save({1u, 1u, 1u, 1u}, own, 1u, 16u) ==
        HeroInSave::StandInsPlayed);
  CHECK(hero_in_save({4u, 3u, 4u, 14u}, own, 7u, 16u) ==
        HeroInSave::StandInsPlayed);
  CHECK((from_own_numbers({4u, 3u, 4u, 17u}, own) ==
         HeroNumbers{19u, 18u, 19u, 36u}));
  CHECK(hero_in_save(own, own, 1u, 3u) == HeroInSave::Own);
  CHECK(hero_in_save({19u, 18u, 19u, 36u}, own, 7u, 16u) == HeroInSave::Own);
  /* Another mod's hero was there. */
  CHECK(hero_in_save({24u, 16u, 20u, 8u}, own, 3u, 16u) == HeroInSave::Own);
}

/* Saves name the heroes by their place in the list. */
static void nobody_moves_in_the_list() {
  Node list{"characters", {}, {hero("default"), hero("Bishop"), hero("Toad")}};
  const HeroesPlaced placed =
      place_heroes(list, {hero("Cable"), hero("toad"), hero("Beast")});
  CHECK(list.children.size() == 3u);
  CHECK(list.children[0].get("name") == "Cable");
  CHECK(list.children[1].get("name") == "Bishop");
  CHECK(list.children[2].get("name") == "toad");
  CHECK((placed.at == std::vector<std::size_t>{0u, 2u}));
  CHECK(placed.added == 0u);
  CHECK(placed.more.size() == 1u && placed.more[0].get("name") == "Beast");
  CHECK(placed.left_out.empty());

  /* A mod's own longer list keeps its first 21 where they are, and who comes
     too late is named. */
  Node longer{"characters", {}, std::vector<Node>(21u, hero("Bishop"))};
  longer.children.push_back(hero("Havok"));
  std::vector<Node> many{hero("havok")};
  for (std::size_t i = 0; i < kMostMoreHeroes; ++i) {
    many.push_back(hero(("New" + std::to_string(i)).c_str()));
  }
  const HeroesPlaced all = place_heroes(longer, many);
  CHECK(longer.children.size() == 21u);
  CHECK(all.more.size() == kMostMoreHeroes);
  CHECK(all.more[0].get("name") == "havok");
  CHECK((all.left_out == std::vector<std::string>{"New19"}));
}

int main(int argc, char **argv) {
  CHECK(argc == 3);
  const fs::path work = argv[1];
  const fs::path archive = fs::path(argv[2]) / "hero_mod.7z";
  fs::remove_all(work);
  fs::create_directories(work);
  a_download_is_ready_to_play(work / "one", archive);
  a_bad_file_leaves_the_mod_alone(work / "two", archive);
  a_mod_put_in_the_folder_is_taken_in(work / "three", archive);
  a_folder_of_mods_brings_every_heros_files(work / "four" / "mods");
  a_folder_put_there_by_hand_is_taken_in(work / "five" / "mods");
  a_hero_without_a_model_is_left_out();
  what_cannot_work_is_refused();
  nobody_moves_in_the_list();
  an_older_save_gives_no_hero_the_stand_ins_numbers();
  std::puts("test_mod_library: passed");
}
