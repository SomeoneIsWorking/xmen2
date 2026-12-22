/*
 * The device holds one reference on each object it has bound (issue #38):
 * binding takes it, rebinding the same object keeps it, binding another or
 * NULL gives it back, and a pointer that is no object is refused without
 * touching the binding. Each setter is checked against the refcounts it
 * leaves, so a setter that skips the addref, releases twice, or accepts a
 * bogus pointer because it matches nothing bound comes out as a failure.
 */
#include "d3d8_binding_selftest.h"
#include "../native/x2_log.h"

#include "d3d8_device.h"
#include "d3d8_selftest_call.h"
#include "d3d8_types.h"
#include "guest_heap.h"
#include "x86rt.h"

#include <stddef.h>
#include <stdint.h>

namespace x2::d3d8 {

namespace {

enum {
  SLOT_CREATE_TEXTURE = 20,
  SLOT_CREATE_IMAGE_SURFACE = 27,
  SLOT_SET_TEXTURE = 61,
  SLOT_SET_STREAM_SOURCE = 83,
  SLOT_SET_INDICES = 85,
};

typedef struct BindingCase {
  const char *name;
  int slot;
  int iface;
  uint32_t (*bound)(const D3D8State *state);
} BindingCase;

uint32_t bound_texture(const D3D8State *state) { return state->texture[1]; }

uint32_t bound_stream(const D3D8State *state) {
  return state->stream[1].guest_ptr;
}

uint32_t bound_indices(const D3D8State *state) { return state->indices; }

/* SetTexture(stage, t) and SetStreamSource(stream, b, stride) take the
   object second, SetIndices(b, base) first. Stage and stream 1 keep the draw
   selftests' stage and stream 0 out of it. */
uint32_t bind(D3D8Object *device, const BindingCase *c, uint32_t object) {
  uint32_t args[3];
  if (c->slot == SLOT_SET_INDICES) {
    args[0] = object;
    args[1] = 0;
    return d3d8_selftest_call(device, c->slot, args, 2);
  }
  args[0] = 1;
  args[1] = object;
  args[2] = 16;
  return d3d8_selftest_call(device, c->slot, args,
                            c->slot == SLOT_SET_TEXTURE ? 2 : 3);
}

int expect(const BindingCase *c, const char *step, int ok) {
  if (!ok)
    x2_log_info("d3d8 binding selftest: FAILED -- %s: %s.\n", c->name, step);
  return ok ? 0 : 1;
}

int binding_case(D3D8Object *device, const BindingCase *c) {
  const D3D8State *state = d3d8_device_state();
  D3D8Object *a = d3d8_object_new(static_cast<D3D8IfaceId>(c->iface), NULL);
  D3D8Object *b = d3d8_object_new(static_cast<D3D8IfaceId>(c->iface), NULL);
  const uint32_t ga = d3d8_object_guest(a), gb = d3d8_object_guest(b);
  const uint32_t bogus = guest_malloc(16);
  int fails = 0;

  bind(device, c, 0);
  fails += expect(c, "binding a takes a reference",
                  bind(device, c, ga) == D3D_OK && c->bound(state) == ga &&
                      d3d8_object_refs(a) == 2);
  fails += expect(c, "rebinding a keeps exactly that reference",
                  bind(device, c, ga) == D3D_OK && d3d8_object_refs(a) == 2);
  d3d8_object_release(a);
  fails += expect(c, "rebinding a the guest has released succeeds",
                  bind(device, c, ga) == D3D_OK && c->bound(state) == ga &&
                      d3d8_object_refs(a) == 1);
  fails += expect(c, "a pointer that is no object is refused",
                  bind(device, c, bogus) == D3DERR_INVALIDCALL &&
                      c->bound(state) == ga && d3d8_object_refs(a) == 1);
  D3D8Object *other = d3d8_object_new(D3D8_IF_IDirect3DSurface8, NULL);
  fails +=
      expect(c, "an object of another kind is refused",
             bind(device, c, d3d8_object_guest(other)) == D3DERR_INVALIDCALL &&
                 c->bound(state) == ga && d3d8_object_refs(a) == 1);
  d3d8_object_release(other);
  fails += expect(c, "binding b gives a's reference back",
                  bind(device, c, gb) == D3D_OK && c->bound(state) == gb &&
                      d3d8_object_refs(a) == 0 && d3d8_object_refs(b) == 2);
  fails += expect(c, "binding NULL gives b's reference back",
                  bind(device, c, 0) == D3D_OK && c->bound(state) == 0 &&
                      d3d8_object_refs(b) == 1);
  d3d8_object_release(b);
  guest_free(bogus);
  return fails;
}

/* Sizes no texture has, where 32-bit arithmetic comes out small: each is
   refused before any memory is made for it. */
int impossible_sizes(D3D8Object *device) {
  const uint32_t sizes[][3] = {
      {0x10000u, 0x10000u, 1u}, /* 4 GB per byte of pixel: 0 */
      {0x40000001u, 1u, 1u},    /* a pitch of 4 */
      {4u, 4u, 0x40000000u},    /* more levels than the size halves to */
      {4u, 4u, 4u},
  };
  const uint32_t out = guest_malloc(4);
  int fails = 0;
  for (const auto &size : sizes) {
    const uint32_t texture[] = {size[0],         size[1], size[2], 0,
                                D3DFMT_A8R8G8B8, 0,       out};
    if (d3d8_selftest_call(device, SLOT_CREATE_TEXTURE, texture, 7) == D3D_OK ||
        RD32(out)) {
      x2_log_info("d3d8 binding selftest: FAILED -- made a %ux%u texture of "
                  "%u levels.\n",
                  size[0], size[1], size[2]);
      fails++;
    }
  }
  const uint32_t surface[] = {0x10000u, 0x10000u, D3DFMT_A8R8G8B8, out};
  if (d3d8_selftest_call(device, SLOT_CREATE_IMAGE_SURFACE, surface, 4) ==
          D3D_OK ||
      RD32(out)) {
    x2_log_info("d3d8 binding selftest: FAILED -- made a 65536x65536 "
                "surface.\n");
    fails++;
  }
  guest_free(out);
  return fails;
}

} // namespace

int d3d8_binding_selftest(void) {
  const BindingCase cases[] = {
      {"SetTexture", SLOT_SET_TEXTURE, D3D8_IF_IDirect3DTexture8,
       bound_texture},
      {"SetStreamSource", SLOT_SET_STREAM_SOURCE,
       D3D8_IF_IDirect3DVertexBuffer8, bound_stream},
      {"SetIndices", SLOT_SET_INDICES, D3D8_IF_IDirect3DIndexBuffer8,
       bound_indices},
  };
  D3D8Object *device;
  int fails = 0;

  x2_log_info("\n=== d3d8 binding selftest: device references through the "
              "vtable ===\n");
  d3d8_device_install();
  device = d3d8_object_new(D3D8_IF_IDirect3DDevice8, NULL);
  if (!device) {
    x2_log_info("d3d8 binding selftest: FAILED -- no device object.\n");
    return 1;
  }
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++)
    fails += binding_case(device, &cases[i]);
  fails += impossible_sizes(device);
  if (!fails)
    x2_log_info("d3d8 binding selftest: PASSED -- %u setters hold one "
                "reference per binding\n",
                (unsigned)(sizeof cases / sizeof cases[0]));
  return fails;
}

} // namespace x2::d3d8
