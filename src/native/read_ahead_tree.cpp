#include "read_ahead_tree.h"

#include "platform_posix.h"
#include "x2_log.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace x2::native {
namespace {

/* The provider's answers per second stop growing here: 160 opens took 4.7 s on
   one thread, 1.0 s on four and 0.8 s on eight (BKY-W09, 2026-12-24). */
constexpr unsigned kThreads = 6;
/* Files held open at once. A load opens some 500, and an old Android lets a
   process have 1024 descriptors. */
constexpr size_t kMostFiles = 600;
constexpr size_t kMostLines = 1500;

bool only_reads(int flags) { return (flags & (O_ACCMODE | O_CREAT)) == 0; }

/* A record's lines are 'F' or 'D' and a path of the tree. */
constexpr char kFileLine = 'F';
constexpr char kDirectoryLine = 'D';

} // namespace

ReadAheadTree::ReadAheadTree(std::unique_ptr<HostFileTree> inner)
    : inner_(std::move(inner)) {}

ReadAheadTree::~ReadAheadTree() { load_end(); }

void ReadAheadTree::keep_records_in(const std::string &directory) {
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  if (error) {
    x2_log_error("read ahead: no records, \"%s\": %s\n", directory.c_str(),
                 error.message().c_str());
    return;
  }
  directory_ = directory;
}

void ReadAheadTree::load_begin(const std::string &name) {
  load_end();
  name_ = name;
  {
    const std::lock_guard<std::mutex> hold(lock_);
    loading_ = true;
    counts_ = {};
  }
  read_record();
  for (unsigned i = 0; i < kThreads; i++)
    threads_.emplace_back([this] { work(); });
}

void ReadAheadTree::load_end() {
  {
    const std::lock_guard<std::mutex> hold(lock_);
    if (!loading_)
      return;
    loading_ = false;
    for (const Wish &wish : wishes_)
      if (wish.package >= 0)
        ::close(wish.package);
    wishes_.clear();
  }
  wished_.notify_all();
  stop_threads();
  write_record();
  const std::lock_guard<std::mutex> hold(lock_);
  for (auto file = files_.begin(); file != files_.end();) {
    /* One the game still has goes when the game closes it. */
    if (file->second.state == State::Ready)
      ::close(file->second.descriptor);
    file = file->second.state == State::Ready ? files_.erase(file)
                                              : std::next(file);
  }
  opened_.clear();
  noted_.clear();
  asked_.clear();
  x2_log_info("read ahead: %s: %u file(s) asked for ahead, %u open(s) found "
              "theirs ready, %u waited.\n",
              name_.c_str(), counts_.asked_ahead, counts_.ready, counts_.asked);
}

void ReadAheadTree::stop_threads() {
  for (std::thread &thread : threads_)
    thread.join();
  threads_.clear();
}

void ReadAheadTree::work() {
  std::unique_lock<std::mutex> hold(lock_);
  for (;;) {
    wished_.wait(hold, [&] { return !loading_ || !wishes_.empty(); });
    if (!loading_)
      return;
    const Wish wish = std::move(wishes_.front());
    wishes_.pop_front();
    hold.unlock();
    switch (wish.kind) {
    case Wish::Kind::File:
      ask_for_file(wish.path);
      break;
    case Wish::Kind::Directory: {
      /* The backend keeps the listing. */
      std::vector<std::string> names;
      (void)inner_->list(wish.path, names);
      break;
    }
    case Wish::Kind::Package:
      ask_for_package(wish);
      break;
    }
    hold.lock();
  }
}

void ReadAheadTree::ask_for_file(const std::string &path) {
  {
    const std::lock_guard<std::mutex> hold(lock_);
    /* Once a load: what the game took for its own is not wanted again. */
    if (!loading_ || files_.size() >= kMostFiles ||
        !asked_.insert(path).second || !files_.try_emplace(path).second)
      return;
  }
  const int descriptor = inner_->open(path, O_RDONLY);
  {
    const std::lock_guard<std::mutex> hold(lock_);
    counts_.asked_ahead++;
    if (descriptor < 0)
      files_.erase(path);
    else
      files_[path] = {State::Ready, descriptor};
  }
  answered_.notify_all();
}

void ReadAheadTree::ask_for_package(const Wish &wish) {
  std::string bytes;
  std::array<char, 16384> part;
  ssize_t count;
  while ((count = pread(wish.package, part.data(), part.size(),
                        static_cast<off_t>(bytes.size()))) > 0)
    bytes.append(part.data(), static_cast<size_t>(count));
  ::close(wish.package);
  for (const std::string &name : PackageFiles::names(bytes)) {
    std::vector<std::string> files = packages_.find(*inner_, wish.path, name);
    if (files.empty())
      continue;
    {
      const std::lock_guard<std::mutex> hold(lock_);
      if (!loading_)
        return;
      for (std::string &file : files)
        wishes_.push_back({Wish::Kind::File, std::move(file)});
    }
    wished_.notify_all();
  }
}

/* The game has opened `relative`: a package is read on a thread, once. */
void ReadAheadTree::look_into(const std::string &relative, int descriptor) {
  if (!PackageFiles::is_package(relative) ||
      !asked_.insert("package " + relative).second)
    return;
  const int package = ::dup(descriptor);
  if (package < 0)
    return;
  wishes_.push_front({Wish::Kind::Package, relative, package});
  wished_.notify_all();
}

/* A second descriptor for the game, so that its close leaves ours. The two
   share a position, which is why a file is lent once at a time. */
int ReadAheadTree::lend(const std::string &relative, File &file) {
  if (::lseek(file.descriptor, 0, SEEK_SET) != 0)
    return -errno;
  const int descriptor = ::dup(file.descriptor);
  if (descriptor < 0)
    return -errno;
  file.state = State::Lent;
  lent_[descriptor] = relative;
  return descriptor;
}

int ReadAheadTree::open(const std::string &relative, int flags) {
  return answer(relative, flags, false);
}

int ReadAheadTree::open_kept(const std::string &relative, int flags) {
  return answer(relative, flags, true);
}

int ReadAheadTree::answer(const std::string &relative, int flags, bool keep) {
  if (!only_reads(flags)) {
    forget(relative);
    return inner_->open(relative, flags);
  }
  std::unique_lock<std::mutex> hold(lock_);
  if (!loading_) {
    hold.unlock();
    return inner_->open(relative, flags);
  }
  answered_.wait(hold, [&] {
    const auto file = files_.find(relative);
    return file == files_.end() || file->second.state != State::Asking;
  });
  const auto known = files_.find(relative);
  if (known != files_.end() && known->second.state == State::Ready) {
    counts_.ready++;
    note(Wish::Kind::File, relative);
    look_into(relative, known->second.descriptor);
    if (keep)
      return lend(relative, known->second);
    const int descriptor = known->second.descriptor;
    if (::lseek(descriptor, 0, SEEK_SET) != 0)
      return -errno;
    files_.erase(known);
    return descriptor;
  }
  counts_.asked++;
  const bool ours = keep && known == files_.end() && files_.size() < kMostFiles;
  if (ours)
    files_[relative] = {};
  hold.unlock();
  const int descriptor = inner_->open(relative, flags);
  hold.lock();
  if (descriptor >= 0) {
    note(Wish::Kind::File, relative);
    look_into(relative, descriptor);
  }
  if (!ours)
    return descriptor;
  answered_.notify_all();
  if (descriptor < 0) {
    files_.erase(relative);
    return descriptor;
  }
  File &file = files_[relative];
  file.descriptor = descriptor;
  const int lent = lend(relative, file);
  if (lent >= 0)
    return lent;
  files_.erase(relative);
  return descriptor;
}

std::string ReadAheadTree::closing(int descriptor) {
  const std::lock_guard<std::mutex> hold(lock_);
  const auto lent = lent_.find(descriptor);
  if (lent == lent_.end())
    return {};
  std::string relative = std::move(lent->second);
  lent_.erase(lent);
  return relative;
}

void ReadAheadTree::closed(const std::string &relative) {
  if (relative.empty())
    return;
  const std::lock_guard<std::mutex> hold(lock_);
  const auto file = files_.find(relative);
  if (file == files_.end() || file->second.state != State::Lent)
    return;
  if (loading_) {
    file->second.state = State::Ready;
  } else {
    ::close(file->second.descriptor);
    files_.erase(file);
  }
}

/* `relative` is about to be another file. */
void ReadAheadTree::forget(const std::string &relative) {
  std::unique_lock<std::mutex> hold(lock_);
  std::erase_if(wishes_,
                [&](const Wish &wish) { return wish.path == relative; });
  answered_.wait(hold, [&] {
    const auto file = files_.find(relative);
    return file == files_.end() || file->second.state != State::Asking;
  });
  const auto file = files_.find(relative);
  if (file == files_.end())
    return;
  ::close(file->second.descriptor);
  files_.erase(file);
}

int ReadAheadTree::stat(const std::string &relative, struct stat *out) {
  return inner_->stat(relative, out);
}

int ReadAheadTree::list(const std::string &relative,
                        std::vector<std::string> &names) {
  const int result = inner_->list(relative, names);
  const std::lock_guard<std::mutex> hold(lock_);
  if (loading_ && result == 0)
    note(Wish::Kind::Directory, relative);
  return result;
}

int ReadAheadTree::make_directory(const std::string &relative) {
  return inner_->make_directory(relative);
}

int ReadAheadTree::remove(const std::string &relative, bool directory) {
  if (!directory)
    forget(relative);
  return inner_->remove(relative, directory);
}

int ReadAheadTree::replace(const std::string &from, const std::string &to) {
  forget(from);
  forget(to);
  return inner_->replace(from, to);
}

ReadAheadTree::Counts ReadAheadTree::counts() const {
  const std::lock_guard<std::mutex> hold(lock_);
  return counts_;
}

void ReadAheadTree::note(Wish::Kind kind, const std::string &relative) {
  if (opened_.size() < kMostLines && relative.find('\n') == std::string::npos &&
      noted_.insert(line_kind(kind) + relative).second)
    opened_.push_back({kind, relative});
}

char ReadAheadTree::line_kind(Wish::Kind kind) {
  return kind == Wish::Kind::Directory ? kDirectoryLine : kFileLine;
}

std::string ReadAheadTree::record_path() const {
  if (directory_.empty())
    return {};
  std::string leaf = name_;
  std::replace_if(
      leaf.begin(), leaf.end(),
      [](char c) {
        return !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                 (c >= '0' && c <= '9') || c == '-');
      },
      '_');
  return directory_ + "/" + leaf + ".txt";
}

void ReadAheadTree::read_record() {
  std::ifstream record(record_path());
  std::string line;
  const std::lock_guard<std::mutex> hold(lock_);
  while (wishes_.size() < kMostLines && std::getline(record, line)) {
    if (line.empty() || (line[0] != kFileLine && line[0] != kDirectoryLine))
      break;
    wishes_.push_back(
        {line[0] == kDirectoryLine ? Wish::Kind::Directory : Wish::Kind::File,
         line.substr(1)});
  }
}

void ReadAheadTree::write_record() const {
  const std::string path = record_path();
  if (path.empty() || opened_.empty())
    return;
  const std::string pending = path + ".new";
  {
    std::ofstream record(pending, std::ios::trunc);
    for (const Wish &wish : opened_)
      record << line_kind(wish.kind) << wish.path << '\n';
    if (!record.flush()) {
      x2_log_error("read ahead: \"%s\" could not be written\n",
                   pending.c_str());
      return;
    }
  }
  if (x2_replace_file(pending.c_str(), path.c_str()) != 0)
    x2_log_error("read ahead: \"%s\" could not be replaced\n", path.c_str());
}

} // namespace x2::native
