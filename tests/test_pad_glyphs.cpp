#include "button_look.h"
#include "dinput_pad.h"
#include "environment.h"
#include "guest_memory.h"
#include "pad_glyph_codes.h"
#include "pad_glyphs.h"
#include "process_environment.h"
#include "prompt_glyphs.h"
#include "prompt_labels.h"
#include "retail_front_end.hpp"
#include "runtime_cvars.h"
#include "x86rt.h"
#include "x86rt_native.h"

#include "platform_mman.h"
#include "platform_posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#define SIZE 0x00700000u
#define BUFFER_RVA 0x0066aec8u
#define CONTROLLER0_RVA 0x00668f40u
#define ALT_SLOT 1u

static uint32_t mapped_base;
static X86Module module = {.name = "XMen2",
                           .base = &mapped_base,
                           .preferred = 0x00400000u,
                           .size = SIZE};
static int real_calls, reader_calls;
static uint32_t g_object;
static uint32_t g_heap_next;
static int active_pad = 0;
static int host_pad_for_slot[10];

uint32_t guest_malloc(uint32_t bytes) {
  uint32_t result;
  if (!g_heap_next)
    g_heap_next = mapped_base + 0x500000u;
  result = g_heap_next;
  g_heap_next += (bytes + 15u) & ~15u;
  return result;
}

X86Module *x86_modules(void) { return &module; }
namespace x2::native {
int dinput8_controller_host_pad_for_slot(int controller_slot) {
  return controller_slot >= 0 && controller_slot < 10
             ? host_pad_for_slot[controller_slot]
             : -1;
}
} // namespace x2::native
x2::native::PadMake dinput_pad_make(int pad) {
  return pad == 1 ? x2::native::PadMake::Xbox
                  : x2::native::PadMake::PlayStation;
}
namespace x2::input {
int player_input_pad_is_active_source(int pad) { return pad == active_pad; }
} // namespace x2::input
static uint32_t menu_up;
uint32_t x2::retail::FrontEnd::active_menu_object(const CPU &) {
  return menu_up;
}
/* What the original answers for a key, when the test has named one. */
static uint32_t g_key_name;
static void guest_body_006281f0(CPU *c) {
  real_calls++;
  if (g_key_name) {
    c->reg[kX86pEax] = g_key_name;
    c->reg[kX86pEsp] += 12u;
    return;
  }
  c->reg[kX86pEax] = 0x12345678u;
  c->reg[kX86pEsp] += 12u;
}
/* FUN_006294b0(row, slot, *kind, *code) -- the label's binding reader. The
   stub answers with a keyboard binding, so a super-call is visible as "the
   keyboard won" and the override's answer is visible as the pad. */
static void guest_body_006294b0(CPU *c) {
  uint32_t out_kind = RD32(c->reg[kX86pEsp] + 0xcu),
           out_code = RD32(c->reg[kX86pEsp] + 0x10u);
  reader_calls++;
  if (out_kind)
    WR32(out_kind, 1u); /* keyboard */
  if (out_code)
    WR32(out_code, 0x1cu); /* DIK Return */
  c->reg[kX86pEsp] += 4u + 0x10u;
}
void x86_guest_call_args(CPU *c, uint32_t target, uint32_t pop) {
  (void)c;
  (void)target;
  (void)pop;
  abort(); /* the label path writes none */
}
/* FUN_00619e30 -- the label builder. The stub composes "[%s]" into the guest
   buffer exactly as the original's sprintf does, from a name the test picks. */
static uint32_t g_label_name;
static void guest_body_00619e30(CPU *c) {
  uint32_t out = mapped_base + BUFFER_RVA;
  uint32_t i = 0, ch;
  WR8(out, (uint8_t)'[');
  for (i = 0; (ch = RD8(g_label_name + i)) != 0; i++)
    WR8(out + 1u + i, (uint8_t)ch);
  WR8(out + 1u + i, (uint8_t)']');
  WR8(out + 2u + i, 0);
  c->reg[kX86pEax] = out;
  c->reg[kX86pEsp] += 4u; /* cdecl: the caller cleans its arg */
}
/* FUN_004bd720 -- the token resolver prompt_labels.cpp probes for its consumer
   census. This test drives the label builder directly and never goes through
   the resolver, so reaching this body means the test exercised a path it does
   not model: say so rather than returning a plausible-looking pointer. */
static void guest_body_004bd720(CPU *c) {
  (void)c;
  fprintf(stderr, "test_pad_glyphs: the token resolver FUN_004bd720 was "
                  "entered, but this test does not model it.\n");
  abort();
}
void x86_seg_unset(const char *seg) {
  (void)seg;
  abort();
}
__thread uint32_t g_fsbase, g_gsbase;

void x2_override_006281f0(CPU *c);
void x2_override_006294b0(CPU *c);

/* Build a label from `name` and return what the override left in the buffer. */
static const char *label_after(const char *name) {
  CPU c = {0};
  uint32_t stack = mapped_base + 0x4000u, p = mapped_base + 0x4100u;
  uint32_t i;
  for (i = 0; name[i]; i++)
    WR8(p + i, (uint8_t)name[i]);
  WR8(p + i, 0);
  g_label_name = p;
  WR32(stack, 0xfeedfaceu);
  WR32(stack + 4u, 7u); /* the action id; the stub ignores it */
  c.reg[kX86pEsp] = stack;
  x2::native::override_00619e30(&c);
  return guest_memory_as<const char>(c.reg[kX86pEax]);
}

/* The prompt of key `code`, which the keyboard's layout names `name`. */
static const char *key_label(const char *name, uint32_t code) {
  static char named[64];
  CPU c = {0};
  const uint32_t stack = mapped_base + 0x1000u;
  g_key_name = mapped_base + 0x4200u;
  for (uint32_t i = 0; i <= strlen(name); i++)
    WR8(g_key_name + i, (uint8_t)name[i]);
  WR32(stack, 0xfeedfaceu);
  WR32(stack + 4u, 1u);
  WR32(stack + 8u, code);
  c.reg[kX86pEsp] = stack;
  x2_override_006281f0(&c);
  g_key_name = 0;
  snprintf(named, sizeof named, "%s",
           guest_memory_as<const char>(c.reg[kX86pEax]));
  return label_after(named);
}

/* Write a binding straight into the guest table, using the ABI
   input_bindings.cpp states: element = object + (row*4 + slot)*12, kind at +4,
   code at +8. */
static void put_binding(uint32_t row, uint32_t slot, uint32_t kind,
                        uint32_t code) {
  uint32_t at = g_object + (row * 4u + slot) * 12u;
  WR32(at + 4u, kind);
  WR32(at + 8u, code);
}

/* Ask the label reader for a row and report what it answered. */
static int reader_says(uint32_t row, uint32_t *kind, uint32_t *code,
                       int want_super) {
  CPU c = {0};
  uint32_t stack = mapped_base + 0x2000u;
  int before = reader_calls;
  WR32(stack, 0xfeedfaceu);
  WR32(stack + 4u, row);
  WR32(stack + 8u, 2u); /* slot 2, the label's first choice */
  WR32(stack + 0xcu, mapped_base + 0x3000u);
  WR32(stack + 0x10u, mapped_base + 0x3004u);
  c.reg[kX86pEsp] = stack;
  c.reg[kX86pEcx] = g_object; /* __thiscall: the binding object */
  x2_override_006294b0(&c);
  if (c.reg[kX86pEsp] != stack + 0x14u)
    return 0;
  if ((reader_calls - before != 0) != (want_super != 0))
    return 0;
  *kind = RD32(mapped_base + 0x3000u);
  *code = RD32(mapped_base + 0x3004u);
  return 1;
}

static int check_call(uint32_t kind, uint32_t code, uint32_t want,
                      int want_real) {
  CPU c = {0};
  uint32_t *stack = guest_memory_as<uint32_t>(mapped_base + 0x1000u);
  int before = real_calls;
  stack[0] = 0xfeedfaceu;
  stack[1] = kind;
  stack[2] = code;
  c.reg[kX86pEsp] = mapped_base + 0x1000u;
  x2_override_006281f0(&c);
  if (c.reg[kX86pEsp] != mapped_base + 0x100cu ||
      real_calls - before != want_real)
    return 0;
  if (want_real)
    return c.reg[kX86pEax] == 0x12345678u;
  return c.reg[kX86pEax] == mapped_base + BUFFER_RVA &&
         RD8(c.reg[kX86pEax]) == want && RD8(c.reg[kX86pEax] + 1u) == 0;
}

int main(int argc, char **argv) {
  int ok;
  (void)argc;
  if (guest_memory_init() != 0 ||
      guest_memory_map_any(0x10000000u, 0x70000000u, 0x01000000u, SIZE,
                           x2::native::kProtRead | x2::native::kProtWrite,
                           &mapped_base) != 0) {
    perror("test_pad_glyphs guest map");
    return 1;
  }
  memset(host_pad_for_slot, 0xff, sizeof host_pad_for_slot);
  host_pad_for_slot[0] = 1; /* guest slot 0 is Xbox-family host pad 1 */
  host_pad_for_slot[1] = 0; /* guest slot 1 is generic host pad 0 */
  if (argc == 2 && strcmp(argv[1], "--disabled") == 0) {
    process_environment_set("X2_PROMPT_GLYPHS", "0");
    process_environment_set("X2_PAD_GLYPHS", nullptr);
    x2::config::runtime_config_init(0, NULL);
    ok = check_call(3, 0x15, 0, 1);
    printf("pad glyph disabled gate: %s\n", ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
  }

  process_environment_set("X2_PROMPT_GLYPHS", "1");
  x2::config::runtime_config_init(0, NULL);
  ok = check_call(3, 0x15, 0x80, 0) && /* A */
       check_call(3, 0x1f, 0x86, 0) && /* LT */
       check_call(3, 0x20, 0x87, 0) && /* RT */
       /* One glyph PER d-pad direction. Checking that each POV code
          returns SOME glyph is what the old single-icon mapping already
          did; what separates the two is that the four must DIFFER (#88). */
       check_call(3, 0x11, X2_PAD_GLYPH_DPAD_RIGHT, 0) &&
       check_call(3, 0x12, X2_PAD_GLYPH_DPAD_LEFT, 0) &&
       check_call(3, 0x13, X2_PAD_GLYPH_DPAD_DOWN, 0) &&
       check_call(3, 0x14, X2_PAD_GLYPH_DPAD_UP, 0) &&
       /* The stick directions, one glyph each; Y+ is DOWN (#184). */
       check_call(3, 1, X2_PAD_GLYPH_LS_RIGHT, 0) &&
       check_call(3, 2, X2_PAD_GLYPH_LS_LEFT, 0) &&
       check_call(3, 3, X2_PAD_GLYPH_LS_DOWN, 0) &&
       check_call(3, 4, X2_PAD_GLYPH_LS_UP, 0) &&
       check_call(3, 7, X2_PAD_GLYPH_RS_RIGHT, 0) &&
       check_call(3, 8, X2_PAD_GLYPH_RS_LEFT, 0) &&
       check_call(3, 9, X2_PAD_GLYPH_RS_DOWN, 0) &&
       check_call(3, 10, X2_PAD_GLYPH_RS_UP, 0) &&
       check_call(3, 0x1d, X2_PAD_GLYPH_LS, 0) &&
       check_call(3, 0x1e, X2_PAD_GLYPH_RS, 0) &&
       check_call(4, 0x15, 0x80, 0) && /* another make's */
       check_call(5, 0x15, 0, 1);      /* unresolved guest slot */
  if (!ok) {
    fprintf(stderr, "pad glyph shipping-wrapper checks FAILED\n");
    return 1;
  }
  /* And no two codes in the whole vocabulary share a glyph: a prompt that
     draws the same picture for two different bindings is the defect, and
     one pair of it is as wrong as four. */
  {
    uint8_t seen[256];
    unsigned code, distinct = 0, collisions = 0;
    memset(seen, 0, sizeof seen);
    for (code = 1u; code <= 0x20u; code++) {
      uint8_t g = x2::native::pad_glyph_code(code);
      if (!g)
        continue;
      if (seen[g]++) {
        fprintf(stderr, "pad glyph: code 0x%02x reuses glyph 0x%02x\n", code,
                g);
        collisions++;
      }
      distinct++;
    }
    printf("pad glyph vocabulary: %u code(s) map to a glyph, %u "
           "collision(s)\n",
           distinct, collisions);
    if (collisions)
      return 1;
  }
  /*
   * The label-selection half. Without it the naming override above can be
   * perfectly correct and never appear: FUN_00619e30 asks for slot 2 first,
   * and slot 2 of the set it reads is where the game puts its own menu keys
   * (row 4 slot 2 is Return), so the keyboard always wins with a pad in
   * hand. Both directions are checked -- a row WITH a pad binding must be
   * named by it whatever slot it sits in, and a row without one must
   * super-call and keep the game's own answer.
   */
  {
    uint32_t controller = mapped_base + 0x10000u;
    uint32_t kind = 0, code = 0;
    g_object = controller + 0x18u;
    WR32(mapped_base + CONTROLLER0_RVA, controller);
    memset(guest_memory_pointer(g_object), 0, 42u * 4u * 12u);

    put_binding(4u, ALT_SLOT, 3u, 0x15u); /* guest 0 -> host 1 */
    put_binding(4u, 2u, 1u, 0x1cu);       /* and the menu key beside it */
    active_pad = 1;
    if (!reader_says(4u, &kind, &code, 0) || kind != 3u || code != 0x15u) {
      fprintf(stderr,
              "pad glyph label: a row with a pad binding was not "
              "named by it (kind %u code 0x%02x)\n",
              kind, code);
      return 1;
    }
    /* A menu's prompt names the menu set, which a player's own buttons do not
       reach. */
    {
      const uint32_t menu = mapped_base + 0x14000u;
      WR32(mapped_base + CONTROLLER0_RVA + 12u * 4u, menu);
      memset(guest_memory_pointer(menu + 0x18u), 0, 42u * 4u * 12u);
      WR32(menu + 0x18u + (4u * 4u + ALT_SLOT) * 12u + 4u, 3u);
      WR32(menu + 0x18u + (4u * 4u + ALT_SLOT) * 12u + 8u, 0x16u);
      x2::native::pad_glyphs_name_menu_set(true);
      const int named = reader_says(4u, &kind, &code, 0) && code == 0x16u;
      x2::native::pad_glyphs_name_menu_set(false);
      if (!named) {
        fprintf(stderr, "pad glyph label: a menu prompt was not named by the "
                        "menu set\n");
        return 1;
      }
    }
    active_pad = -1;
    if (!reader_says(4u, &kind, &code, 1) || kind != 1u || code != 0x1cu) {
      fprintf(stderr, "pad glyph label: keyboard-active hotswap did not "
                      "retain the keyboard prompt\n");
      return 1;
    }
    put_binding(6u, ALT_SLOT, 4u, 0x16u); /* guest 1 -> generic host 0 */
    active_pad = 0;
    if (!reader_says(6u, &kind, &code, 0) || kind != 4u || code != 0x16u) {
      fprintf(stderr, "pad glyph label: a non-Xbox active pad was not "
                      "selected for the retail naming path\n");
      return 1;
    }
    active_pad = 1;
    if (!reader_says(6u, &kind, &code, 1) || kind != 1u || code != 0x1cu) {
      fprintf(stderr, "pad glyph label: activity from a different host "
                      "pad selected the reordered guest slot\n");
      return 1;
    }
    /* Touch play publishes through the synthetic pad, so the prompts name
       that pad's buttons like any other. */
    active_pad = 1;
    if (!reader_says(4u, &kind, &code, 0) || kind != 3u || code != 0x15u ||
        !check_call(3, 0x15, 0x80, 0)) {
      fprintf(stderr, "pad glyph label: the pad the touch controls publish "
                      "through lost its glyph\n");
      return 1;
    }
    put_binding(7u, 2u, 1u, 0x1cu); /* keyboard only */
    if (!reader_says(7u, &kind, &code, 1) || kind != 1u || code != 0x1cu) {
      fprintf(stderr,
              "pad glyph label: a row with no pad binding did not "
              "super-call (kind %u code 0x%02x)\n",
              kind, code);
      return 1;
    }

    /* Reordering is live: swapping the authoritative mapping changes
       which physical family and active source each guest kind names. */
    host_pad_for_slot[0] = 0;
    host_pad_for_slot[1] = 1;
    const x2_button_picture *look[2];
    for (int slot = 0; slot < 2; slot++) {
      if (!check_call(3u + slot, 0x15, X2_PAD_GLYPH_FACE_A, 0))
        return 1;
      look[slot] = x2::native::button_picture(X2_PAD_GLYPH_FACE_A);
    }
    if (look[0] == look[1]) {
      fprintf(stderr, "pad glyph label: a PlayStation controller's prompt has "
                      "the Xbox marks\n");
      return 1;
    }
  }
  /* The label presentation. Pad pictures lose brackets. A keyboard binding
     becomes a keycap run: its live name between two layout-only edges. */
  {
    char want[64];
    size_t at = 0;
    char glyph[2];
    glyph[0] = (char)X2_PAD_GLYPH_FACE_A;
    glyph[1] = '\0';
    if (strcmp(label_after(glyph), glyph) != 0) {
      fprintf(stderr,
              "pad glyph brackets: a glyph label kept its "
              "brackets (%s)\n",
              label_after(glyph));
      return 1;
    }
    want[at++] = (char)X2_KEYCAP_GLYPH_LEFT;
    memcpy(want + at, "ENTER", 5);
    at += 5;
    want[at++] = (char)X2_KEYCAP_GLYPH_RIGHT;
    want[at] = '\0';
    if (strcmp(label_after("ENTER"), want) != 0) {
      fprintf(stderr, "prompt keycap: ENTER was not composed between the "
                      "two layout edges\n");
      return 1;
    }
    at = 0;
    want[at++] = (char)X2_KEYCAP_GLYPH_LEFT;
    want[at++] = 'A';
    want[at++] = (char)X2_KEYCAP_GLYPH_RIGHT;
    want[at] = '\0';
    if (strcmp(label_after("A"), want) != 0) {
      fprintf(stderr, "prompt keycap: one-character A was not composed\n");
      return 1;
    }
    /* Names are lettered at run time, so any printable word becomes a key,
       including one no table lists. */
    at = 0;
    want[at++] = (char)X2_KEYCAP_GLYPH_LEFT;
    memcpy(want + at, "NOSUCHKEY", 9);
    at += 9;
    want[at++] = (char)X2_KEYCAP_GLYPH_RIGHT;
    want[at] = '\0';
    if (strcmp(label_after("NOSUCHKEY"), want) != 0) {
      fprintf(stderr, "prompt keycap: an unlisted name was not lettered\n");
      return 1;
    }
    /* A name that is not one printable word of at most kKeycapNameMax
       characters stays the game's own text rather than half a key. */
    if (strcmp(label_after("Btn 3"), "[Btn 3]") != 0 ||
        strcmp(label_after("ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF"),
               "[ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF]") != 0) {
      fprintf(stderr, "prompt keycap: a spaced or over-long name was "
                      "composed into a key\n");
      return 1;
    }
    /* Kenney's whole keys: a key that types goes by the layout's name for it,
       any other by its code; the rest stay lettered, as every key is with the
       outlined pictures. */
    char esc[16], z[16], y[16];
    snprintf(esc, sizeof esc, "%s", key_label("Escape", 1u));
    snprintf(z, sizeof z, "%s", key_label("Z", 21u));
    snprintf(y, sizeof y, "%s", key_label("Y", 21u));
    const std::string left(1, (char)X2_KEYCAP_GLYPH_LEFT);
    const std::string right(1, (char)X2_KEYCAP_GLYPH_RIGHT);
    const std::string shift = left + "LShift" + right;
    if ((uint8_t)esc[0] != X2_KEYCAP_GLYPH_PICTURE ||
        (uint8_t)z[0] != X2_KEYCAP_GLYPH_PICTURE || strcmp(z, y) == 0 ||
        strlen(esc) != 3u || key_label("LShift", 42u) != shift) {
      fprintf(stderr, "prompt keycap: a whole key is not the key named\n");
      return 1;
    }
    x2::native::button_look_set_art(x2::config::ButtonArt::Outlined);
    if (key_label("Z", 21u) != left + "Z" + right) {
      fprintf(stderr, "prompt keycap: an outlined key is one of Kenney's\n");
      return 1;
    }
    x2::native::button_look_set_art(x2::config::ButtonArt::Kenney);
    if (strcmp(label_after("???"), "[???]") != 0) {
      fprintf(stderr,
              "pad glyph brackets: the unmapped label changed "
              "(%s)\n",
              label_after("???"));
      return 1;
    }
  }

  {
    /* Font occupancy is process-global truth. A byte owned by any retail
       font must leave both production paths: pad naming super-calls the
       retail name, and label presentation keeps a foreign glyph bracketed
       instead of pairing its metrics with native art. */
    char foreign[2] = {(char)X2_PAD_GLYPH_FACE_A, 0};
    char bracketed[4] = {'[', (char)X2_PAD_GLYPH_FACE_A, ']', 0};
    x2::native::prompt_glyph_mark_unavailable(X2_PAD_GLYPH_FACE_A);
    if (!check_call(4, 0x15, 0, 1)) {
      fprintf(stderr, "pad glyph availability: an occupied codepoint "
                      "did not use the retail naming body\n");
      return 1;
    }
    if (strcmp(label_after(foreign), bracketed) != 0) {
      fprintf(stderr, "pad glyph availability: a foreign codepoint "
                      "was still presented as native art\n");
      return 1;
    }

    x2::native::prompt_glyph_mark_unavailable(X2_KEYCAP_GLYPH_RIGHT);
    if (strcmp(label_after("ENTER"), "[ENTER]") != 0) {
      fprintf(stderr, "keycap availability: a keycap with an occupied "
                      "edge did not retain the retail label\n");
      return 1;
    }
  }
  printf("pad glyph wrapper: enabled, reordered, unresolved and disabled "
         "mappings plus pad/keycap/unmapped/occupied label cases passed\n");
  return 0;
}

/*
 * The retail bodies these tests super-call into. Production reaches them
 * through x86_guest_body, so the test models the same seam rather than a
 * symbol per function -- and an entry point this test does not model is a
 * FAILURE that names itself, never a silent return.
 */
void x86_guest_body(CPU *C, const char *module, uint32_t linked_ep) {
  if (linked_ep == 0x006281f0u && !strcmp(module, "XMen2.exe")) {
    guest_body_006281f0(C);
    return;
  }
  if (linked_ep == 0x006294b0u && !strcmp(module, "XMen2.exe")) {
    guest_body_006294b0(C);
    return;
  }
  if (linked_ep == 0x00619e30u && !strcmp(module, "XMen2.exe")) {
    guest_body_00619e30(C);
    return;
  }
  if (linked_ep == 0x004bd720u && !strcmp(module, "XMen2.exe")) {
    guest_body_004bd720(C);
    return;
  }
  fprintf(stderr,
          "%s: x86_guest_body(%s, 0x%08x) is not modelled by this test.\n",
          "test_pad_glyphs.cpp", module, linked_ep);
  abort();
}
