/* A friend's mod arrives whole over a way that loses, delays and repeats
   datagrams, goes on after a break, and nothing a stranger names can lead out
   of the mod's folder or into the game's program. */
#include "mod_download.hpp"
#include "mod_library.hpp"
#include "mod_manifest.hpp"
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

bool accepted(const char *place, std::uint64_t size = 5u) {
  return mods::read_manifest(mods::write_manifest({{place, size, {}}}))
      .has_value();
}

void a_strangers_words_are_checked() {
  CHECK(accepted("files/data/talents/a.engb"));
  CHECK(!accepted("files/../data/a.engb") && !accepted("/data/a.engb"));
  CHECK(!accepted("files/data/../../../a.engb"));
  CHECK(!accepted("files/data\\..\\..\\a.engb"));
  CHECK(!accepted("files/c:/data/a.engb") && !accepted("off"));
  CHECK(!accepted("files/data/xmen2.exe") && !accepted("files/dinput8.dll"));
  CHECK(!accepted("files/data/a.igb", UINT64_MAX));
  mods::Bytes cut = mods::write_manifest({{"files/data/a.igb", 5u, {}}});
  cut.pop_back();
  CHECK(!mods::read_manifest(cut));

  const auto set = mods::read_set(
      mods::write_set({{"../..\\Cable\x01 \xed\xa0\x80", {}, 9u, 10u, true}}));
  CHECK(set &&
        set->front().name.find_first_of("/\\\x01\xed") == std::string::npos);
  CHECK(set->front().name.find("Cable") != std::string::npos);
  CHECK(mods::mod_folder_name("Cable v3.9 \xc3\xa9") == "Cable v3.9 \xc3\xa9");
}

} // namespace

int main(int argc, char **argv) {
  CHECK(argc == 2);
  const fs::path root = argv[1];
  fs::remove_all(root);
  a_mod_goes_from_one_library_to_another(root);
  a_download_keeps_up_with_the_way(root);
  a_wrong_file_is_not_taken(root);
  a_strangers_words_are_checked();
  std::printf("mod_share: ok\n");
}
