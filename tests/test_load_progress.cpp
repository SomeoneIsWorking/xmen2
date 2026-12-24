/* The loading bar: when it shows, that it only moves forwards and that it is
   never full before the load is over. */
#include "load_progress.h"

#include <cstdio>

using x2::presentation::LoadProgress;

namespace {

int failures = 0;

void check(const char *what, bool ok) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    failures++;
  }
}

void open_files(LoadProgress &load, unsigned count, double now) {
  while (count--)
    load.file_opened(now);
}

} // namespace

int main() {
  LoadProgress load;
  check("no bar without a load", !load.shown(5.0));
  load.file_opened(5.0);
  check("a file outside a load is not counted", load.files() == 0u);

  load.begin(LoadProgress::Kind::Level, 10.0);
  open_files(load, 80, 10.5);
  check("a short load has no bar", !load.shown(10.5));
  check("the bar starts where the load is", load.shown(11.5) &&
                                                *load.shown(11.5) > 0.05F &&
                                                *load.shown(11.5) < 0.2F);
  check("a load that opens nothing for a minute has no bar", !load.shown(75.0));

  float last = 0.0F;
  bool forwards = true;
  for (unsigned step = 0; step < 100; step++) {
    open_files(load, 30, 12.0);
    const float at = load.shown(12.0).value_or(-1.0F);
    forwards = forwards && at >= last && at <= 1.0F;
    if (step < 40)
      forwards = forwards && at > last && at < 1.0F;
    last = at;
  }
  check("the bar only moves forwards, and is not full at the usual count",
        forwards);

  load.end();
  check("the bar goes with the load", !load.shown(12.0));

  load.begin(LoadProgress::Kind::Start, 20.0);
  open_files(load, 500, 21.0);
  load.begin(LoadProgress::Kind::Level, 22.0);
  check("the start's own level goes on with the start's bar",
        load.files() == 500u && load.seconds(22.0) == 2.0);
  load.end();
  load.begin(LoadProgress::Kind::Level, 30.0);
  check("a later level starts again", load.files() == 0u);

  if (!failures)
    std::printf("load progress: ok\n");
  return failures != 0;
}
