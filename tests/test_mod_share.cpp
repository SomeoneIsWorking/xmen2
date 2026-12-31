/* A friend's mod arrives whole over a way that loses, delays and repeats
   datagrams, goes on after a break, and nothing a stranger names can lead out
   of the mod's folder or into the game's program. */
#include "mod_download.hpp"
#include "mod_library.hpp"
#include "mod_manifest.hpp"
#include "mod_request.hpp"
#include "mod_share_protocol.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <random>

namespace fs = std::filesystem;
using namespace x2;

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      std::fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

namespace {

void write(const fs::path &path, const mods::Bytes &bytes) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary)
      .write(reinterpret_cast<const char *>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
}

mods::Bytes read(const fs::path &path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

mods::Bytes noise(std::size_t size, unsigned seed) {
  std::mt19937 next(seed);
  mods::Bytes bytes(size);
  for (std::uint8_t &byte : bytes) {
    byte = static_cast<std::uint8_t>(next());
  }
  return bytes;
}

/* The way between two copies: 40 ms each way, one datagram in ten lost, one in
   twenty twice, and every one read as it was written. */
class Way {
public:
  void send(double now, const net::mod_share::Message &message) {
    if (next_() % 10u == 0u) {
      return;
    }
    const auto bytes = net::mod_share::encode(message);
    CHECK(bytes.size() <= net::mod_share::kMaxDatagramBytes);
    on_the_way_.emplace(now + 0.04 + (next_() % 100u) * 1e-4, bytes);
    if (next_() % 20u == 0u) {
      on_the_way_.emplace(now + 0.09, bytes);
    }
  }
  template <typename Take> void arrive(double now, Take &&take) {
    while (!on_the_way_.empty() && on_the_way_.begin()->first <= now) {
      const auto message = net::mod_share::decode(on_the_way_.begin()->second);
      CHECK(message);
      take(*message);
      on_the_way_.erase(on_the_way_.begin());
    }
  }

private:
  std::multimap<double, mods::Bytes> on_the_way_;
  std::mt19937 next_{7u};
};

/* Runs until the download is complete or gives up, or `until` bytes came; the
   seconds it took. */
double run(net::ModDownload &download,
           const std::map<mods::Digest, mods::Bytes> &has,
           std::uint64_t until = UINT64_MAX) {
  Way there;
  Way back;
  double now = 0.0;
  for (; !download.complete() && download.failure().empty() &&
         download.bytes() < until;
       now += 0.002) {
    for (const auto &get : download.due(now)) {
      there.send(now, get);
    }
    there.arrive(now, [&](const net::mod_share::Message &message) {
      const auto &get = std::get<net::mod_share::Get>(message);
      const auto at = has.find(get.what);
      if (at == has.end()) {
        back.send(now, net::mod_share::Gone{get.what});
        return;
      }
      const mods::Bytes &all = at->second;
      const std::size_t end =
          std::min(all.size(), static_cast<std::size_t>(get.at) +
                                   net::mod_share::kPieceBytes);
      back.send(now, net::mod_share::Piece{
                         get.what,
                         get.at,
                         {all.begin() + static_cast<std::ptrdiff_t>(get.at),
                          all.begin() + static_cast<std::ptrdiff_t>(end)}});
    });
    back.arrive(now, [&](const net::mod_share::Message &message) {
      if (const auto *piece = std::get_if<net::mod_share::Piece>(&message)) {
        download.came(*piece, now);
      } else {
        download.gone(std::get<net::mod_share::Gone>(message).what);
      }
    });
    CHECK(now < 600.0);
  }
  return now;
}

void a_mod_goes_from_one_library_to_another(const fs::path &root) {
  const fs::path unpacked = root / "Two Looks";
  write(unpacked / "Actors/9901.igb", noise(700'000, 1u));
  write(unpacked / "Data/talents/tester.engb", noise(1024, 2u));
  write(unpacked / "Data/talents/empty.engb", {});
  write(unpacked / "Textures/a.igb", noise(300'025, 3u));
  mods::ModLibrary owner(root / "owner");
  std::string why;
  const auto name = owner.add(unpacked, why);
  CHECK(name);
  const auto manifest = owner.manifest(*name);
  CHECK(manifest && manifest->size() == 4u);

  std::map<mods::Digest, mods::Bytes> has;
  std::vector<net::Wanted> wanted;
  for (const auto &file : *manifest) {
    has[file.digest] = read(root / "owner" / *name / file.place);
    wanted.push_back({file.digest, file.size});
  }
  const fs::path things = root / "things";
  {
    net::ModDownload broken_off(things, wanted);
    run(broken_off, has, 850'000u);
    CHECK(!broken_off.complete() && broken_off.failure().empty());
  }
  net::ModDownload download(things, wanted);
  /* The picture was whole when it broke off. */
  CHECK(download.bytes() >= 700'000u && download.total() == 1'001'049u);
  run(download, has);
  CHECK(download.complete());

  mods::ModLibrary friends(root / "friend");
  const auto taken = friends.take(*manifest, *name, "Ro", things, why);
  CHECK(taken == name && friends.manifest(*taken) == manifest);
  CHECK(friends.list().front().from == "Ro" && !friends.list().front().on);
  CHECK(friends.load().empty() && friends.load({*taken}).files.size() == 4u);
  /* Another mod of that name stays as it is. */
  CHECK(friends.take(*manifest, *name, "Ro", things, why) == *name + " 2");

  const std::vector<mods::Manifest> here{*manifest};
  CHECK(mods::played_with(here) != mods::played_with({}));
}

void a_download_keeps_up_with_the_way(const fs::path &root) {
  const mods::Bytes big = noise(4'000'000, 4u);
  const mods::Digest what = mods::digest_of(big);
  net::ModDownload download(root / "big", {{what, big.size()}});
  const double took = run(download, {{what, big}});
  CHECK(download.complete() &&
        read(net::ModDownload::place(root / "big", what)) == big);
  /* One piece a round would take five minutes. */
  CHECK(took < 60.0);
}

void a_wrong_file_is_not_taken(const fs::path &root) {
  const mods::Bytes promised = noise(5000, 5u);
  const mods::Digest what = mods::digest_of(promised);
  net::ModDownload other(root / "wrong", {{what, promised.size()}});
  run(other, {{what, noise(5000, 6u)}});
  CHECK(!other.failure().empty() &&
        !fs::exists(net::ModDownload::place(root / "wrong", what)));
  net::ModDownload none(root / "none", {{what, promised.size()}});
  run(none, {});
  CHECK(!none.failure().empty());
}

bool accepted(const std::string &place, std::uint64_t size = 5u) {
  return mods::read_manifest(mods::write_manifest({{place, size, {}}}))
      .has_value();
}

void only_the_games_formats_are_taken(const fs::path &root) {
  for (const char *good :
       {"actors/a.igb", "data/talents/a.engb", "data/a.xmlb", "maps/a.chrb",
        "maps/a.navb", "maps/a.boyb", "packages/a.pkgb", "sounds/a.zss",
        "sounds/a.zsm", "texs/a.png", "movies/a.sfd", "automaps/a.zam"}) {
    CHECK(accepted(std::string("files/") + good));
  }
  for (const char *bad :
       {"data/a.exe", "data/a.dll", "data/a.so", "data/a.so.1", "data/a.asi",
        "scripts/a.py", "data/a.pyc", "data/a.bat", "data/a.cmd", "data/a.ps1",
        "data/a.sh", "data/a.lnk", "data/a.desktop", "data/a", "data/igb",
        "data/a.igb.exe", "data/a.txt", "data/a.7z"}) {
    CHECK(!accepted(std::string("files/") + bad));
  }
  /* A program under a picture's name. */
  int number = 0;
  for (const char *start : {"MZ\x90",
                            "\x7f"
                            "ELF",
                            "#!/bin/sh"}) {
    const std::string text(start);
    const mods::Bytes bytes(text.begin(), text.end());
    const mods::Digest what = mods::digest_of(bytes);
    const fs::path folder = root / ("program" + std::to_string(++number));
    write(net::ModDownload::place(folder / "things", what), bytes);
    mods::ModLibrary library(folder / "mods");
    std::string why;
    CHECK(!library.take({{"files/actors/a.igb", bytes.size(), what}}, "Mod",
                        "Ro", folder / "things", why));
    CHECK(!why.empty() && library.list().empty());
    CHECK(!fs::exists(folder / "mods") || fs::is_empty(folder / "mods"));
  }
}

void no_name_leads_out_of_the_mods_folder() {
  for (const char *bad : {"files/../data/a.igb",
                          "/data/a.igb",
                          "files//data/a.igb",
                          "files/data/../../../a.igb",
                          "files/data\\..\\..\\a.igb",
                          "files/data/./a.igb",
                          "files/c:/data/a.igb",
                          "files/data/a.igb:b.igb",
                          "../files/data/a.igb",
                          "off",
                          "from",
                          "files/data/con.igb",
                          "files/data/nul/a.igb",
                          "files/data/com1.x.igb",
                          "files/data/lpt9 .igb",
                          "files/data/aux.igb",
                          "files/data./a.igb",
                          "files/data/b /a.igb",
                          "files/data/a\n.igb",
                          "files/data/\xc3\xa9.igb",
                          "files/data/A.igb"}) {
    CHECK(!accepted(bad));
  }
  CHECK(!accepted("files/data/" + std::string(300u, 'a') + ".igb"));
  CHECK(accepted("files/data/console.igb") && accepted("files/data/com.igb"));

  const auto set = mods::read_set(mods::write_set(
      {{"../..\\Cable\x01 $%n~05\xed\xa0\x80", {}, 9u, 10u, true}}));
  CHECK(set &&
        set->front().name.find_first_of("/\\\x01\xed$%~") == std::string::npos);
  CHECK(set->front().name.find("Cable") != std::string::npos);
  CHECK(mods::mod_folder_name("Cable v3.9 \xc3\xa9") == "Cable v3.9 \xc3\xa9");
  CHECK(mods::mod_folder_name("..") == "Mod");
  CHECK(mods::mod_folder_name(".friend") == "friend");
  for (const char *device : {"CON", "nul.7z", "Com1", "LPT3.x"}) {
    CHECK(mods::mod_folder_name(device) == std::string("Mod ") + device);
  }
}

void count_and_size_have_a_limit(const fs::path &root) {
  CHECK(!accepted("files/data/a.igb", UINT64_MAX));
  CHECK(!accepted("files/data/a.igb", mods::kLargestModBytes));
  mods::Manifest many;
  for (std::size_t i = 0; i <= mods::kMostModFiles; ++i) {
    many.push_back(
        {"files/data/" + std::to_string(100'000u + i) + ".igb", 1u, {}});
  }
  CHECK(!mods::read_manifest(mods::write_manifest(many)));
  many.pop_back();
  CHECK(mods::read_manifest(mods::write_manifest(many)));

  /* All mods together, not each for itself. */
  const std::uint64_t most = mods::kLargestModBytes;
  CHECK(mods::read_set(mods::write_set({{"a", {}, 9u, most, true}})));
  CHECK(!mods::read_set(
      mods::write_set({{"a", {}, 9u, most, true}, {"b", {}, 9u, 1u, true}})));
  const mods::SharedMod mod{"a", {}, 9u, mods::kMostModFiles, true};
  const std::vector<mods::Manifest> one{many};
  const std::vector<mods::Manifest> two{many, many};
  CHECK(net::mod_request::files({mod}, one));
  CHECK(!net::mod_request::files({mod, mod}, two));
  /* More than the question said. */
  const mods::SharedMod small{"a", {}, 9u, 10u, true};
  CHECK(!net::mod_request::files({small}, one));

  /* While receiving: nothing past a file's promised size, and nothing that
     was not asked for, reaches the disk. */
  const mods::Bytes promised = noise(100u, 8u);
  const mods::Digest what = mods::digest_of(promised);
  const fs::path folder = root / "limit";
  net::ModDownload download(folder, {{what, promised.size()}});
  (void)download.due(0.0);
  download.came({what, 0u, noise(net::mod_share::kPieceBytes, 9u)}, 0.1);
  download.came({what, net::mod_share::kPieceBytes, noise(100u, 9u)}, 0.1);
  download.came({mods::digest_of({}), 0u, noise(100u, 9u)}, 0.1);
  CHECK(download.bytes() == 0u && fs::is_empty(folder));
  download.came({what, 0u, promised}, 0.2);
  CHECK(download.complete() && download.bytes() == 100u);
}

void what_the_player_has_stays(const fs::path &root) {
  const fs::path game = root / "player";
  const mods::Bytes own = noise(500u, 10u);
  const mods::Bytes save = noise(600u, 11u);
  write(root / "source" / "Cable" / "Actors/9901.igb", own);
  write(game / "saves/a.save", save);
  mods::ModLibrary library(game / "mods");
  std::string why;
  CHECK(library.add(root / "source" / "Cable", why) == "Cable");

  const mods::Bytes other = noise(700u, 12u);
  const mods::Digest what = mods::digest_of(other);
  write(net::ModDownload::place(root / "theirs", what), other);
  const mods::Manifest manifest{{"files/actors/9901.igb", other.size(), what}};
  for (const char *name : {"Cable", "Cable", "../saves", "Cable/files"}) {
    CHECK(library.take(manifest, name, "Ro", root / "theirs", why));
  }
  CHECK(read(game / "mods/Cable/files/actors/9901.igb") == own);
  CHECK(read(game / "saves/a.save") == save);
  CHECK(std::distance(fs::directory_iterator(game / "saves"), {}) == 1);
  CHECK(std::distance(fs::directory_iterator(game), {}) == 2);
  CHECK(library.list().size() == 5u);
  /* Only the player's own is played, until a friend's game asks for more. */
  CHECK(library.load().names == std::vector<std::string>{"Cable"});
}

void nothing_is_fetched_without_a_yes() {
  namespace request = net::mod_request;
  constexpr std::uint64_t kMega = 1024u * 1024u;
  const mods::ModSet missing{{"Cable Mod", {1u}, 9u, 6u * kMega, true},
                             {"New Suits", {2u}, 9u, 3u * kMega, true}};
  const std::string text = request::question("Rogue", missing);
  for (const char *said : {"Rogue", "Cable Mod", "New Suits", "(9 MB)"}) {
    CHECK(text.find(said) != std::string::npos);
  }
  for (const int answer : {-1, 1, 2, 255}) {
    CHECK(request::lists(missing, answer).empty());
  }
  CHECK(request::kAnswers[request::kYes] == "Copy and join");
  CHECK(request::lists(missing, request::kYes).size() == 2u);
  /* The longest names a stranger can give still fit the game's popup. */
  const mods::SharedMod longest{
      std::string(mods::kLongestModName, 'x'), {}, 9u, 1u, true};
  CHECK(request::question(std::string(32u, 'y'), mods::ModSet(64u, longest))
            .size() < 1024u);
}

void a_strangers_words_are_checked() {
  mods::Bytes cut = mods::write_manifest({{"files/data/a.igb", 5u, {}}});
  cut.pop_back();
  CHECK(!mods::read_manifest(cut));
}

} // namespace

int main(int argc, char **argv) {
  CHECK(argc == 2);
  const fs::path root = argv[1];
  fs::remove_all(root);
  a_mod_goes_from_one_library_to_another(root);
  a_download_keeps_up_with_the_way(root);
  a_wrong_file_is_not_taken(root);
  only_the_games_formats_are_taken(root);
  no_name_leads_out_of_the_mods_folder();
  count_and_size_have_a_limit(root);
  what_the_player_has_stays(root);
  nothing_is_fetched_without_a_yes();
  a_strangers_words_are_checked();
  std::printf("mod_share: ok\n");
}
