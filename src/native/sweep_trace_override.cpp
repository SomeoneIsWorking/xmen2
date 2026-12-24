/*
 * sweep_trace_override.cpp -- XMen2.exe's trace of a swept sphere against a
 * collision mesh (0x005fd0f0) over sweep_trace.cpp.
 *
 * The guest walks the mesh's box tree and runs each reached triangle through
 * several hundred x87 instructions and dozens of calls. Here the walk and both
 * tests are native. The set-up (0x00600340) stays the guest's, and so does
 * everything a touched triangle causes: that one triangle goes back to the
 * guest's own loop (0x005fd1e0), which tests it again, asks the caller's
 * handler whether it counts, and shortens the sweep in the state both sides
 * share.
 *
 * A triangle is held to its node's box test first (sweep_misses_triangle),
 * which the guest does not do: in a recorded fight that settles nine of ten
 * triangles before any is carried into the sphere's space.
 *
 * THE CONTRACT is AL, ESP, the trace object, the sweep state and the handler
 * calls in the guest's order. The x87 condition codes, ECX, EDX and the rest
 * of EAX are scratch to every caller of a function that returns a bool.
 *
 * It answers where x87_guest_order_applies() (x87_exact.h) and the query's
 * shape is the sphere; the other shapes run the guest body.
 * `collision.sweep=0` turns it off; `collision.sweep_verify` holds every
 * answer to the guest's bodies and needs an exact host.
 */
#include "sweep_trace.hpp"
#include "x87_exact.h"

#include "guest_body.h"
#include "guest_call.hpp"
#include "guest_memory.h"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <lucent/cvar_c.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace x2::native {
namespace {

namespace exe = x2::symbols::xmen2;
using x2::guest::GuestCall;

constexpr const char *kModule = "XMen2.exe";
/* The deepest a replaced body pushes the x87 stack before its first pop. */
constexpr unsigned kPushes = 6u;
/* 0x005fd0f0's frame: the sweep state, under two saved registers. */
constexpr uint32_t kStateBelowEntry = 0x1bcu;
constexpr uint32_t kFrameBytes = kStateBelowEntry + 8u;
constexpr uint32_t kArgumentBytes = 8u;
constexpr uint32_t kNodeMax = offsetof(SweepNode, max);

/* The guest's trace object, `this` of the walk. */
struct SweepTrace {
  uint32_t vtable;
  uint32_t state;
  int32_t axis; /* the split axis, -1 or 2 outside the walk */
  uint8_t hit;
  uint8_t unused_0d[3];
  float split;
  uint32_t node;
};
static_assert(offsetof(SweepTrace, node) == 0x14);

struct SweepMesh {
  int32_t node_count;
  uint32_t triangle_count;
  uint32_t nodes;
  uint32_t triangles;
};

bool enabled() {
  static const bool on = lucent_cvar_flag("collision.sweep", 1) != 0;
  return on;
}
bool verifying() {
  static const bool on = x87_verify_requested("collision.sweep_verify") != 0;
  return on;
}

/* Every native answer held to the guest body that gives the same one. */
class SweepVerifier {
public:
  SweepVerifier(const CPU &cpu, uint32_t state) : cpu_(cpu), state_(state) {}

  void box(uint32_t node, bool missed) const {
    const uint32_t guest = GuestCall(cpu_).thiscall(
        exe::Sweep_MissesBox, state_, {node, node + kNodeMax});
    require("box", node, (guest & 0xffu) != 0u, missed);
  }

  void triangle(uint32_t address, const SweepCorners &corners,
                float time) const {
    /* The three corners and the five results, below the live stack. */
    CPU cpu = cpu_;
    cpu.reg[kX86pEsp] -= 0x80u;
    const uint32_t at = cpu.reg[kX86pEsp];
    guest_memory_write(at, &corners, sizeof corners);
    const uint32_t out = at + (uint32_t)sizeof corners;
    const uint32_t guest = GuestCall(cpu).cdecl_call(
        exe::SweepSphere_TestTriangle,
        {state_, at, at + 0xcu, at + 0x18u, out, out + 0xcu, out + 0x18u,
         out + 0x1cu, out + 0x20u});
    require("triangle", address, (guest & 0xffu) != 0u, time < 1.0f);
    require("triangle time", address, RD32(out + 0x18u),
            x2::guest::float_bits(time));
    note();
  }

  /* A walk that touched nothing changed nothing but the trace's own scratch, so
     the guest's walk can follow it from the same start. */
  void walk(uint32_t trace, const SweepTrace &before,
            uint32_t triangles) const {
    SweepTrace native;
    guest_memory_read(trace, &native, sizeof native);
    guest_memory_write(trace, &before, sizeof before);
    GuestCall(cpu_).thiscall(exe::Sweep_WalkNode, trace, {0u, 0u, triangles});
    SweepTrace guest;
    guest_memory_read(trace, &guest, sizeof guest);
    require("walk hit", trace, guest.hit, native.hit);
    require("walk axis", trace, (uint32_t)guest.axis, (uint32_t)native.axis);
    require("walk split", trace, x2::guest::float_bits(guest.split),
            x2::guest::float_bits(native.split));
    require("walk node", trace, guest.node, native.node);
  }

private:
  static void require(const char *what, uint32_t address, uint32_t guest,
                      uint32_t native) {
    if (guest == native) {
      return;
    }
    x2_log_error("collision.sweep_verify: %s 0x%08x: the guest answers %08x, "
                 "the native sweep %08x. sweep_trace.cpp is wrong; not "
                 "continuing.\n",
                 what, address, guest, native);
    std::abort();
  }

  static void note() {
    static uint64_t checked = 0;
    checked++;
    if ((checked & (checked - 1u)) == 0u) {
      x2_log_info("collision.sweep_verify: %llu triangles match the guest "
                  "body\n",
                  (unsigned long long)checked);
    }
  }

  const CPU &cpu_;
  uint32_t state_;
};

/* 0x00600020 and 0x005fd1e0 over one mesh. */
class SweepWalk {
public:
  SweepWalk(const CPU &cpu, uint32_t trace, uint32_t state)
      : cpu_(cpu), verify_(cpu, state), state_address_(state),
        trace_(*guest_memory_as<SweepTrace>(trace)),
        state_(*guest_memory_as<const SweepState>(state)),
        query_(*guest_memory_as<const SweepQuery>(state_.query)),
        mesh_(*guest_memory_as<const SweepMesh>(state_.mesh)) {}

  void visit(uint32_t index, uint32_t first, uint32_t count) {
    if (state_.done) {
      return;
    }
    const uint32_t address = mesh_.nodes + index * sizeof(SweepNode);
    const SweepNode &node = *guest_memory_as<const SweepNode>(address);
    trace_.node = address;
    if ((node.surface_all & query_.surface_required) !=
            query_.surface_required ||
        (node.surface_any & query_.surface_refused) != 0u) {
      return;
    }
    const bool missed = sweep_misses_box(state_, node.min, node.max);
    if (verifying()) {
      verify_.box(address, missed);
    }
    if (missed) {
      return;
    }
    const uint32_t high_child = index * 2u + 2u;
    if ((int32_t)high_child > mesh_.node_count) {
      trace_.hit |= (uint8_t)triangles(first, count);
      return;
    }
    /* Unsigned, for an axis the guest left outside the three. */
    trace_.axis = (uint32_t)trace_.axis + 1u > 2u ? 0 : trace_.axis + 1;
    const uint32_t half = (uint32_t)((int32_t)(count + 1u) >> 1);
    if (sweep_visits_low_child(state_, node, (unsigned)trace_.axis,
                               &trace_.split)) {
      visit(high_child - 1u, first, half);
      visit(high_child, first + half, count - half);
    } else {
      visit(high_child, first + half, count - half);
      visit(high_child - 1u, first, half);
    }
    if (--trace_.axis < 0) {
      trace_.axis = 2;
    }
  }

  /* Whether any triangle went back to the guest. */
  bool touched() const { return touched_; }

private:
  bool triangles(uint32_t first, uint32_t count) {
    bool hit = false;
    for (uint32_t i = 0; (int32_t)i < (int32_t)count; i++) {
      const uint32_t address =
          mesh_.triangles + (first + i) * sizeof(SweepTriangle);
      const SweepTriangle &triangle =
          *guest_memory_as<const SweepTriangle>(address);
      if (!sweep_tests_surface(query_, triangle.surface)) {
        continue;
      }
      const bool missed = sweep_misses_triangle(state_, triangle);
      if (missed && !verifying()) {
        continue;
      }
      const SweepCorners corners = sweep_unit_corners(state_, triangle);
      const float time =
          missed ? 1.0f : sweep_triangle_time(state_, query_, corners);
      if (verifying()) {
        verify_.triangle(address, corners, time);
      }
      if (!(time < 1.0f)) {
        continue;
      }
      touched_ = true;
      const uint32_t counted =
          GuestCall(cpu_).thiscall(exe::SweepSphere_Triangles, state_.shape_ops,
                                   {state_address_, first + i, 1u});
      if ((counted & 0xffu) != 0u) {
        hit = true;
        if (state_.done) {
          break;
        }
      }
    }
    return hit;
  }

  const CPU &cpu_;
  SweepVerifier verify_;
  uint32_t state_address_;
  bool touched_ = false;
  /* Guest memory, read again at every use: a counted hit rewrites it. */
  SweepTrace &trace_;
  const SweepState &state_;
  const SweepQuery &query_;
  const SweepMesh &mesh_;
};

/* thiscall trace(mesh, query), ret 8: AL = whether anything was hit. */
bool trace_mesh_native(CPU *C) {
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t trace = C->reg[kX86pEcx];
  const uint32_t mesh = RD32(esp + 4u);
  const uint32_t query = RD32(esp + 8u);
  if (!enabled() || !x87_guest_order_applies(&C->x87, kPushes) ||
      guest_memory_as<const SweepQuery>(query)->shape != kSweepShapeSphere ||
      /* The guest's first sphere trace installs the shape's vtable. */
      (RD32(exe::g_SweepOpsReady) & kSweepShapeSphere) == 0u) {
    return false;
  }
  const uint32_t state = esp - kStateBelowEntry;
  CPU inner = *C;
  inner.reg[kX86pEsp] = esp - kFrameBytes;
  GuestCall(inner).thiscall(exe::Sweep_Begin, state,
                            {query, mesh, exe::g_SweepSphereOps});
  SweepTrace &object = *guest_memory_as<SweepTrace>(trace);
  object.hit = 0u;
  object.axis = -1;
  object.state = state;
  const SweepTrace before = object;
  const uint32_t triangles =
      guest_memory_as<const SweepMesh>(mesh)->triangle_count;
  SweepWalk walk(inner, trace, state);
  walk.visit(0u, 0u, triangles);
  if (verifying() && !walk.touched()) {
    SweepVerifier(inner, state).walk(trace, before, triangles);
  }
  C->reg[kX86pEax] = object.hit;
  C->reg[kX86pEsp] = esp + 4u + kArgumentBytes;
  return true;
}

void override_trace_mesh(CPU *C) {
  if (!trace_mesh_native(C)) {
    x86_guest_body(C, kModule, exe::Sweep_TraceMesh);
  }
}

__attribute__((constructor)) void sweep_trace_register_override() {
  x86_register_override(kModule, exe::Sweep_TraceMesh, override_trace_mesh);
}

} // namespace
} // namespace x2::native
