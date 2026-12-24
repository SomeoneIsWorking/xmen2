/* The shipping computeMatrix_Dx override, driven at its CPU/guest-memory ABI.
 */
#include "gpu_matrix.h"
#include "guest_memory.h"
#include "override_leaf.h"
#include "ui_transform.h"
#include "x86rt.h"

#include "platform_mman.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int native_stubs_registered(const char *module, uint32_t linked_ep);
x86_override_leaf_fn native_stubs_leaf(const char *module, uint32_t linked_ep);

#define GUEST_PAGE 0x71000000u
#define GUEST_STACK (GUEST_PAGE + 0x100u)
#define OUTPUT_REF (GUEST_PAGE + 0x200u)
#define OUTPUT_MATRIX (GUEST_PAGE + 0x300u)
#define INPUT_MATRIX (GUEST_PAGE + 0x400u)
/* The engine's "constant matrix made" byte, libIGGfx 0x10187fc5. */
#define READY (GUEST_PAGE + 0x500u)
/* Past the one mapped page: the guest memory owner refuses to read it. */
#define UNMAPPED_MATRIX (GUEST_PAGE + 0x2000u)

enum { TEST_PROJECTION = 0, TEST_WORLD = 1, TEST_VIEW = 14 };

static int failures;
static int matrix_readable = 1;
static int mutate_super_context;
static int pre_super_publish;
static float super_diagonal;

uint32_t x86_module_base(const char *) { return READY - 0x187fc5u; }

static void check(int condition, const char *what) {
  if (!condition) {
    printf("  FAIL  %s\n", what);
    failures++;
  } else {
    printf("  pass  %s\n", what);
  }
}

static void guest_body_1003ec10(CPU *C) {
  float ignored[16];
  unsigned i;

  /* The wrapper must have invalidated the selector before it enters the
     original body, even when the previous set was complete. */
  pre_super_publish =
      x2::native::ui_transform_current(C->reg[kX86pEcx], ignored);

  if (!matrix_readable) {
    WR32(OUTPUT_REF, UNMAPPED_MATRIX);
    return;
  }
  WR32(OUTPUT_REF, OUTPUT_MATRIX);
  for (i = 0; i < 16; i++)
    *(float *)guest_memory_pointer(OUTPUT_MATRIX + i * sizeof(float)) =
        i % 5u == 0 ? super_diagonal : 0.0f;
  if (mutate_super_context)
    C->reg[kX86pEcx] = 0xeeeeeeeeu;
}

static void capture(CPU *cpu, uint32_t context, uint32_t selector,
                    float diagonal) {
  memset(cpu, 0, sizeof *cpu);
  WR32(GUEST_STACK, 0xfeedfaceu);
  WR32(GUEST_STACK + 4u, selector);
  WR32(GUEST_STACK + 8u, OUTPUT_REF);
  cpu->reg[kX86pEsp] = GUEST_STACK;
  cpu->reg[kX86pEcx] = context;
  super_diagonal = diagonal;
  pre_super_publish = -1;
  x2::native::ui_transform_compute_matrix(cpu);
}

static int diagonal_is(const float matrix[16], float diagonal) {
  unsigned i;
  for (i = 0; i < 16; i++) {
    float want = i % 5u == 0 ? diagonal : 0.0f;
    if (matrix[i] != want)
      return 0;
  }
  return 1;
}

/* The leaf on one call of computeMatrix_Dx, entered as its CALL would. */
static int leaf_call(CPU *cpu, uint32_t context, uint32_t selector,
                     uint32_t input, float diagonal) {
  memset(cpu, 0, sizeof *cpu);
  WR32(OUTPUT_REF, 0u);
  WR32(GUEST_STACK, 0xfeedfaceu);
  WR32(GUEST_STACK + 4u, selector);
  WR32(GUEST_STACK + 8u, OUTPUT_REF);
  WR32(GUEST_STACK + 0xcu, input);
  cpu->reg[kX86pEsp] = GUEST_STACK;
  cpu->reg[kX86pEcx] = context;
  for (unsigned i = 0; i < 16; i++)
    *(float *)guest_memory_pointer(INPUT_MATRIX + i * sizeof(float)) =
        i % 5u == 0 ? diagonal : 0.0f;
  return native_stubs_leaf("libIGGfx.dll", 0x1003ec10u)(cpu);
}

static void check_leaf(uint32_t context) {
  CPU cpu;
  float mvp[16];

  WR8(READY, 0);
  check(!leaf_call(&cpu, context, TEST_WORLD, INPUT_MATRIX, 3.0f) &&
            cpu.reg[kX86pEsp] == GUEST_STACK && RD32(OUTPUT_REF) == 0u,
        "the first call of all is left to the body, untouched");

  WR8(READY, 1);
  capture(&cpu, context, TEST_PROJECTION, 2.0f);
  capture(&cpu, context, TEST_VIEW, 5.0f);
  check(leaf_call(&cpu, context, TEST_WORLD, INPUT_MATRIX, 3.0f) &&
            RD32(OUTPUT_REF) == INPUT_MATRIX &&
            cpu.reg[kX86pEax] == OUTPUT_REF &&
            cpu.reg[kX86pEdx] == INPUT_MATRIX &&
            cpu.reg[kX86pEcx] == ((context & ~0xffu) | 1u) &&
            cpu.reg[kX86pEsp] == GUEST_STACK + 0x14u,
        "a world matrix is answered with the input's own address");
  check(x2::native::ui_transform_current(context, mvp) &&
            diagonal_is(mvp, 30.0f),
        "and is retained for the text plane");
  check(leaf_call(&cpu, context, 10u, INPUT_MATRIX, 7.0f) &&
            leaf_call(&cpu, context, 13u, INPUT_MATRIX, 7.0f) &&
            x2::native::ui_transform_current(context, mvp) &&
            diagonal_is(mvp, 30.0f),
        "selectors 10 to 13 are answered and retain nothing");
  check(!leaf_call(&cpu, context, TEST_PROJECTION, INPUT_MATRIX, 7.0f) &&
            !leaf_call(&cpu, context, 2u, INPUT_MATRIX, 7.0f) &&
            !leaf_call(&cpu, context, 9u, INPUT_MATRIX, 7.0f) &&
            !leaf_call(&cpu, context, TEST_VIEW, INPUT_MATRIX, 7.0f) &&
            !leaf_call(&cpu, context, TEST_WORLD, UNMAPPED_MATRIX, 7.0f) &&
            cpu.reg[kX86pEsp] == GUEST_STACK && RD32(OUTPUT_REF) == 0u,
        "a converted or unreadable matrix is left to the body");
}

int main(void) {
  static const uint32_t context_a = 0x11111111u;
  static const uint32_t context_b = 0x22222222u;
  CPU cpu;
  float mvp[16];
  if (guest_memory_init() != 0 ||
      guest_memory_map_fixed(GUEST_PAGE, 0x1000u,
                             x2::native::kProtRead | x2::native::kProtWrite) !=
          0) {
    fprintf(stderr,
            "test_ui_transform: could not map the guest page at "
            "0x%08x\n",
            GUEST_PAGE);
    return 1;
  }

  check(native_stubs_registered("libIGGfx.dll", 0x1003ec10u),
        "the override registers the RE'd computeMatrix_Dx entry");

  capture(&cpu, context_a, TEST_PROJECTION, 2.0f);
  capture(&cpu, context_a, TEST_WORLD, 3.0f);
  capture(&cpu, context_a, TEST_VIEW, 5.0f);
  check(x2::native::ui_transform_current(context_a, mvp) &&
            diagonal_is(mvp, 30.0f),
        "one context publishes its complete world/view/projection product");

  matrix_readable = 0;
  capture(&cpu, context_a, TEST_PROJECTION, 7.0f);
  check(pre_super_publish == 0,
        "a selector is invalid before the original compute body runs");
  check(!x2::native::ui_transform_current(context_a, mvp),
        "an unreadable replacement cannot leave the stale selector valid");
  matrix_readable = 1;

  capture(&cpu, context_a, TEST_PROJECTION, 7.0f);
  check(x2::native::ui_transform_current(context_a, mvp) &&
            diagonal_is(mvp, 105.0f),
        "a readable replacement restores the same context's complete set");

  mutate_super_context = 1;
  capture(&cpu, context_b, TEST_PROJECTION, 11.0f);
  mutate_super_context = 0;
  check(!x2::native::ui_transform_current(context_a, mvp) &&
            !x2::native::ui_transform_current(context_b, mvp),
        "changing visual context clears every matrix from the prior one");

  capture(&cpu, context_b, TEST_WORLD, 13.0f);
  capture(&cpu, context_b, TEST_VIEW, 17.0f);
  check(x2::native::ui_transform_current(context_b, mvp) &&
            diagonal_is(mvp, 2431.0f),
        "the context key is captured before the super-call mutates ECX");

  capture(&cpu, context_a, 99u, 1.0f);
  check(!x2::native::ui_transform_current(context_b, mvp),
        "even an untracked selector on another context prevents mixing");

  check_leaf(context_a);

  printf("  the report reads:\n");
  x2::native::ui_transform_report();
  printf("\ntest_ui_transform: %d failure(s)\n", failures);
  return failures ? 1 : 0;
}

/*
 * The retail bodies these tests super-call into. Production reaches them
 * through x86_guest_body, so the test models the same seam rather than a
 * symbol per function -- and an entry point this test does not model is a
 * FAILURE that names itself, never a silent return.
 */
void x86_guest_body(CPU *C, const char *module, uint32_t linked_ep) {
  if (linked_ep == 0x1003ec10u && !strcmp(module, "libIGGfx.dll")) {
    guest_body_1003ec10(C);
    return;
  }
  fprintf(stderr,
          "%s: x86_guest_body(%s, 0x%08x) is not modelled by this test.\n",
          "test_ui_transform.cpp", module, linked_ep);
  abort();
}
