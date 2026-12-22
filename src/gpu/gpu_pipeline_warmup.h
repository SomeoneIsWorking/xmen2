#ifndef X2_GPU_PIPELINE_WARMUP_H
#define X2_GPU_PIPELINE_WARMUP_H

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace x2::gpu {

/*
 * Builds the pipelines earlier play needed, on a thread of its own, so that
 * the first enemy or power of a session does not stop the frame to compile
 * its state. A key is the pipeline's description as bytes; the pipeline is
 * opaque here. Every function is called from the render thread.
 */
class PipelineWarmup {
public:
  /* Makes the pipeline for a key, on the warm-up thread; null when it
     cannot. */
  using Build = std::function<void *(const std::string &key)>;

  explicit PipelineWarmup(std::size_t key_size) : key_size_(key_size) {}
  ~PipelineWarmup() { stop(); }
  PipelineWarmup(const PipelineWarmup &) = delete;
  PipelineWarmup &operator=(const PipelineWarmup &) = delete;

  /* Add the keys of a list text() wrote. False, adding none, when it was
     written for another key layout or is damaged. */
  bool add(std::string_view text);
  /* Every key known, as add() reads it. */
  std::string text() const;

  void start(Build build);
  /* The finished pipeline for `key`, waiting for it when it is being built
     at this moment. Null when the caller has to build it. */
  void *take(const std::string &key);
  /* The caller built `key`. True when it was not known before. */
  bool learn(const std::string &key);
  /* End the thread; the pipelines nobody took, for the caller to release. */
  std::vector<void *> stop();

private:
  enum class State { Waiting, Building, Done };
  struct Entry {
    std::string key;
    State state = State::Waiting;
    void *pipeline = nullptr;
  };

  void run(const Build &build);

  std::size_t key_size_;
  std::set<std::string> known_;
  std::vector<Entry> entries_;
  std::mutex mutex_;
  std::condition_variable built_;
  bool stopping_ = false;
  std::thread thread_;
};

} // namespace x2::gpu
#endif
