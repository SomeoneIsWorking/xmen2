/* ReadAheadTree over a tree on disk that counts what it is asked. */
#include "read_ahead_tree.h"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
using x2::native::ReadAheadTree;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);     \
      std::exit(1);                                                            \
    }                                                                          \
  } while (0)

namespace {

class SlowTree final : public x2::native::HostFileTree {
public:
  explicit SlowTree(fs::path root) : root_(std::move(root)) {}

  int open(const std::string &relative, int flags) override {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    {
      const std::lock_guard<std::mutex> hold(lock_);
      opens_[relative]++;
    }
    const int descriptor = ::open((root_ / relative).c_str(), flags, 0644);
    return descriptor < 0 ? -errno : descriptor;
  }
  int stat(const std::string &relative, struct stat *out) override {
    return ::stat((root_ / relative).c_str(), out) ? -errno : 0;
  }
  int list(const std::string &relative,
           std::vector<std::string> &names) override {
    listings++;
    for (const auto &entry : fs::directory_iterator(root_ / relative))
      names.push_back(entry.path().filename().string());
    return 0;
  }
  int make_directory(const std::string &) override { return -EACCES; }
  int remove(const std::string &relative, bool) override {
    return ::unlink((root_ / relative).c_str()) ? -errno : 0;
  }
  int replace(const std::string &from, const std::string &to) override {
    return ::rename((root_ / from).c_str(), (root_ / to).c_str()) ? -errno : 0;
  }
  int opens(const std::string &relative) {
    const std::lock_guard<std::mutex> hold(lock_);
    return opens_[relative];
  }

  std::atomic<int> listings{0};

private:
  fs::path root_;
  std::mutex lock_;
  std::map<std::string, int> opens_;
};

void write(const fs::path &path, const char *text) {
  std::ofstream(path) << text;
}

std::string contents(int descriptor) {
  char bytes[64];
  const ssize_t count = ::read(descriptor, bytes, sizeof bytes);
  CHECK(count >= 0);
  return {bytes, static_cast<size_t>(count)};
}

/* Opens, reads and closes as the game's fopen and fclose do. */
std::string read_once(ReadAheadTree &tree, const char *relative) {
  const int descriptor = tree.open_kept(relative, O_RDONLY);
  CHECK(descriptor >= 0);
  std::string text = contents(descriptor);
  const std::string kept = tree.closing(descriptor);
  ::close(descriptor);
  tree.closed(kept);
  return text;
}

struct Case {
  Case() {
    char pattern[] = "/tmp/x2-read-ahead-XXXXXX";
    CHECK(::mkdtemp(pattern));
    root = pattern;
    fs::create_directories(root / "game/data");
    write(root / "game/a", "first");
    write(root / "game/b", "second");
    auto inner = std::make_unique<SlowTree>(root / "game");
    slow = inner.get();
    tree = std::make_unique<ReadAheadTree>(std::move(inner));
    tree->keep_records_in((root / "loads").string());
  }
  ~Case() {
    tree.reset();
    fs::remove_all(root);
  }
  Case(const Case &) = delete;
  Case &operator=(const Case &) = delete;

  fs::path root;
  SlowTree *slow = nullptr;
  std::unique_ptr<ReadAheadTree> tree;
};

void a_file_opened_again_in_a_load_is_ready() {
  Case c;
  c.tree->load_begin("start");
  CHECK(read_once(*c.tree, "a") == "first");
  CHECK(read_once(*c.tree, "a") == "first");
  CHECK(c.slow->opens("a") == 1);
  /* An owned descriptor starts at the file's start too. */
  const int owned = c.tree->open("a", O_RDONLY);
  CHECK(contents(owned) == "first");
  ::close(owned);
  CHECK(c.slow->opens("a") == 1);
  c.tree->load_end();
  CHECK(read_once(*c.tree, "a") == "first");
  CHECK(c.slow->opens("a") == 2);
}

void two_readers_have_their_own_positions() {
  Case c;
  c.tree->load_begin("start");
  const int one = c.tree->open_kept("a", O_RDONLY);
  const int two = c.tree->open_kept("a", O_RDONLY);
  CHECK(contents(one) == "first");
  CHECK(contents(two) == "first");
  ::close(one);
  ::close(two);
}

void the_next_load_of_a_name_is_asked_ahead() {
  Case c;
  c.tree->load_begin("act1/insect/insect2");
  std::vector<std::string> names;
  CHECK(c.tree->list("data", names) == 0);
  (void)read_once(*c.tree, "a");
  (void)read_once(*c.tree, "b");
  CHECK(c.tree->open_kept("missing", O_RDONLY) == -ENOENT);
  CHECK(c.tree->counts().asked_ahead == 0);

  c.tree->load_begin("act1/insect/insect2");
  CHECK(read_once(*c.tree, "b") == "second");
  CHECK(read_once(*c.tree, "a") == "first");
  while (c.slow->listings < 2)
    std::this_thread::yield();
  /* Once per load each, whoever asked. */
  CHECK(c.slow->opens("a") == 2);
  CHECK(c.slow->opens("b") == 2);
  CHECK(c.slow->opens("missing") == 1);

  c.tree->load_begin("another");
  CHECK(c.tree->counts().asked_ahead == 0);
}

/* The package names a model whole and an effect without its folder, in other
   letters than the disk's; "filename" is a word of the package's own. */
void a_package_is_read_for_the_first_load() {
  Case c;
  const fs::path game = c.root / "game";
  fs::create_directories(game / "Packages/Generated/maps");
  fs::create_directories(game / "Models/Common");
  fs::create_directories(game / "Effects/Char");
  write(game / "Models/Common/Door.IGB", "door");
  write(game / "Models/Common/Door_b.IGB", "other");
  write(game / "Effects/Char/Glow.XMLB", "glow");
  constexpr char kPackage[] = "\x01\x02\0filename\0models/common/door\0"
                              "effect\0char/glow\0";
  std::ofstream(game / "Packages/Generated/maps/one.PKGB", std::ios::binary)
      .write(kPackage, sizeof kPackage - 1);

  c.tree->load_begin("level");
  CHECK(read_once(*c.tree, "Packages/Generated/maps/one.PKGB").size() ==
        sizeof kPackage - 1);
  while (c.tree->counts().asked_ahead < 2)
    std::this_thread::yield();
  CHECK(read_once(*c.tree, "Models/Common/Door.IGB") == "door");
  CHECK(read_once(*c.tree, "Effects/Char/Glow.XMLB") == "glow");
  CHECK(c.slow->opens("Models/Common/Door.IGB") == 1);
  CHECK(c.slow->opens("Effects/Char/Glow.XMLB") == 1);
  CHECK(c.slow->opens("Models/Common/Door_b.IGB") == 0);
  c.tree->load_end();
}

void a_file_written_or_replaced_is_read_anew() {
  Case c;
  c.tree->load_begin("start");
  CHECK(read_once(*c.tree, "a") == "first");
  CHECK(c.tree->replace("b", "a") == 0);
  CHECK(read_once(*c.tree, "a") == "second");
  const int written = c.tree->open_kept("a", O_WRONLY | O_CREAT | O_TRUNC);
  CHECK(::write(written, "third", 5) == 5);
  ::close(written);
  CHECK(read_once(*c.tree, "a") == "third");
  CHECK(c.tree->remove("a", false) == 0);
  CHECK(c.tree->open_kept("a", O_RDONLY) == -ENOENT);
}

void a_file_open_across_the_end_stays_the_games() {
  Case c;
  c.tree->load_begin("start");
  const int held = c.tree->open_kept("a", O_RDONLY);
  c.tree->load_begin("level");
  CHECK(contents(held) == "first");
  const std::string kept = c.tree->closing(held);
  ::close(held);
  c.tree->closed(kept);
  CHECK(read_once(*c.tree, "a") == "first");
}

} // namespace

int main() {
  a_file_opened_again_in_a_load_is_ready();
  two_readers_have_their_own_positions();
  the_next_load_of_a_name_is_asked_ahead();
  a_package_is_read_for_the_first_load();
  a_file_written_or_replaced_is_read_anew();
  a_file_open_across_the_end_stays_the_games();
  std::puts("read ahead: ok");
}
