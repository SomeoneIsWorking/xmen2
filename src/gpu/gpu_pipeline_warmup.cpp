#include "gpu_pipeline_warmup.h"

#include <algorithm>
#include <utility>

namespace x2::gpu {
namespace {

constexpr std::string_view kHex = "0123456789abcdef";

std::string header(std::size_t key_size) {
  return "xmen2 pipelines 1 " + std::to_string(key_size);
}

/* The bytes of a line of hex; empty when it is not `size` of them. */
std::string bytes_of(std::string_view line, std::size_t size) {
  if (line.size() != size * 2) {
    return {};
  }
  std::string bytes;
  for (std::size_t i = 0; i < line.size(); i += 2) {
    const std::size_t high = kHex.find(line[i]);
    const std::size_t low = kHex.find(line[i + 1]);
    if (high == std::string_view::npos || low == std::string_view::npos) {
      return {};
    }
    bytes.push_back(static_cast<char>(high << 4 | low));
  }
  return bytes;
}

} // namespace

bool PipelineWarmup::add(std::string_view text) {
  std::vector<std::string> keys;
  bool first = true;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    if (end == std::string_view::npos) {
      return false;
    }
    const std::string_view line = text.substr(0, end);
    text.remove_prefix(end + 1);
    if (first) {
      if (line != header(key_size_)) {
        return false;
      }
      first = false;
      continue;
    }
    keys.push_back(bytes_of(line, key_size_));
    if (keys.back().empty()) {
      return false;
    }
  }
  if (first) {
    return false;
  }
  for (std::string &key : keys) {
    if (known_.insert(key).second) {
      entries_.push_back({.key = std::move(key)});
    }
  }
  return true;
}

std::string PipelineWarmup::text() const {
  std::string text = header(key_size_) + "\n";
  for (const std::string &key : known_) {
    for (const char c : key) {
      const auto byte = static_cast<unsigned char>(c);
      text.push_back(kHex[byte >> 4]);
      text.push_back(kHex[byte & 15]);
    }
    text.push_back('\n');
  }
  return text;
}

void PipelineWarmup::start(Build build) {
  stopping_ = false;
  thread_ = std::thread([this, build = std::move(build)] { run(build); });
}

void PipelineWarmup::run(const Build &build) {
  std::unique_lock lock(mutex_);
  while (!stopping_) {
    const auto next =
        std::find_if(entries_.begin(), entries_.end(), [](const Entry &entry) {
          return entry.state == State::Waiting;
        });
    if (next == entries_.end()) {
      return;
    }
    next->state = State::Building;
    const std::string key = next->key;
    lock.unlock();
    void *pipeline = build(key);
    lock.lock();
    /* take() may have removed entries meanwhile, but never this one. */
    const auto done =
        std::find_if(entries_.begin(), entries_.end(),
                     [&](const Entry &entry) { return entry.key == key; });
    done->state = State::Done;
    done->pipeline = pipeline;
    built_.notify_all();
  }
}

void *PipelineWarmup::take(const std::string &key) {
  std::unique_lock lock(mutex_);
  const auto find = [&] {
    return std::find_if(entries_.begin(), entries_.end(),
                        [&](const Entry &entry) { return entry.key == key; });
  };
  auto entry = find();
  if (entry == entries_.end()) {
    return nullptr;
  }
  built_.wait(lock, [&] {
    entry = find();
    return entry->state != State::Building;
  });
  void *pipeline = entry->pipeline;
  entries_.erase(entry);
  return pipeline;
}

bool PipelineWarmup::learn(const std::string &key) {
  return known_.insert(key).second;
}

std::vector<void *> PipelineWarmup::stop() {
  {
    const std::scoped_lock lock(mutex_);
    stopping_ = true;
  }
  if (thread_.joinable()) {
    thread_.join();
  }
  std::vector<void *> left;
  for (const Entry &entry : entries_) {
    if (entry.pipeline != nullptr) {
      left.push_back(entry.pipeline);
    }
  }
  entries_.clear();
  known_.clear();
  return left;
}

} // namespace x2::gpu
