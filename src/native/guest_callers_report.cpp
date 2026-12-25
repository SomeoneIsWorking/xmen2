#include "guest_callers_report.hpp"
#include "guest_call_sites.hpp"

#include "guest_memory.h"
#include "x2_log.h"
#include "x86_guest_call_stack.h"
#include "x86rt_native.h"

namespace x2::diagnostics {
namespace {

/* The register file may trail the faulting frame by a few pushes. */
constexpr std::uint32_t kBelow = 0x80;
constexpr std::uint32_t kAbove = 0x1000;
constexpr int kMostCallers = 48;

} // namespace

void guest_callers_report() {
  const x2::native::X86GuestCallFrame *frame = x2::native::x86_guest_call_top();
  if (frame == nullptr || frame->cpu == nullptr) {
    x2_log_error("[GUEST STACK] no translated guest call is running here\n");
    return;
  }
  const auto &reg = frame->cpu->reg;
  const std::uint32_t esp = reg[kX86pEsp];
  x2_log_error("[GUEST STACK] eax %08x  ecx %08x  edx %08x  ebx %08x  "
               "esp %08x  ebp %08x  esi %08x  edi %08x\n",
               reg[kX86pEax], reg[kX86pEcx], reg[kX86pEdx], reg[kX86pEbx], esp,
               reg[kX86pEbp], reg[kX86pEsi], reg[kX86pEdi]);
  int found = 0;
  for (std::uint32_t at = esp - kBelow;
       at < esp + kAbove && found < kMostCallers; at += 4) {
    std::uint32_t word = 0;
    if (!guest_memory_try_read32(at, &word)) {
      continue;
    }
    const X86Module *module = x86_module_for(word);
    std::array<std::uint8_t, kLongestCall> code{};
    if (module == nullptr || module->base == nullptr ||
        !guest_memory_try_read(word - kLongestCall, code.data(), code.size()) ||
        !ends_in_call(code)) {
      continue;
    }
    ++found;
    x2_log_error("[GUEST STACK] %08x (esp%+d): returns to %s 0x%08x\n", at,
                 static_cast<int>(at - esp), module->name,
                 word - *module->base + module->preferred);
  }
  if (found == 0) {
    x2_log_error("[GUEST STACK] no return address near esp %08x\n", esp);
  }
}

} // namespace x2::diagnostics
