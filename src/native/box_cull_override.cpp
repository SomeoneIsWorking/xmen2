/*
 * box_cull_override.cpp -- libIGSg.dll's box test as native overrides over
 * box_cull.cpp: the leaves 0x10047570 and 0x100478e0, and the driver at
 * 0x10047470 that calls them.
 *
 * THE DRIVER, `int box_test(traversal, box)`, cdecl, finds the current view
 * and projection matrices through two attribute stacks, has the traversal
 * recompute its composite matrix (0x10047440: view times projection, and the
 * two matrices it came from) only when either changed, and then runs the two
 * leaves on the box. Natively all of it is one crossing.
 *
 * Each override answers natively where the guest body could not have taken a
 * stack fault and runs at the game's own control word X86P_X87_CW_INIT
 * (x87_guest_order_applies); its answer is the guest's bits on an exact host
 * and the same operation order in doubles elsewhere (x87_exact.h). Otherwise,
 * and for a guard-band test over a value that is not finite, it runs the
 * guest body.
 *
 * THE CONTRACT is the functions' calling convention: the output buffer, EAX,
 * ESP, and the x87 TOP, tags, control and status words. Neither body leaves
 * anything else a caller can depend on -- the registers it pops keep values
 * nothing reads before the next push, and ECX/EDX are caller-saved scratch.
 *
 * `sg.box_cull_verify` re-runs the guest body after every native answer and
 * aborts on the first difference in that contract; it needs an exact host.
 * `sg.box_cull=0` turns the overrides off.
 *
 * A direct CALL to any of the three takes its native answer in place
 * (override_leaf.h); the cases that need the guest body, and every call while
 * verifying, decline and take the ordinary path.
 *
 * THE WALK. igTraversal::dispatch(node) runs the handler of the node's type,
 * igFrustCullNode for one that can be left out, which runs the driver on the
 * node's box and answers 0 for a box outside the view. A leaf over dispatch
 * gives that answer at once, with what the driver would have left behind; for
 * a box in view it declines and keeps the verdict for the driver, which the
 * guest's handler asks next (decomp docs/notes/scene_walk.md).
 */
#include "box_cull.h"
#include "ig_matrix.h"
#include "x87_exact.h"

#include "../gpu/gpu_shadow.h"

#include "guest_body.h"
#include "guest_memory.h"
#include "libigsg_symbols.hpp"
#include "override_leaf.h"
#include "x2_log.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include <lucent/cvar_c.h>

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace igsg = x2::symbols::libigsg;

#define LIBIGSG "libIGSg.dll"
#define LIBIGSG_PREFERRED_BASE 0x10000000u
/* The .rdata 0.0f corners multiplies the extents it leaves out by. */
/* classify's guard-band scale (.data) and the .rdata 1.0f it is compared
   with. */
/* The import slots of the two attribute-stack indices the driver reads. */
/* igFrustCullTraversal: its composite matrix, and the two matrices it was
   composed from. */
#define TRAVERSAL_ATTRIBUTES 0x34u
/* igTraversal: set while a callback sees each node first; its handlers. */
#define TRAVERSAL_CALLBACK 0x8u
#define TRAVERSAL_HANDLERS 0x1cu
/* igFrustCullTraversal's flags, and the one that has boxes tested. */
#define TRAVERSAL_CULL_FLAGS 0xe4u
#define CULL_BOXES 0x200u
#define NODE_BOUND 0xcu
#define NODE_TYPE 0x18u
#define LIST_DATA 0x10u
#define VIRTUAL_GET_META 0x50u
#define TRAVERSAL_COMPOSITE 0x1dcu
#define TRAVERSAL_COMPOSED_VIEW 0x21cu
#define TRAVERSAL_COMPOSED_PROJECTION 0x220u
/* The box's min and max, six floats. */
#define BOX_BOUNDS 0x8u
/* The deepest each body pushes the x87 stack before its first pop back; the
   driver's own pushes are one deep, under its callees'. */
#define CORNERS_PUSHES 6u
#define CLASSIFY_PUSHES 3u

/* -1 until first use, then the cvar's answer. */
static int s_enabled = -1;
static int s_verify = -1;
static uint32_t s_libigsg_base;
/* Verify mode's coverage: native answers checked, per function, and classify
   calls the guard band sent to the guest body. */
static uint64_t s_verified[3];
static uint64_t s_undecided;
/* The frustum the driver last tested a box against, prepared. */
static x2::native::BoxCullFrustum s_frustum;

static int enabled(void) {
  if (__builtin_expect(s_enabled < 0, 0)) {
    s_enabled = lucent_cvar_flag("sg.box_cull", 1) ? 1 : 0;
    s_verify = x87_verify_requested("sg.box_cull_verify");
  }
  return s_enabled;
}

static int native_exact(const CPU *C, unsigned pushes) {
  return enabled() && x87_guest_order_applies(&C->x87, pushes);
}

static void read_floats(uint32_t address, float *out, unsigned count) {
  guest_memory_read(address, out, count * sizeof *out);
}

static uint32_t libigsg_base(void) {
  if (__builtin_expect(!s_libigsg_base, 0)) {
    s_libigsg_base = x86_module_base(LIBIGSG);
    if (!s_libigsg_base) {
      x2_log_error("box_cull: %s is not mapped, yet its box-test override "
                   "ran; not continuing.\n",
                   LIBIGSG);
      abort();
    }
  }
  return s_libigsg_base;
}

/* A linked libIGSg address, where the module was placed. */
static uint32_t libigsg_mapped(uint32_t linked) {
  return libigsg_base() + (linked - LIBIGSG_PREFERRED_BASE);
}

/* The guest body on a copy of the state the override started from, which
   must end where the native answer did: the same EAX (not corners'), ESP,
   x87 control state, and `out_floats` output words. */
static void verify_or_abort(const CPU *C, uint32_t ep, uint32_t native_eax,
                            uint16_t native_status, uint32_t out,
                            const float *native_out, unsigned out_floats) {
  CPU guest = *C;
  x86_guest_body(&guest, LIBIGSG, ep);
  int same =
      guest.reg[kX86pEsp] == C->reg[kX86pEsp] + 4u &&
      guest.x87.top == C->x87.top &&
      memcmp(guest.x87.tag, C->x87.tag, sizeof guest.x87.tag) == 0 &&
      guest.x87.control == C->x87.control &&
      guest.x87.status == native_status &&
      (ep == igsg::FrustCull_BoxCorners || guest.reg[kX86pEax] == native_eax);
  unsigned word = 0;
  for (; same && word < out_floats; word++) {
    uint32_t native_word;
    memcpy(&native_word, &native_out[word], sizeof native_word);
    same = RD32(out + word * 4u) == native_word;
  }
  if (!same) {
    x2_log_error("sg.box_cull_verify: the native %s!0x%08x disagrees with "
                 "the guest body: eax %08x/%08x, esp %08x/%08x, x87 status "
                 "%04x/%04x, top %u/%u, output word %u of %u. box_cull.cpp is "
                 "wrong; not continuing.\n",
                 LIBIGSG, ep, native_eax, guest.reg[kX86pEax],
                 C->reg[kX86pEsp] + 4u, guest.reg[kX86pEsp], native_status,
                 guest.x87.status, C->x87.top, guest.x87.top,
                 word ? word - 1u : 0u, out_floats);
    abort();
  }
  s_verified[ep == igsg::FrustCull_TestBox
                 ? 2
                 : ep == igsg::FrustCull_ClassifyCorners]++;
  const uint64_t total = s_verified[0] + s_verified[1] + s_verified[2];
  if ((total & (total - 1u)) == 0u && (total & 0x5555555555555555ull)) {
    x2_log_info("sg.box_cull_verify: %llu native answers match the guest "
                "body (corners %llu, classify %llu, driver %llu; %llu calls "
                "undecided, run as guest body)\n",
                (unsigned long long)total, (unsigned long long)s_verified[0],
                (unsigned long long)s_verified[1],
                (unsigned long long)s_verified[2],
                (unsigned long long)s_undecided);
  }
}

/* The matrices the tops of two attribute stacks name, the view's and the
   projection's, found as the driver finds them: each stack's index is read
   through its import slot. */
struct AttributeMatrices {
  uint32_t view, projection;
};

static inline uint32_t matrix_stack(uint32_t which_of, uint32_t stacks,
                                    uint32_t slot) {
  const uint32_t index = RD32(RD32(RD32(slot)) + 8u);
  return RD32(stacks + RD32(which_of + index * 4u) * 4u);
}

static inline uint32_t stack_top_matrix(uint32_t which_of, uint32_t stacks,
                                        uint32_t slot) {
  const uint32_t stack = matrix_stack(which_of, stacks, slot);
  const uint32_t top = RD32(stack + 0x18u);
  uint32_t entry;
  if ((int32_t)top >= 0) {
    entry = RD32(RD32(stack + 0x10u) + top * 4u);
  } else if (RD32(stack + 8u) != 0u) {
    entry = RD32(RD32(stack + 0x10u) + RD32(stack + 8u) * 4u - 4u);
  } else {
    entry = RD32(stack + 0x14u);
  }
  return entry + 0xcu;
}

static AttributeMatrices attribute_matrices(uint32_t attributes) {
  const uint32_t which_of = RD32(attributes + 0x44u);
  const uint32_t stacks = RD32(RD32(attributes + 0x10u) + 0x10u);
  return {
      stack_top_matrix(which_of, stacks,
                       libigsg_mapped(igsg::imp_ViewMatrixAttrIndex)),
      stack_top_matrix(which_of, stacks,
                       libigsg_mapped(igsg::imp_ProjectionMatrixAttrIndex))};
}

/* A node outside the view may still drop its shadow into it. The shadow is
   looked for as far down as the node is high, which is where one that stands
   on the ground meets it, and SHADOW_DROP more for one that hangs above. */
static const float SHADOW_DROP = 100.0f;

/* While shadows are drawn: the way a caster's shadow takes per unit it falls,
   in clip space, and how much each side of a box adds to its height. */
struct ShadowFall {
  bool drawn;
  float path[4];
  float rise[3];
};
static ShadowFall s_fall;
/* The scene's up, in the camera's space. */
static float s_up[3];

/* A new pair of matrices is walked. The view stack's first is the camera's;
   the scene's transforms are pushed over it, already multiplied into it. */
static void follow_camera(uint32_t attributes, uint32_t view,
                          const float from_view[16],
                          const float projection[16]) {
  const uint32_t stack = matrix_stack(
      RD32(attributes + 0x44u), RD32(RD32(attributes + 0x10u) + 0x10u),
      libigsg_mapped(igsg::imp_ViewMatrixAttrIndex));
  if (RD32(stack + 8u) != 0u && RD32(RD32(stack + 0x10u)) + 0xcu == view) {
    gpu_shadow_set_view(from_view);
    memcpy(s_up, &from_view[8], sizeof s_up);
  }
  float light[3];
  s_fall.drawn = !s_verify && gpu_shadow_light(light);
  if (!s_fall.drawn) {
    return;
  }
  const float fall =
      -(light[0] * s_up[0] + light[1] * s_up[1] + light[2] * s_up[2]);
  s_fall.drawn = fall > 0.0f;
  for (unsigned lane = 0; s_fall.drawn && lane < 4u; lane++) {
    s_fall.path[lane] =
        (light[0] * projection[lane] + light[1] * projection[4u + lane] +
         light[2] * projection[8u + lane]) /
        fall;
  }
  for (unsigned axis = 0; axis < 3u; axis++) {
    const float *side = &from_view[axis * 4u];
    s_fall.rise[axis] =
        fabsf(side[0] * s_up[0] + side[1] * s_up[1] + side[2] * s_up[2]);
  }
}

/* Whether a box outside the view drops its shadow into it. */
static bool shadow_seen(const float bounds[6]) {
  if (!s_fall.drawn) {
    return false;
  }
  float drop = SHADOW_DROP, path[4];
  for (unsigned axis = 0; axis < 3u; axis++) {
    drop += s_fall.rise[axis] * (bounds[3u + axis] - bounds[axis]);
  }
  for (unsigned lane = 0; lane < 4u; lane++) {
    path[lane] = s_fall.path[lane] * drop;
  }
  return !x2::native::box_cull_sweep_outside(&s_frustum, bounds, path);
}

/* Each function's native answer: 1 when it answered the call, 0 when the
   guest body has to. Verify mode checks every answer against the guest body,
   so a leaf, which may not run guest code, declines while it is on. */
static int verifying(void) {
  (void)enabled();
  return s_verify;
}

static x2::native::BoxCullGuardBand guard_band(void) {
  return {x86_loadf32(libigsg_mapped(igsg::g_GuardBandScale)),
          x86_loadf32(libigsg_mapped(igsg::c_FloatOne))};
}

/* classify's whole answer over `corners`, guard band included;
   kBoxCullUndecided where only the guest body can say. `*status` is the x87
   status word the guest body would leave: its guard band compares. */
static x2::native::BoxCullVerdict classify_corners(const float *corners,
                                                   uint16_t *status) {
  const x2::native::BoxCullVerdict verdict =
      x2::native::box_cull_classify(corners);
  if (verdict != x2::native::kBoxCullUndecided) {
    return verdict;
  }
  const x2::native::BoxCullGuardBand guard = guard_band();
  const x2::native::BoxCullVerdict banded =
      x2::native::box_cull_guard_band(corners, guard);
  if (banded != x2::native::kBoxCullUndecided) {
    *status = x2::native::box_cull_guard_band_status(*status, guard);
  }
  return banded;
}

/* What the driver tests a traversal's boxes against, and what composing it
   leaves behind. */
struct WalkView {
  uint32_t traversal;
  /* The composite was computed from a changed pair, and is to be stored. */
  bool recomposed;
  AttributeMatrices from;
  float composite[16];
  x2::native::BoxCullGuardBand guard;
  float zero;
};

/* The driver's answer for one box of a view: kBoxCullUndecided where only the
   guest body can say. `status` is the x87 status word it leaves. */
struct BoxAnswer {
  WalkView view;
  uint32_t box;
  x2::native::BoxCullVerdict verdict;
  uint16_t status;
};

/* Fills `view` and prepares s_frustum for it, changing no guest state. */
static void view_boxes(uint32_t traversal, WalkView *view) {
  view->traversal = traversal;
  view->from = attribute_matrices(RD32(traversal + TRAVERSAL_ATTRIBUTES));
  view->recomposed =
      RD32(traversal + TRAVERSAL_COMPOSED_VIEW) != view->from.view ||
      RD32(traversal + TRAVERSAL_COMPOSED_PROJECTION) != view->from.projection;
  if (view->recomposed) {
    float from_view[16], projection[16];
    read_floats(view->from.view, from_view, 16u);
    read_floats(view->from.projection, projection, 16u);
    x2::native::ig_matrix44_multiply(view->composite, from_view, projection);
    follow_camera(RD32(traversal + TRAVERSAL_ATTRIBUTES), view->from.view,
                  from_view, projection);
  } else {
    read_floats(traversal + TRAVERSAL_COMPOSITE, view->composite, 16u);
  }
  view->guard = guard_band();
  view->zero = x86_loadf32(libigsg_mapped(igsg::c_FloatZero));
  if (!x2::native::box_cull_prepared_for(s_frustum, view->composite,
                                         view->guard, view->zero)) {
    x2::native::box_cull_prepare(&s_frustum, view->composite, view->guard,
                                 view->zero);
  }
}

/* The verdict on `box` in answer->view, the view s_frustum is prepared for,
   entered with the x87 status word `status`. */
static void answer_box(uint32_t box, uint16_t status, BoxAnswer *answer) {
  const WalkView &view = answer->view;
  float bounds[6];
  read_floats(box + BOX_BOUNDS, bounds, 6u);
  /* The driver keeps its corners to itself, so only the verdict must be the
     guest's: the bounded one where it is certain, the exact one otherwise. */
  x2::native::BoxCullVerdict verdict =
      x2::native::box_cull_bounded_verdict(&s_frustum, bounds);
  if (verdict == x2::native::kBoxCullUndecided) {
    float extent[3];
    float corners[x2::native::BOX_CULL_CORNER_FLOATS];
    x2::native::box_cull_extent(extent, bounds);
    x2::native::box_cull_corners(corners, bounds, extent, view.composite,
                                 view.zero);
    verdict = classify_corners(corners, &status);
  } else if (verdict == x2::native::kBoxCullCrossesGuardBand ||
             verdict == x2::native::kBoxCullInsideGuardBand) {
    status = x2::native::box_cull_guard_band_status(status, view.guard);
  }
  /* Its shadow is still seen: walked as a box at the view's edge is. */
  if (verdict == x2::native::kBoxCullOutside && shadow_seen(bounds)) {
    verdict = x2::native::kBoxCullCrossesGuardBand;
    status = x2::native::box_cull_guard_band_status(status, view.guard);
  }
  answer->box = box;
  answer->status = status;
  answer->verdict = verdict;
}

/* What the driver leaves behind besides its verdict. */
static void leave_answer(CPU *C, const WalkView &view, uint16_t status) {
  if (view.recomposed) {
    guest_memory_write(view.traversal + TRAVERSAL_COMPOSITE, view.composite,
                       sizeof view.composite);
    WR32(view.traversal + TRAVERSAL_COMPOSED_VIEW, view.from.view);
    WR32(view.traversal + TRAVERSAL_COMPOSED_PROJECTION, view.from.projection);
  }
  C->x87.status = status;
}

/* The answer dispatch's leaf worked out for a node it declined, for the
   driver call that follows. */
static BoxAnswer s_walk;
static bool s_walk_holds;

static int driver_native(CPU *C) {
  if (!native_exact(C, CORNERS_PUSHES)) {
    return 0;
  }
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t traversal = RD32(esp + 4u);
  const uint32_t box = RD32(esp + 8u);
  if (!s_walk_holds || s_walk.view.traversal != traversal ||
      s_walk.box != box) {
    view_boxes(traversal, &s_walk.view);
    answer_box(box, C->x87.status, &s_walk);
  }
  s_walk_holds = false;
  if (s_walk.verdict == x2::native::kBoxCullUndecided) {
    s_undecided += (uint64_t)s_verify;
    return 0;
  }
  if (s_verify) {
    verify_or_abort(C, igsg::FrustCull_TestBox, (uint32_t)s_walk.verdict,
                    s_walk.status, traversal + TRAVERSAL_COMPOSITE,
                    s_walk.view.composite, 16u);
  }
  leave_answer(C, s_walk.view, s_walk.status);
  C->reg[kX86pEax] = (uint32_t)s_walk.verdict;
  C->reg[kX86pEsp] = esp + 4u;
  return 1;
}

/* Whether igFrustCullNode would test `bound` as it is: its getMeta, here the
   ordinary `MOV EAX, [meta]; RET`, answers igAABox's. The class is its table
   of virtuals, so one yes stands for every bound with the same table. */
static bool bound_is_a_box(uint32_t bound) {
  static uint32_t s_box_virtuals;
  const uint32_t virtuals = RD32(bound);
  if (virtuals == s_box_virtuals) {
    return true;
  }
  const uint32_t get_meta = RD32(virtuals + VIRTUAL_GET_META);
  if (RD8(get_meta) != 0xa1u || RD8(get_meta + 5u) != 0xc3u ||
      RD32(RD32(get_meta + 1u)) !=
          RD32(RD32(libigsg_mapped(igsg::imp_AABoxMeta)))) {
    return false;
  }
  s_box_virtuals = virtuals;
  return true;
}

/* The box igFrustCullNode would test for `node`, or 0 when another handler
   takes the node, or its bound is no box. */
static uint32_t box_of_node(uint32_t handlers, uint32_t node) {
  if (RD32(handlers + RD32(node + NODE_TYPE) * 4u) !=
      libigsg_mapped(igsg::FrustCull_Node)) {
    return 0u;
  }
  const uint32_t bound = RD32(node + NODE_BOUND);
  return bound && bound_is_a_box(bound) ? bound : 0u;
}

/* The nodes and their boxes are all over memory, and waiting for them is most
   of what the walk costs: the children after `at` are asked for early, the
   nodes first and, once a node is here, its box. */
static void ask_for_children(uint32_t at, uint32_t end) {
  if (end - at > 8u) {
    __builtin_prefetch(guest_memory_const_pointer(RD32(at + 8u)));
  }
  if (end - at > 4u) {
    __builtin_prefetch(
        guest_memory_const_pointer(RD32(RD32(at + 4u) + NODE_BOUND)));
  }
}

/* igTraversal::dispatch, thiscall with the node its one argument: completed
   for a node igFrustCullNode would leave out, and, called from
   igTraverseGroup, for the children after it that are left out too. While
   verifying it only holds its answer, which the driver then compares with the
   guest's; an answer the driver was never asked for means the guest took
   another way. */
static int dispatch_leaf(CPU *C) {
  if (!native_exact(C, CORNERS_PUSHES)) {
    return 0;
  }
  if (s_verify && s_walk_holds) {
    x2_log_error("sg.box_cull_verify: the walk expected the box 0x%08x to be "
                 "tested and the guest did not test it.\n",
                 s_walk.box);
    abort();
  }
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t traversal = C->reg[kX86pEcx];
  if (RD8(traversal + TRAVERSAL_CALLBACK) != 0u ||
      !(RD32(traversal + TRAVERSAL_CULL_FLAGS) & CULL_BOXES)) {
    s_walk_holds = false;
    return 0;
  }
  const uint32_t handlers =
      RD32(RD32(traversal + TRAVERSAL_HANDLERS) + LIST_DATA);
  /* The child's place in its group, and the group's end; no more than the one
     child for another caller. */
  const bool in_group =
      RD32(esp) == libigsg_mapped(igsg::TraverseGroup_Visited);
  uint32_t at = in_group ? C->reg[kX86pEsi] : 0u;
  const uint32_t end = in_group ? C->reg[kX86pEdi] : 0u;
  if (in_group) {
    ask_for_children(at, end);
  }
  uint32_t box = box_of_node(handlers, RD32(esp + 4u));
  if (!box) {
    s_walk_holds = false;
    return 0;
  }
  /* The child a run stopped at is asked for next, its answer already held. */
  if (!s_walk_holds || s_walk.view.traversal != traversal ||
      s_walk.box != box) {
    view_boxes(traversal, &s_walk.view);
    answer_box(box, C->x87.status, &s_walk);
  }
  s_walk_holds = true;
  if (s_verify || s_walk.verdict != x2::native::kBoxCullOutside) {
    return 0;
  }
  uint16_t status = s_walk.status;
  s_walk_holds = false;
  while (in_group && end - at > 4u) {
    ask_for_children(at + 4u, end);
    box = box_of_node(handlers, RD32(at + 4u));
    if (!box) {
      break;
    }
    answer_box(box, status, &s_walk);
    if (s_walk.verdict != x2::native::kBoxCullOutside) {
      s_walk_holds = true;
      break;
    }
    status = s_walk.status;
    at += 4u;
  }
  leave_answer(C, s_walk.view, status);
  s_walk.view.recomposed = false;
  if (in_group) {
    C->reg[kX86pEsi] = at;
  }
  C->reg[kX86pEax] = 0u;
  C->reg[kX86pEsp] = esp + 8u;
  return 1;
}

static int corners_native(CPU *C) {
  if (!native_exact(C, CORNERS_PUSHES)) {
    return 0;
  }
  const uint32_t esp = C->reg[kX86pEsp];
  const uint32_t out = RD32(esp + 4u);
  float min[3];
  float extent[3];
  float matrix[16];
  float corners[x2::native::BOX_CULL_CORNER_FLOATS];
  read_floats(RD32(esp + 8u), min, 3u);
  read_floats(RD32(esp + 12u), extent, 3u);
  read_floats(RD32(esp + 16u), matrix, 16u);
  x2::native::box_cull_corners(corners, min, extent, matrix,
                               x86_loadf32(libigsg_mapped(igsg::c_FloatZero)));
  for (unsigned i = 0; i < x2::native::BOX_CULL_CORNER_FLOATS; i++) {
    uint32_t word;
    memcpy(&word, &corners[i], sizeof word);
    WR32(out + i * 4u, word);
  }
  if (s_verify) {
    verify_or_abort(C, igsg::FrustCull_BoxCorners, C->reg[kX86pEax],
                    C->x87.status, out, corners,
                    x2::native::BOX_CULL_CORNER_FLOATS);
  }
  C->reg[kX86pEsp] = esp + 4u;
  return 1;
}

static int classify_native(CPU *C) {
  if (!native_exact(C, CLASSIFY_PUSHES)) {
    return 0;
  }
  const uint32_t esp = C->reg[kX86pEsp];
  float corners[x2::native::BOX_CULL_CORNER_FLOATS];
  read_floats(RD32(esp + 4u), corners, x2::native::BOX_CULL_CORNER_FLOATS);
  uint16_t status = C->x87.status;
  const x2::native::BoxCullVerdict verdict = classify_corners(corners, &status);
  if (verdict == x2::native::kBoxCullUndecided) {
    s_undecided += (uint64_t)s_verify;
    return 0;
  }
  if (s_verify) {
    verify_or_abort(C, igsg::FrustCull_ClassifyCorners, (uint32_t)verdict,
                    status, 0u, NULL, 0u);
  }
  C->x87.status = status;
  C->reg[kX86pEax] = (uint32_t)verdict;
  C->reg[kX86pEsp] = esp + 4u;
  return 1;
}

static int driver_leaf(CPU *C) { return !verifying() && driver_native(C); }
static int corners_leaf(CPU *C) { return !verifying() && corners_native(C); }
static int classify_leaf(CPU *C) { return !verifying() && classify_native(C); }

void x2_override_10047470(CPU *C) {
  if (!driver_native(C)) {
    x86_guest_body(C, LIBIGSG, igsg::FrustCull_TestBox);
  }
}

void x2_override_10047570(CPU *C) {
  if (!corners_native(C)) {
    x86_guest_body(C, LIBIGSG, igsg::FrustCull_BoxCorners);
  }
}

void x2_override_100478e0(CPU *C) {
  if (!classify_native(C)) {
    x86_guest_body(C, LIBIGSG, igsg::FrustCull_ClassifyCorners);
  }
}

__attribute__((constructor)) static void box_cull_register_overrides(void) {
  x86_register_override("libIGSg.dll", igsg::FrustCull_TestBox,
                        x2_override_10047470);
  x86_register_override("libIGSg.dll", igsg::FrustCull_BoxCorners,
                        x2_override_10047570);
  x86_register_override("libIGSg.dll", igsg::FrustCull_ClassifyCorners,
                        x2_override_100478e0);
  x86_register_override_leaf("libIGSg.dll", igsg::FrustCull_TestBox,
                             driver_leaf);
  x86_register_override_leaf("libIGSg.dll", igsg::FrustCull_BoxCorners,
                             corners_leaf);
  x86_register_override_leaf("libIGSg.dll", igsg::FrustCull_ClassifyCorners,
                             classify_leaf);
  x86_register_guest_leaf("libIGSg.dll", igsg::Traversal_Dispatch,
                          dispatch_leaf);
}
