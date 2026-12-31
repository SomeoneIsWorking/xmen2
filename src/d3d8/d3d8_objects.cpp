/* The COM objects the guest holds: their table and their references. See
   d3d8_com.h. */
#include "../native/x2_log.h"
#include "d3d8_com.h"
#include "d3d8_device.h"
#include "d3d8_kept.h"
#include "d3d8_objects_by_guest.h"
#include "d3d8_surface.h"

#include "guest_heap.h"
#include "guest_memory.h"
#include "x86rt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- objects ----------------------------------------------------------- */

/*
 * What the guest sees: the vtable pointer and nothing else. COM objects are
 * opaque to their holders, and the engine only ever dereferences [obj] to
 * reach the vtable.
 */
#define D3D8_OBJ_SIZE 4u

struct D3D8Object {
  uint32_t guest;
  D3D8IfaceId iface;
  void *ctx;
  long refs;
  void (*destroy)(D3D8Object *);
  int live;
  D3D8Object *owner; /* see d3d8_object_set_owner */
};

static D3D8Object **g_objs;
static int g_nobjs, g_objcap;

static x2::d3d8::ObjectsByGuest g_by_guest;

D3D8Object *d3d8_object_new(D3D8IfaceId id, void *ctx) {
  D3D8Object *o = (D3D8Object *)calloc(1, sizeof *o);
  uint32_t g = guest_malloc(D3D8_OBJ_SIZE);

  if (!o || !g) {
    x2_log_error("d3d8: out of memory creating a %s\n", d3d8_iface_name(id));
    abort();
  }
  if (g_nobjs == g_objcap) {
    int cap = g_objcap ? g_objcap * 2 : 32;
    D3D8Object **p = (D3D8Object **)realloc(g_objs, (size_t)cap * sizeof *p);
    if (!p) {
      x2_log_error("d3d8: out of memory\n");
      abort();
    }
    g_objs = p;
    g_objcap = cap;
  }
  o->guest = g;
  o->iface = id;
  o->ctx = ctx;
  o->refs = 1;
  o->live = 1;
  WR32(g + 0u, d3d8_iface_vtable(id));
  g_objs[g_nobjs++] = o;
  g_by_guest.add(g, o);
  return o;
}

uint32_t d3d8_object_guest(const D3D8Object *o) { return o->guest; }
void *d3d8_object_ctx(const D3D8Object *o) { return o->ctx; }
D3D8IfaceId d3d8_object_iface(const D3D8Object *o) { return o->iface; }

void d3d8_object_set_destructor(D3D8Object *o, void (*fn)(D3D8Object *)) {
  o->destroy = fn;
}

void d3d8_object_set_owner(D3D8Object *o, D3D8Object *owner) {
  if (owner == o) {
    x2_log_error("d3d8: a %s was made its own container; refusing, or "
                 "AddRef would not terminate.\n",
                 d3d8_iface_name(o->iface));
    return;
  }
  o->owner = owner;
}

D3D8Object *d3d8_object_owner(const D3D8Object *o) { return o->owner; }

long d3d8_object_addref(D3D8Object *o) {
  if (o->owner)
    return d3d8_object_addref(o->owner);
  if (!o->live)
    x2_log_error("d3d8: AddRef on a %s that was already released to "
                 "zero.\n",
                 d3d8_iface_name(o->iface));
  return ++o->refs;
}

long d3d8_object_release(D3D8Object *o) {
  if (o->owner)
    return d3d8_object_release(o->owner);
  if (o->refs <= 0) {
    x2_log_error("d3d8: Release on a %s whose count is already 0. "
                 "Returning 0 rather than going negative -- but the "
                 "guest has released it more times than it took it.\n",
                 d3d8_iface_name(o->iface));
    return 0;
  }
  if (--o->refs == 0) {
    if (o->destroy)
      o->destroy(o);
    /*
     * The object is RETIRED, not freed. Freeing it would return its guest
     * block to the arena, and a stale guest pointer would then land in
     * whatever was allocated next -- which reads as memory corruption
     * rather than as a use-after-release. Keeping it costs a few bytes
     * and makes the mistake say its own name.
     */
    o->live = 0;
  }
  return o->refs;
}

long d3d8_object_refs(const D3D8Object *o) {
  if (!o)
    return 0;
  return o->owner ? d3d8_object_refs(o->owner) : o->refs;
}

void d3d8_object_report(void) {
  int i, live = 0, retired = 0, owned = 0;
  if (!g_nobjs) {
    x2_log_info("  d3d8: no COM object was ever created.\n");
    return;
  }
  for (i = 0; i < g_nobjs; i++) {
    if (g_objs[i]->owner)
      owned++;
    else if (g_objs[i]->live)
      live++;
    else
      retired++;
  }
  x2_log_info("  d3d8: %d COM object(s) -- %d still referenced, %d released to "
              "zero\n",
              g_nobjs - owned, live, retired);
  if (owned)
    x2_log_info("        and %d container-owned subresource(s), whose "
                "references are counted on their container\n",
                owned);
  for (i = 0; i < g_nobjs; i++)
    if (!g_objs[i]->owner && g_objs[i]->live && g_objs[i]->refs > 0)
      x2_log_info("        %-26s 0x%08x  %ld reference(s)\n",
                  d3d8_iface_name(g_objs[i]->iface), g_objs[i]->guest,
                  g_objs[i]->refs);
}

D3D8Object *d3d8_object_from_guest(uint32_t g) { return g_by_guest.find(g); }

/* ---- a suspended game ---------------------------------------------------- */

namespace x2::d3d8 {

void kept_object(D3D8Object *&object, x2::kept::Stream &stream) {
  uint32_t guest = object ? object->guest : 0;
  stream.value(guest);
  if (!stream.loading())
    return;
  object = d3d8_object_from_guest(guest);
  if (guest && !object)
    throw x2::kept::Error("The suspended game's file is damaged.");
}

void d3d8_objects_state(x2::kept::Stream &stream) {
  auto count = static_cast<uint32_t>(g_nobjs);
  stream.count(count);
  if (stream.loading()) {
    if (g_nobjs)
      throw x2::kept::Error("The game already runs.");
    g_objs = static_cast<D3D8Object **>(calloc(count + 1u, sizeof *g_objs));
    if (!g_objs)
      throw x2::kept::Error("There is not enough memory.");
    g_objcap = static_cast<int>(count) + 1;
  }
  for (uint32_t i = 0; i < count; i++) {
    if (stream.loading()) {
      g_objs[i] = static_cast<D3D8Object *>(calloc(1, sizeof **g_objs));
      if (!g_objs[i])
        throw x2::kept::Error("There is not enough memory.");
      g_nobjs++;
    }
    D3D8Object *o = g_objs[i];
    if (!o)
      throw x2::kept::Error("The game is in the middle of something.");
    stream.value(o->guest);
    stream.value(o->iface);
    stream.value(o->refs);
    stream.value(o->live);
    if (stream.loading()) {
      d3d8_iface_name(o->iface); /* stops at one that is none */
      g_by_guest.add(o->guest, o);
    }
  }
  /* Their contents, once every object can be found. */
  for (uint32_t i = 0; i < count; i++) {
    D3D8Object *o = g_objs[i];
    kept_object(o->owner, stream);
    switch (o->iface) {
    case D3D8_IF_IDirect3DTexture8:
    case D3D8_IF_IDirect3DCubeTexture8:
    case D3D8_IF_IDirect3DVertexBuffer8:
    case D3D8_IF_IDirect3DIndexBuffer8:
      o->ctx = d3d8_resource_state(o->ctx, o->iface, stream);
      d3d8_resource_attach_destructor(o);
      break;
    case D3D8_IF_IDirect3DSurface8:
      o->ctx = d3d8_surface_state(o->ctx, stream);
      break;
    case D3D8_IF_IDirect3DDevice8:
      o->ctx = d3d8_device_attach(o);
      break;
    case D3D8_IF_IDirect3D8:
      o->ctx = d3d8_direct3d8_attach(o);
      break;
    default:
      throw x2::kept::Error("The game holds a picture this port cannot keep.");
    }
  }
}

} // namespace x2::d3d8
