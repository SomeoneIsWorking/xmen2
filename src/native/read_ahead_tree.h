#pragma once

#include "host_files.h"
#include "package_files.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x2::native {

/*
 * A tree whose every open is a slow question to another process, asked ahead.
 *
 * Android's document provider takes 15 to 30 ms to open one file, and answers
 * several at once. The game opens its files one after another, half of them
 * more than once. So for the length of a load this
 *   - keeps every file the game opened to read, ready for its next open;
 *   - remembers what the load opened and listed, in a small file by the load's
 *     name, and asks for the same on threads of its own at the next load of
 *     that name, before the game gets there.
 *   - reads each package the game opens (package_files.h) and asks for what it
 *     names, which serves the first load of a name too.
 * A record is only a guess at what comes: what is not in it is asked for as
 * the game opens it. Outside a load every call goes straight through.
 */
class ReadAheadTree final : public HostFileTree {
public:
  explicit ReadAheadTree(std::unique_ptr<HostFileTree> inner);
  ~ReadAheadTree() override;
  ReadAheadTree(const ReadAheadTree &) = delete;
  ReadAheadTree &operator=(const ReadAheadTree &) = delete;

  /* Where the records are kept: a directory of the host's own. */
  void keep_records_in(const std::string &directory);
  /* A load of this name starts; the one before it, if any, has ended. */
  void load_begin(const std::string &name);
  void load_end();

  /* The descriptor is the caller's alone, and the file is not kept. */
  int open(const std::string &relative, int flags) override;
  /* The file is kept: the caller says `closing` before and `closed` after it
     closes the descriptor, and it is ready for the next open. */
  int open_kept(const std::string &relative, int flags);
  std::string closing(int descriptor);
  void closed(const std::string &relative);
  int stat(const std::string &relative, struct stat *out) override;
  int list(const std::string &relative,
           std::vector<std::string> &names) override;
  int make_directory(const std::string &relative) override;
  int remove(const std::string &relative, bool directory) override;
  int replace(const std::string &from, const std::string &to) override;

  struct Counts {
    unsigned asked_ahead = 0; /* by the threads */
    unsigned ready = 0;       /* opens answered without asking */
    unsigned asked = 0;       /* opens the game waited for in full */
  };
  Counts counts() const;

private:
  enum class State : std::uint8_t { Asking, Ready, Lent };
  struct File {
    State state = State::Asking;
    int descriptor = -1;
  };
  struct Wish {
    enum class Kind : std::uint8_t { File, Directory, Package };
    Kind kind;
    std::string path;
    int package = -1; /* the package's descriptor, ours to close */
  };

  void work();
  void ask_for_file(const std::string &path);
  void ask_for_package(const Wish &wish);
  void look_into(const std::string &relative, int descriptor);
  void stop_threads();
  void forget(const std::string &relative);
  int answer(const std::string &relative, int flags, bool keep);
  int lend(const std::string &relative, File &file);
  void note(Wish::Kind kind, const std::string &relative);
  static char line_kind(Wish::Kind kind);
  std::string record_path() const;
  void read_record();
  void write_record() const;

  std::unique_ptr<HostFileTree> inner_;
  PackageFiles packages_;
  std::string directory_;
  std::string name_;

  mutable std::mutex lock_;
  std::condition_variable answered_;
  std::condition_variable wished_;
  bool loading_ = false;
  std::map<std::string, File> files_;
  std::unordered_map<int, std::string> lent_;
  std::deque<Wish> wishes_;
  std::vector<Wish> opened_;
  std::unordered_set<std::string> noted_;
  std::unordered_set<std::string> asked_;
  std::vector<std::thread> threads_;
  Counts counts_;
};

} // namespace x2::native
