/* See suspended_image.h. */
#include "suspended_image.h"

#include "d3d8_kept.h"
#include "dinput_device.h"
#include "guest_memory.h"
#include "kept_objects.h"
#include "kept_state.h"
#include "native_thunks.h"
#include "platform_mman.h"
#include "threads.h"
#include "x86_engine.h"
#include "x86_guest_call_stack.h"
#include "x86rt.h"

#include <state_image.h>

#include <span>

void k32_tls_switch(int slot);

namespace x2::native {
namespace {

using kept::Error;
using kept::Stream;

constexpr const char *kStart = "start", *kMemory = "memory",
                     *kOwners = "owners";
constexpr const char *kDamaged = "The suspended game's file is damaged.";

/* The main thread, at the entry of the game's frame function. */
struct Main {
  X86pCpuImage cpu;
  uint64_t tsc;
  uint32_t outer_esp; /* where the whole program returns to */
};

void start_state(Stream &stream, Main &main,
                 std::vector<GuestMemoryRun> &runs) {
  stream.value(main);
  stream.list(runs);
}

int put(void *output, const void *bytes, uint32_t count) {
  static_cast<game_suspend::Output *>(output)->put(
      {static_cast<const std::byte *>(bytes), count});
  return 1;
}

int get(void *reading, void *bytes, uint32_t count) {
  return static_cast<game_suspend::Reading *>(reading)->get(
             {static_cast<std::byte *>(bytes), count}) == count;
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

std::vector<std::byte> part(game_suspend::Reading &reading, const char *name) {
  if (!reading.open(name))
    throw Error(kDamaged);
  return reading.rest();
}

} // namespace

std::vector<game_suspend::Part> suspended_image_take(const X86pCpu &cpu) {
  const X86GuestCallFrame *top = x86_guest_call_top();
  if (!top || top->previous)
    throw Error("The game is in the middle of something.");
  Main main = {};
  if (!x86p_cpu_image_save(&main.cpu, &cpu))
    throw Error("The game is in the middle of something.");
  main.tsc = cpu.tsc;
  main.outer_esp = top->entry_esp;
  Stream owners;
  owners_state(owners);
  std::vector<GuestMemoryRun> runs = guest_memory_runs();
  Stream start;
  start_state(start, main, runs);
  game_suspend::Part memory_part;
  memory_part.name = kMemory;
  memory_part.write = [ranges = readable(runs)](game_suspend::Output &output) {
    const X86pMem mem = memory();
    if (!x86p_memory_image_write(&mem, ranges.data(),
                                 static_cast<uint32_t>(ranges.size()), put,
                                 &output))
      throw Error("The suspended game could not be written.");
  };
  std::vector<game_suspend::Part> parts;
  parts.push_back(game_suspend::blockPart(kStart, 1, start.take()));
  parts.push_back(std::move(memory_part));
  parts.push_back(game_suspend::blockPart(kOwners, 1, owners.take()));
  return parts;
}

SuspendedImage::SuspendedImage(game_suspend::Reading &reading)
    : reading_(reading), start_(part(reading, kStart)) {
  Stream start(start_);
  Main main = {};
  std::vector<GuestMemoryRun> runs;
  start_state(start, main, runs);
  X86pCpu cpu = {};
  if (!x86p_cpu_image_load(&cpu, &main.cpu) || !start.at_end())
    throw Error(kDamaged);
}

void SuspendedImage::load(X86pCpu &cpu) {
  Stream start(start_);
  Main main = {};
  std::vector<GuestMemoryRun> runs;
  start_state(start, main, runs);
  if (!guest_memory_replace(runs))
    throw Error("The game's memory could not be made again.");
  const X86pMem mem = memory();
  const std::vector<X86pMemoryRange> ranges = readable(runs);
  if (!reading_.open(kMemory) ||
      !x86p_memory_image_read(&mem, ranges.data(),
                              static_cast<uint32_t>(ranges.size()), get,
                              &reading_))
    throw Error(kDamaged);
  Stream owners(part(reading_, kOwners));
  owners_state(owners);
  for (const GuestMemoryRun &run : runs) {
    if (guest_memory_protect(run.address, run.size, run.protection) != 0)
      throw Error("The game's memory could not be made again.");
  }
  k32_tls_switch(GUEST_MAIN_TLS_SLOT);
  if (!x86p_cpu_image_load(&cpu, &main.cpu))
    throw Error(kDamaged);
  cpu.tsc = main.tsc;
  guest_threads_go_on();
  outer_esp_ = main.outer_esp;
}

void SuspendedImage::go_on(X86pCpu &cpu) const {
  const uint32_t frame = cpu.eip;
  const uint32_t back = RD32(cpu.reg[kX86pEsp]);
  engine_program_entry(back);
  x86_dispatch(&cpu, frame);
  engine_resume(back, &cpu, outer_esp_);
}

} // namespace x2::native
