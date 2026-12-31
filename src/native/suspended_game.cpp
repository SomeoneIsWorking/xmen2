/* See suspended_game.h. */
#include "suspended_game.h"
#include "dinput_device.h"
#include "kept_state.h"

#include "d3d8_kept.h"
#include "guest_memory.h"
#include "kept_objects.h"
#include "native_thunks.h"
#include "platform_mman.h"
#include "threads.h"
#include "x2_log.h"
#include "x86_engine.h"
#include "x86_guest_call_stack.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <lucent/cvar_c.h>
#include <state_image.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

void k32_tls_switch(int slot);

namespace x2::native {
namespace {

using kept::Error;
using kept::Stream;

struct Closer {
  void operator()(std::FILE *file) const { std::fclose(file); }
};
using File = std::unique_ptr<std::FILE, Closer>;

/* The main thread, at the entry of the game's frame function. */
struct Main {
  X86pCpuImage cpu;
  uint64_t tsc;
  uint32_t outer_esp; /* where the whole program returns to */
};

int put(void *file, const void *bytes, uint32_t count) {
  return std::fwrite(bytes, 1, count, static_cast<std::FILE *>(file)) == count;
}

int get(void *file, void *bytes, uint32_t count) {
  return std::fread(bytes, 1, count, static_cast<std::FILE *>(file)) == count;
}

void put_block(std::FILE *file, std::vector<std::byte> bytes) {
  const uint64_t size = bytes.size();
  if (!put(file, &size, sizeof size) ||
      std::fwrite(bytes.data(), 1, bytes.size(), file) != bytes.size())
    throw Error("The suspended game could not be written.");
}

std::vector<std::byte> get_block(std::FILE *file) {
  uint64_t size = 0;
  if (!get(file, &size, sizeof size) || size > (64u << 20))
    throw Error("The suspended game's file is damaged.");
  std::vector<std::byte> bytes(size);
  if (std::fread(bytes.data(), 1, size, file) != size)
    throw Error("The suspended game's file ends too early.");
  return bytes;
}

X86pMem memory() {
  const GuestMemoryWindow window = guest_memory_window();
  X86pMem mem = {};
  mem.host = window.host;
  mem.size = window.size;
  mem.perms = window.perms;
  mem.page_shift = window.page_shift;
  mem.guard_above = window.guard_above;
  mem.edge_guard = window.edge_guard;
  return mem;
}

/* What of the memory holds anything the game can read. */
std::vector<X86pMemoryRange> readable(const std::vector<GuestMemoryRun> &runs) {
  std::vector<X86pMemoryRange> ranges;
  for (const GuestMemoryRun &run : runs) {
    if (run.protection & kProtRead)
      ranges.push_back({run.address, run.size});
  }
  return ranges;
}

/* Everything the port keeps for the game, once its memory is in place. */
void owners_state(Stream &stream) {
  native_thunks_state(stream);
  kept::Values::all(stream);
  kept::Functions::all(stream);
  guest_clock_state(stream);
  guest_threads_state(stream);
  k32_handles_state(stream);
  crt_files_state(stream);
  crt_onexit_state(stream);
  win32_window_state(stream);
  dinput_device_registry_state(stream);
  dsound_mixer_state(stream);
  d3d8::d3d8_kept_state(stream);
  if (!stream.loading())
    return;
  dinput_object_again();
  dinput8_object_again();
  dinput_devices_again();
  dsound_objects_again();
  options_commands_again();
  dinput_script_start();
  if (!stream.at_end() || !native_thunks_all_found())
    throw Error("Another version of the game was suspended.");
}

void write(const X86pCpu &cpu, const std::string &path) {
  const X86GuestCallFrame *top = x86_guest_call_top();
  if (!top || top->previous)
    throw Error("The game is in the middle of something.");
  const File file(std::fopen(path.c_str(), "wb"));
  if (!file)
    throw Error("The suspended game could not be written.");
  Main main = {};
  if (!x86p_cpu_image_save(&main.cpu, &cpu))
    throw Error("The game is in the middle of something.");
  main.tsc = cpu.tsc;
  main.outer_esp = top->entry_esp;
  Stream owners;
  owners_state(owners);
  Stream first;
  first.value(main);
  std::vector<GuestMemoryRun> runs = guest_memory_runs();
  first.list(runs);
  put_block(file.get(), first.take());
  const X86pMem mem = memory();
  const std::vector<X86pMemoryRange> ranges = readable(runs);
  if (!x86p_memory_image_write(&mem, ranges.data(),
                               static_cast<uint32_t>(ranges.size()), put,
                               file.get()))
    throw Error("The suspended game could not be written.");
  put_block(file.get(), owners.take());
}

Main load(const std::string &path) {
  const File file(std::fopen(path.c_str(), "rb"));
  if (!file)
    throw Error("The suspended game is not there.");
  Stream first(get_block(file.get()));
  Main main = {};
  std::vector<GuestMemoryRun> runs;
  first.value(main);
  first.list(runs);
  if (!guest_memory_replace(runs))
    throw Error("The game's memory could not be made again.");
  const X86pMem mem = memory();
  const std::vector<X86pMemoryRange> ranges = readable(runs);
  if (!x86p_memory_image_read(&mem, ranges.data(),
                              static_cast<uint32_t>(ranges.size()), get,
                              file.get()))
    throw Error("The suspended game's file is damaged.");
  Stream owners(get_block(file.get()));
  owners_state(owners);
  for (const GuestMemoryRun &run : runs) {
    if (guest_memory_protect(run.address, run.size, run.protection) != 0)
      throw Error("The game's memory could not be made again.");
  }
  k32_tls_switch(GUEST_MAIN_TLS_SLOT);
  return main;
}

/* The frame function runs as it would have, then the program around it. */
void go_on(X86pCpu &cpu, const Main &main) {
  if (!x86p_cpu_image_load(&cpu, &main.cpu))
    throw Error("The suspended game's file is damaged.");
  cpu.tsc = main.tsc;
  const uint32_t frame = cpu.eip;
  const uint32_t back = RD32(cpu.reg[kX86pEsp]);
  engine_program_entry(back);
  x86_dispatch(&cpu, frame);
  engine_resume(back, &cpu, main.outer_esp);
}

std::mutex g_lock;
std::condition_variable g_answered;
std::atomic<bool> g_asked;
std::string g_path, g_answer;

} // namespace

std::string suspended_game_ask(const std::string &path) {
  std::unique_lock lock(g_lock);
  g_path = path;
  g_asked = true;
  if (!g_answered.wait_for(lock, std::chrono::seconds(15),
                           [] { return !g_asked; })) {
    g_asked = false;
    return "The game did not come to a place where it can be suspended.";
  }
  return g_answer;
}

void suspended_game_service(const X86pCpu &cpu) {
  if (!g_asked.load(std::memory_order_relaxed))
    return;
  const std::lock_guard lock(g_lock);
  if (!g_asked)
    return;
  g_answer.clear();
  try {
    kept::PutAway::all(cpu);
    write(cpu, g_path);
  } catch (const Error &error) {
    g_answer = error.what();
  }
  g_asked = false;
  g_answered.notify_all();
}

void game_run(X86pCpu &cpu, uint32_t entry) {
  const std::string path = lucent_cvar_text("resume_from");
  if (path.empty()) {
    /* Not a call that returns: the game leaves through exit(). */
    engine_program_entry(entry);
    x86_dispatch(&cpu, entry);
    return;
  }
  try {
    const Main main = load(path);
    x2_log_info("suspended game: on again at 0x%08x\n", main.cpu.eip);
    go_on(cpu, main);
  } catch (const Error &error) {
    x2_log_error("suspended game: %s\n", error.what());
    std::exit(1);
  }
}

} // namespace x2::native
