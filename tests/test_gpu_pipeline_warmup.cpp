/* The pipeline warm-up: what it remembers, and who builds which key. */
#include "gpu_pipeline_warmup.h"

#include <atomic>
#include <cstdio>
#include <future>

using x2::gpu::PipelineWarmup;

namespace {

int failures;

void check(bool ok, const char *what) {
  if (!ok) {
    std::printf("FAILED: %s\n", what);
    ++failures;
  }
}

int pipelines[3];

void *pipeline_of(const std::string &key) { return &pipelines[key[0] - 'a']; }

std::string list_of(std::initializer_list<const char *> keys) {
  PipelineWarmup writer(2);
  for (const char *key : keys) {
    writer.learn(key);
  }
  return writer.text();
}

void lists() {
  PipelineWarmup warmup(2);
  check(warmup.add(list_of({"a1", "b1"})), "its own list is read");
  check(warmup.text() == list_of({"b1", "a1"}), "the list survives a round");
  check(!warmup.learn("a1"), "a listed key is known");
  check(warmup.learn("c1"), "another key is new");
  check(!warmup.learn("c1"), "and known from then on");

  PipelineWarmup other(3);
  check(!other.add(list_of({"a1"})), "another key layout is refused");
  PipelineWarmup damaged(2);
  const std::string text = list_of({"a1", "b1"});
  check(!damaged.add(text.substr(0, text.size() - 2)), "a cut list is refused");
  check(!damaged.add("") && damaged.text() == list_of({}),
        "a refused list adds nothing");
}

void builds() {
  PipelineWarmup warmup(2);
  warmup.add(list_of({"a1", "b1"}));
  std::promise<void> started;
  std::promise<void> release;
  std::atomic<int> built = 0;
  warmup.start([&](const std::string &key) {
    if (++built == 1) {
      started.set_value();
      release.get_future().wait();
    }
    return pipeline_of(key);
  });
  started.get_future().wait();
  /* "a1" is being built. "b1" has not been started, so the caller builds it
     and the thread leaves it alone. */
  check(warmup.take("b1") == nullptr, "a waiting key is left to the caller");
  check(warmup.take("c1") == nullptr, "an unknown key is left to the caller");
  auto taken =
      std::async(std::launch::async, [&] { return warmup.take("a1"); });
  release.set_value();
  check(taken.get() == &pipelines[0], "a key being built is waited for");
  check(warmup.take("a1") == nullptr, "a pipeline is handed over once");
  check(warmup.stop().empty() && built == 1, "nothing else was built");
}

void leftovers() {
  PipelineWarmup warmup(2);
  warmup.add(list_of({"a1", "b1"}));
  std::promise<void> all;
  std::atomic<int> built = 0;
  warmup.start([&](const std::string &key) {
    if (++built == 2) {
      all.set_value();
    }
    return pipeline_of(key);
  });
  all.get_future().wait();
  check(warmup.stop().size() == 2, "untaken pipelines come back at the end");
}

} // namespace

int main() {
  lists();
  builds();
  leftovers();
  std::printf("pipeline warm-up: %d failure(s)\n", failures);
  return failures != 0;
}
