/*
 * Native owner of one-step gameplay cutscene completion.
 *
 * The retail owner is the BehavEd player, not the conversation manager:
 * CPythonGameInterface::update (0x004a00d0) forwards to the timed fiber pump
 * at 0x004d9640.  `lockControls(-1)` identifies an authored sequence that
 * owns player control.  Contexts allocated by that context (and scripts
 * launched by its deterministic conversation payloads) inherit the sequence.
 *
 * A skip runs owned work through the ported player until authored control
 * release, without advancing a guest clock, frame, world tick, or deadline.
 */
#include "cutscene_player.h"
#include "guest_memory.h"
#include "kept_state.h"

#include "../input/cutscene_skip.h"
#include "../input/gameplay_control.h"
#include "behaved_player.h"
#include "conversation_player.h"
#include "conversation_skip.h"
#include "cutscene_control_clock.h"
#include "cutscene_dialogue.h"
#include "cutscene_event_player.h"
#include "cutscene_player_policy.h"
#include "gpu_device.h"
#include "guest_body.h"
#include "guest_modules.h"
#include "hud_cinematic_skip.h"
#include "retail_net_session.hpp"
#include "x86rt.h"
#include "x86rt_native.h"
#include <stdint.h>
#include <string.h>
#define EXE_RVA(va) ((uint32_t)(va) - x2::native::kExePreferred)
#define CURRENT_CONTEXT_RVA EXE_RVA(0x00787730u)
#define FN_INPUT 0x005d8920u
#define INPUT_ACTION_MASK_SLOT 0x140u
#define CINEMATIC_SKIP_ACTION 20u
#define OWNED_CONTEXT_LIMIT 30u
#define CONVERSATION_FIBER ((x2::native::CutsceneFiber)UINTPTR_MAX)
#define EVENT_FIBER_BASE ((x2::native::CutsceneFiber)UINT64_C(0x100000000))

typedef struct CutscenePlayerRuntime {
  x2::native::CutscenePlayerPolicy policy;
  x2::native::CutsceneEventOwnershipWindow events;
  uint32_t clock;
  uint32_t owned[OWNED_CONTEXT_LIMIT];
  unsigned owned_count;
  unsigned sequence;
  unsigned active : 1;
  unsigned finishing : 1;
  unsigned skip_down : 1;
  unsigned release_pending : 1;
  unsigned event_refused : 1;
  unsigned long starts;
  unsigned long releases;
  unsigned long private_releases;
  unsigned long allocations;
  unsigned long inherited;
  unsigned long freed;
  unsigned long input_polls;
  unsigned long input_edges;
  unsigned long same_frame;
  unsigned long same_guest_time;
  unsigned long event_faults_at_start;
  unsigned long behaved_steps;
  unsigned long event_steps;
  uint32_t last_event_target;
  uint32_t last_event_descriptor;
  unsigned long result[6];
} CutscenePlayerRuntime;

static CutscenePlayerRuntime g_player;
X2_KEEP(g_player);

static uint32_t current_context(void);

static uint32_t linked(uint32_t preferred) {
  uint32_t base = x2::native::guest_exe_base();

  return base ? base + EXE_RVA(preferred) : 0;
}

static int owned_index(uint32_t context) {
  unsigned i;

  for (i = 0; i < g_player.owned_count; i++)
    if (g_player.owned[i] == context)
      return (int)i;
  return -1;
}

static int owns_context(uint32_t context, void *opaque) {
  (void)opaque;
  return context && owned_index(context) >= 0;
}

static int owns_inserting_context(const CPU *cpu, void *opaque) {
  (void)cpu;
  return owns_context(current_context(), opaque);
}

static void own(uint32_t context) {
  if (!context || owned_index(context) >= 0)
    return;
  if (g_player.owned_count >= OWNED_CONTEXT_LIMIT)
    return;
  g_player.owned[g_player.owned_count++] = context;
  g_player.inherited++;
}

static void disown(uint32_t context) {
  int index = owned_index(context);

  if (index < 0)
    return;
  g_player.owned_count--;
  g_player.owned[index] = g_player.owned[g_player.owned_count];
  g_player.owned[g_player.owned_count] = 0;
  g_player.freed++;
}

static uint32_t current_context(void) {
  uint32_t base = x2::native::guest_exe_base(), context = 0;

  if (base)
    (void)guest_memory_try_read32(base + CURRENT_CONTEXT_RVA, &context);
  return context;
}

static void begin_sequence(uint32_t clock, uint32_t context) {
  memset(g_player.owned, 0, sizeof g_player.owned);
  g_player.owned_count = 0;
  g_player.clock = clock;
  g_player.sequence++;
  if (!g_player.sequence)
    g_player.sequence++;
  g_player.active = 1;
  g_player.release_pending = 0;
  g_player.event_refused = 0;
  g_player.event_faults_at_start =
      x2::native::cutscene_event_player_insertion_faults();
  g_player.starts++;
  own(context);
  memset(&g_player.events, 0, sizeof g_player.events);
  if (x2::native::cutscene_event_player_window_begin(&g_player.events) < 0)
    g_player.event_refused = 1;
  if (x2::native::cutscene_event_player_watch_insertions(
          &g_player.events, owns_inserting_context, NULL) < 0)
    g_player.event_refused = 1;
}

static int claim_events(void) {
  int claimed;

  if (g_player.event_refused ||
      x2::native::cutscene_event_player_insertion_faults() !=
          g_player.event_faults_at_start)
    return 0;
  if (!g_player.events.active) {
    claimed = x2::native::cutscene_event_player_window_begin(&g_player.events);
    if (claimed <= 0)
      return claimed == 0;
  }
  claimed =
      x2::native::cutscene_event_player_window_claim_new(&g_player.events);
  if (claimed < 0)
    g_player.event_refused = 1;
  return claimed >= 0;
}

static int call_action_mask(CPU *cpu, uint32_t *mask) {
  CPU call;
  uint32_t input, vtable, function;

  if (!cpu || !mask)
    return 0;
  call = *cpu;
  x86_guest_call(&call, linked(FN_INPUT));
  input = call.reg[kX86pEax];
  if (!input || !guest_memory_try_read32(input, &vtable) ||
      !guest_memory_try_read32(vtable + INPUT_ACTION_MASK_SLOT, &function) ||
      !function)
    return 0;
  call = *cpu;
  call.reg[kX86pEcx] = input;
  x86_guest_call_args(&call, function, 0u);
  *mask = call.reg[kX86pEax];
  return 1;
}

static int active_sequence(void *context,
                           x2::native::CutsceneSequence *sequence) {
  (void)context;
  if (!g_player.active)
    return 0;
  *sequence = g_player.sequence;
  return 1;
}

static x2::native::CutsceneControlState
control_state(void *context, x2::native::CutsceneSequence sequence) {
  (void)context;
  if (!g_player.active || sequence != g_player.sequence)
    return x2::native::CutsceneControlState::Unreadable;
  switch (x2::native::cutscene_control_clock_state(g_player.clock)) {
  case x2::native::kX2CutsceneClockLocked:
    return x2::native::CutsceneControlState::Locked;
  case x2::native::kX2CutsceneClockReleased:
    return x2::native::CutsceneControlState::Released;
  default:
    return x2::native::CutsceneControlState::Unreadable;
  }
}

static void retire_released_sequence(void) {
  if (!g_player.active || !g_player.release_pending || g_player.owned_count ||
      x2::native::cutscene_control_clock_state(g_player.clock) !=
          x2::native::kX2CutsceneClockReleased)
    return;
  g_player.active = 0;
  g_player.release_pending = 0;
  x2::native::cutscene_event_player_unwatch_insertions(&g_player.events);
}

static int next_owned_fiber(void *context,
                            x2::native::CutsceneSequence sequence,
                            x2::native::CutsceneFiber *fiber) {
  CPU *cpu = static_cast<CPU *>(context);
  x2::native::ConversationPlayerState conversation;
  uint32_t selected = 0;
  int available;

  if (!g_player.active || sequence != g_player.sequence)
    return -1;
  if (!claim_events())
    return -1;
  if (g_player.events.active) {
    available = x2::native::cutscene_event_player_next_owned(&g_player.events,
                                                             &selected);
    if (available > 0) {
      *fiber = EVENT_FIBER_BASE + selected;
      return 1;
    }
    if (available < 0)
      return -1;
  }
  conversation = x2::native::conversation_player_state(cpu);
  if (conversation == x2::native::CONVERSATION_PLAYER_DETERMINISTIC ||
      conversation == x2::native::CONVERSATION_PLAYER_CHOICE) {
    *fiber = CONVERSATION_FIBER;
    return 1;
  }
  if (conversation == x2::native::CONVERSATION_PLAYER_UNREADABLE)
    return -1;
  available =
      x2::native::behaved_player_next_owned(cpu, owns_context, NULL, &selected);
  if (available > 0)
    *fiber = selected;
  return available;
}

static x2::native::CutsceneFiberStep
step_owned_fiber(void *context, x2::native::CutsceneSequence sequence,
                 x2::native::CutsceneFiber fiber,
                 x2::native::CutsceneConversation *conversation) {
  x2::native::BehavedPlayerStep step;
  CPU *cpu = static_cast<CPU *>(context);

  if (!g_player.active || sequence != g_player.sequence)
    return x2::native::CutsceneFiberStep::Error;
  if (fiber >= EVENT_FIBER_BASE &&
      fiber < EVENT_FIBER_BASE + x2::native::kCapacity) {
    uint32_t slot = (uint32_t)(fiber - EVENT_FIBER_BASE);
    uint32_t record = g_player.events.owner + slot * 0x18u;
    (void)guest_memory_try_read32(record, &g_player.last_event_target);
    (void)guest_memory_try_read32(record + 4u, &g_player.last_event_descriptor);
    x2::native::CutsceneEventPlayerStep event =
        x2::native::cutscene_event_player_step_owned_slot(cpu, &g_player.events,
                                                          slot);
    g_player.event_steps++;
    if (event == x2::native::CutsceneEventPlayerStep::Ran)
      return x2::native::CutsceneFiberStep::Advanced;
    return event == x2::native::CutsceneEventPlayerStep::None
               ? x2::native::CutsceneFiberStep::NoProgress
               : x2::native::CutsceneFiberStep::Error;
  }
  if (fiber == CONVERSATION_FIBER) {
    x2::native::ConversationPlayerState state =
        x2::native::conversation_player_state(cpu);
    *conversation = 1;
    if (state == x2::native::CONVERSATION_PLAYER_DETERMINISTIC)
      return x2::native::CutsceneFiberStep::DeterministicConversation;
    if (state == x2::native::CONVERSATION_PLAYER_CHOICE)
      return x2::native::CutsceneFiberStep::Choice;
    return x2::native::CutsceneFiberStep::NoProgress;
  }
  step = x2::native::behaved_player_step_context(cpu, (uint32_t)fiber);
  g_player.behaved_steps++;
  if (!claim_events())
    return x2::native::CutsceneFiberStep::Error;
  switch (step) {
  case x2::native::BehavedPlayerStep::Ran:
    return x2::native::CutsceneFiberStep::Advanced;
  case x2::native::BehavedPlayerStep::Completed:
    return x2::native::CutsceneFiberStep::Completed;
  case x2::native::BehavedPlayerStep::None:
    return x2::native::CutsceneFiberStep::NoProgress;
  case x2::native::BehavedPlayerStep::Refused:
  default:
    return x2::native::CutsceneFiberStep::Error;
  }
}

static int play_conversation(void *context,
                             x2::native::CutsceneSequence sequence,
                             x2::native::CutsceneConversation conversation) {
  CPU *cpu = static_cast<CPU *>(context);
  int advanced;

  if (!conversation || !g_player.active || sequence != g_player.sequence)
    return 0;
  advanced = x2::native::cutscene_dialogue_advance(cpu);
  return advanced && claim_events();
}

static x2::native::CutscenePlayerResult finish(CPU *cpu) {
  static const x2::native::CutscenePlayerOps ops = {
      active_sequence,  control_state,     next_owned_fiber,
      step_owned_fiber, play_conversation,
  };
  x2::native::CutscenePlayerResult result;
  unsigned long frame_before = gpu_frames_presented();
  uint32_t time_before = 0, time_after = 1;

  (void)x2::native::cutscene_control_clock_now_bits(g_player.clock,
                                                    &time_before);
  x2::native::cutscene_dialogue_skip_begin();
  g_player.finishing = 1;
  result = x2::native::cutscene_player_finish(&g_player.policy, &ops, cpu);
  g_player.finishing = 0;
  x2::native::cutscene_dialogue_skip_end(cpu);
  (void)x2::native::cutscene_control_clock_now_bits(g_player.clock,
                                                    &time_after);
  if (gpu_frames_presented() == frame_before)
    g_player.same_frame++;
  if (time_after == time_before)
    g_player.same_guest_time++;
  const unsigned result_index = static_cast<unsigned>(result);
  if (result_index < sizeof g_player.result / sizeof g_player.result[0])
    g_player.result[result_index]++;
  if (result == x2::native::CutscenePlayerResult::Completed) {
    g_player.active = 0;
    g_player.release_pending = 0;
    x2::native::cutscene_event_player_unwatch_insertions(&g_player.events);
    g_player.owned_count = 0;
    memset(g_player.owned, 0, sizeof g_player.owned);
  }
  return result;
}

void x2_override_00469130(CPU *cpu) {
  uint32_t bits = RD32(cpu->reg[kX86pEsp] + 4u);
  float seconds = x2::native::cutscene_control_clock_seconds(bits);
  uint32_t context = current_context();

  if (seconds < 0.0f && context) {
    if (!g_player.active)
      begin_sequence(cpu->reg[kX86pEcx], context);
    g_player.release_pending = 0;
  }
  x86_guest_body(cpu, "XMen2.exe", 0x00469130u);
  if (seconds >= 0.0f && g_player.active) {
    g_player.release_pending = 1;
    g_player.releases++;
    if (g_player.finishing &&
        x2::native::cutscene_control_clock_release_now(g_player.clock))
      g_player.private_releases++;
  }
}

void x2_override_004d8700(CPU *cpu) {
  x86_guest_body(cpu, "XMen2.exe", 0x004d8700u);
  g_player.allocations++;
  if (cpu->reg[kX86pEax] &&
      x2::native::cutscene_player_inherits_context(
          g_player.active, owns_context(current_context(), NULL),
          x2::native::cutscene_event_player_executing_owned(),
          x2::native::cutscene_dialogue_payload_active()))
    own(cpu->reg[kX86pEax]);
}

void x2_override_004d7c10(CPU *cpu) {
  uint32_t vm = 0, context = 0;
  uint32_t index = RD32(cpu->reg[kX86pEsp] + 4u);
  CPU call = *cpu;

  x86_guest_call(&call, linked(0x004d8770u));
  vm = call.reg[kX86pEax];
  if (vm && index < OWNED_CONTEXT_LIMIT)
    context = vm + 0x2f2f4u + index * 0x5c4u;
  x86_guest_body(cpu, "XMen2.exe", 0x004d7c10u);
  disown(context);
}

void x2_override_004a00d0(CPU *cpu) {
  uint32_t mask = 0;
  int down = 0, locked, requested, briefing;
  bool talking;

  x86_guest_body(cpu, "XMen2.exe", 0x004a00d0u);
  retire_released_sequence();
  locked = g_player.active && control_state(cpu, g_player.sequence) ==
                                  x2::native::CutsceneControlState::Locked;
  /* Publish the lock to the one owner of "does the player control a
     character": this override runs every input poll, cutscene or not, so
     the RELEASE is published as reliably as the acquisition. The same fact
     is the skip offer a touch button reads (cutscene_skip.h). */
  x2_gameplay_control_set_cutscene_locked(locked);
  /* Another machine runs this world in lockstep: a skip completed here alone
     desyncs the session's checksum (FUN_00614c80), and retail has none. */
  const bool shared = x2::retail::NetSession(*cpu).player_count() > 1u;
  /* A briefing's cancel script is CHud's own action-20 skip. */
  briefing = x2::native::hud_cinematic_skippable();
  /* A conversation nothing locks has no cutscene to complete: its own lines
     are answered up to the player's next choice. */
  talking = !locked && x2::native::conversation_skippable(cpu);
  x2_cutscene_skip_offer(((locked || talking) && !shared) || briefing);
  g_player.input_polls++;
  if (call_action_mask(cpu, &mask))
    down = !!(mask & (1u << CINEMATIC_SKIP_ACTION));
  /* A touch request is the same edge as the key going down: one route. */
  requested = x2_cutscene_skip_take_request();
  if (requested && briefing)
    x2::native::hud_cinematic_skip_press();
  if (!shared && ((down && !g_player.skip_down) || requested)) {
    g_player.input_edges++;
    if (talking)
      (void)x2::native::conversation_skip(cpu);
    else
      (void)finish(cpu);
  }
  g_player.skip_down = (unsigned)down;
}

namespace x2::native {

void cutscene_player_snapshot(CPU *cpu, CutscenePlayerSnapshot *out) {
  x2::native::CutsceneControlState controls =
      g_player.active ? control_state(cpu, g_player.sequence)
                      : x2::native::CutsceneControlState::Released;

  if (!out)
    return;
  memset(out, 0, sizeof *out);
  out->sequence = g_player.sequence;
  out->active = g_player.active;
  out->owned_contexts = g_player.owned_count;
  out->event_window_active = g_player.events.active;
  out->event_refused = g_player.event_refused;
  out->event_owner = g_player.events.owner;
  out->control_state = static_cast<unsigned>(static_cast<int>(controls) + 1);
  out->requests = g_player.policy.requests;
  out->invocations = g_player.policy.invocations;
  out->completions = g_player.policy.completed;
  out->input_polls = g_player.input_polls;
  out->input_edges = g_player.input_edges;
  out->authored_steps = g_player.policy.authored_steps;
  out->conversation_payloads = g_player.policy.conversation_payloads;
  out->behaved_steps = g_player.behaved_steps;
  out->event_steps = g_player.event_steps;
  out->last_event_target = g_player.last_event_target;
  out->last_event_descriptor = g_player.last_event_descriptor;
  out->allocations = g_player.allocations;
  out->inherited = g_player.inherited;
  out->freed = g_player.freed;
  out->releases = g_player.releases;
  out->private_releases = g_player.private_releases;
  out->same_frame = g_player.same_frame;
  out->same_guest_time = g_player.same_guest_time;
  out->event_insertion_faults =
      x2::native::cutscene_event_player_insertion_faults();
  memcpy(out->results, g_player.result, sizeof out->results);
}

int cutscene_player_silences_current_context(uint32_t *context) {
  *context = current_context();
  return g_player.finishing && owns_context(*context, NULL);
}

} // namespace x2::native

__attribute__((constructor)) static void
x2_cutscene_player_register_overrides(void) {
  x86_register_override("XMen2.exe", 0x00469130u, x2_override_00469130);
  x86_register_override("XMen2.exe", 0x004a00d0u, x2_override_004a00d0);
  x86_register_override("XMen2.exe", 0x004d7c10u, x2_override_004d7c10);
  x86_register_override("XMen2.exe", 0x004d8700u, x2_override_004d8700);
}
