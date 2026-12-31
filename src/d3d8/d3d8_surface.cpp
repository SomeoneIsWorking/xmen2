#include "../native/x2_log.h"
/* See d3d8_surface.h. */
#include "d3d8_kept.h"
#include "d3d8_resource.h"
#include "d3d8_surface.h"
#include "d3d8_types.h"

#include "guest_heap.h"
#include "guest_memory.h"
#include "x86rt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace x2::d3d8 {

#define D3DRTYPE_SURFACE 1

#define NKIND 5
static int g_count[NKIND];
static const char *const KIND[NKIND] = {"back buffer", "depth/stencil",
                                        "render target", "system memory",
                                        "texture level"};

uint32_t d3d8_format_bpp(uint32_t format) {
  switch (format) {
  case D3DFMT_A8R8G8B8:
  case D3DFMT_X8R8G8B8:
  case D3DFMT_D32:
  case D3DFMT_D24S8:
  case D3DFMT_D24X8:
    return 4;
  case D3DFMT_R8G8B8:
    return 3;
  case D3DFMT_R5G6B5:
  case D3DFMT_X1R5G5B5:
  case D3DFMT_A1R5G5B5:
  case D3DFMT_A4R4G4B4:
  case D3DFMT_D16:
  case D3DFMT_D15S1:
    return 2;
  case D3DFMT_A8:
    return 1;
  default:
    /* Block-compressed formats have no bytes per PIXEL, and every other
       format is one this host has not been taught. Both must be refused
       where they are used: a default of 4 would size a buffer wrongly and
       the corruption would appear in whatever was next in memory. */
    return 0;
  }
}

D3D8Surface *d3d8_surface_of(D3D8Object *o) {
  return (D3D8Surface *)d3d8_object_ctx(o);
}

D3D8Object *d3d8_surface_new(D3D8SurfaceKind kind, uint32_t w, uint32_t h,
                             uint32_t format, uint32_t usage, uint32_t pool) {
  if (w > D3D8_DIMENSION_MAX || h > D3D8_DIMENSION_MAX) {
    x2_log_error("d3d8: a %ux%u surface -- REFUSED, over %u.\n", w, h,
                 D3D8_DIMENSION_MAX);
    return NULL;
  }
  D3D8Surface *s = (D3D8Surface *)calloc(1, sizeof *s);
  uint32_t bpp = d3d8_format_bpp(format);

  if (!s) {
    x2_log_error("d3d8: out of memory\n");
    abort();
  }
  s->kind = kind;
  s->width = w;
  s->height = h;
  s->format = format;
  s->usage = usage;
  s->pool = pool;
  s->bytes_per_pixel = bpp;
  s->pitch = w * bpp;
  s->size = s->pitch * h;

  if (kind == D3D8_SURF_SYSTEM) {
    if (!bpp) {
      x2_log_error("d3d8: a system surface was asked for in format "
                   "%u, whose pixel size this host does not know. "
                   "Refusing rather than guessing a stride.\n",
                   format);
      free(s);
      return NULL;
    }
    /*
     * Guest-addressable, because LockRect hands the pointer to the guest
     * and the guest writes through it. Host malloc would be above 4 GB
     * and the guest's 32-bit pointer could not hold it.
     */
    s->guest_pixels = guest_malloc(s->pitch * h);
    if (!s->guest_pixels) {
      x2_log_error("d3d8: no guest memory for a %ux%u surface\n", w, h);
      free(s);
      return NULL;
    }
    s->pixels = guest_memory_as<unsigned char>(s->guest_pixels);
    memset(s->pixels, 0, s->pitch * h);
  }
  g_count[kind]++;
  return d3d8_object_new(D3D8_IF_IDirect3DSurface8, s);
}

D3D8Object *d3d8_surface_new_texlevel(D3D8Object *owner, uint32_t level,
                                      uint32_t w, uint32_t h, uint32_t format,
                                      uint32_t usage, uint32_t pool,
                                      uint32_t pitch, uint32_t size,
                                      uint32_t guest_pixels) {
  D3D8Surface *s;
  D3D8Object *o;

  if (!owner || !guest_pixels || !pitch || !size) {
    x2_log_error("d3d8: a texture level surface was asked for with no "
                 "owner (%p), no storage (0x%08x), or no size "
                 "(pitch %u, %u bytes). Refusing rather than making a "
                 "surface whose Lock hands back nothing.\n",
                 (void *)owner, guest_pixels, pitch, size);
    return NULL;
  }
  s = (D3D8Surface *)calloc(1, sizeof *s);
  if (!s) {
    x2_log_error("d3d8: out of memory\n");
    abort();
  }
  s->kind = D3D8_SURF_TEXLEVEL;
  s->width = w;
  s->height = h;
  s->format = format;
  s->usage = usage;
  s->pool = pool;
  /* 0 for a block-compressed format, and that is the truth: there are no
     bytes per pixel. Nothing on this path divides by it -- pitch and size
     came from the texture, which knows the block arithmetic. */
  s->bytes_per_pixel = d3d8_format_bpp(format);
  s->pitch = pitch;
  s->size = size;
  s->owner = owner;
  s->level = level;
  s->guest_pixels = guest_pixels;
  s->pixels = guest_memory_as<unsigned char>(guest_pixels);
  g_count[D3D8_SURF_TEXLEVEL]++;
  o = d3d8_object_new(D3D8_IF_IDirect3DSurface8, s);
  d3d8_object_set_owner(o, owner);
  return o;
}

void *d3d8_surface_state(void *surface, x2::kept::Stream &stream) {
  auto *s = static_cast<D3D8Surface *>(surface);
  if (!s && !(s = static_cast<D3D8Surface *>(calloc(1, sizeof *s))))
    throw x2::kept::Error("There is not enough memory.");
  D3D8Object *owner = s->owner;
  stream.raw(s, sizeof *s);
  kept_object(owner, stream);
  s->owner = owner;
  s->pixels = guest_memory_as<unsigned char>(s->guest_pixels);
  return s;
}

void d3d8_surface_storage_gone(D3D8Object *o) {
  D3D8Surface *s = d3d8_surface_of(o);
  s->guest_pixels = 0;
  s->pixels = NULL;
}

/* ---- the interface ----------------------------------------------------- */

static void surf_QueryInterface(D3D8Object *self, CPU *C) {
  uint32_t ppv = d3d8_arg(C, 1);
  (void)self;
  if (ppv)
    WR32(ppv, 0);
  d3d8_ret(C, E_NOINTERFACE);
}

/*
 * Reference counting is per-object and lives in d3d8_com.cpp, because every
 * interface needs exactly this and a per-file counter is how one of them ends
 * up subtly different. The engine holds the back buffer and the depth surface
 * across the whole run and releases them at teardown.
 */
static void surf_AddRef(D3D8Object *self, CPU *C) {
  d3d8_ret(C, (uint32_t)d3d8_object_addref(self));
}

static void surf_Release(D3D8Object *self, CPU *C) {
  d3d8_ret(C, (uint32_t)d3d8_object_release(self));
}

static void surf_GetDevice(D3D8Object *self, CPU *C) {
  uint32_t out = d3d8_arg(C, 0);
  (void)self;
  /* Same reasoning as IDirect3DDevice8::GetDirect3D: handing the device back
     needs an AddRef the caller will balance with a Release, and getting that
     pairing wrong makes teardown fail somewhere unrelated. */
  x2_log_error("d3d8: IDirect3DSurface8::GetDevice is not implemented -- "
               "handing the device back needs a reference this surface "
               "cannot yet balance.\n");
  if (out)
    WR32(out, 0);
  d3d8_ret(C, D3DERR_INVALIDCALL);
}

static void surf_GetDesc(D3D8Object *self, CPU *C) {
  D3D8Surface *s = d3d8_surface_of(self);
  uint32_t *d =
      (uint32_t *)d3d8_guest_ptr(d3d8_arg(C, 0), "surface description");
  if (!d) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  d[0] = s->format;
  d[1] = D3DRTYPE_SURFACE;
  d[2] = s->usage;
  d[3] = s->pool;
  d[4] = s->size; /* Size */
  d[5] = 0;       /* D3DMULTISAMPLE_NONE */
  d[6] = s->width;
  d[7] = s->height;
  d3d8_ret(C, D3D_OK);
}

static void surf_LockRect(D3D8Object *self, CPU *C) {
  D3D8Surface *s = d3d8_surface_of(self);
  uint32_t *lr = (uint32_t *)d3d8_guest_ptr(d3d8_arg(C, 0), "locked rect");
  uint32_t rect = d3d8_arg(C, 1);

  if (!lr) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  if (s->kind == D3D8_SURF_TEXLEVEL && !s->guest_pixels) {
    x2_log_error("d3d8: LockRect on level %u of a texture that has "
                 "already been destroyed. Its staging block is gone, so "
                 "there is nothing to hand back.\n",
                 s->level);
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  if (s->kind != D3D8_SURF_SYSTEM && s->kind != D3D8_SURF_TEXLEVEL) {
    /*
     * REFUSED, and this is the honest answer rather than a gap: the back
     * buffer and the depth surface live on the GPU, and handing back a
     * host buffer would let the engine write pixels that are never seen,
     * or read pixels that were never rendered. Real D3D8 refuses an
     * unlockable surface the same way, so the engine has a path for it.
     */
    x2_log_error("d3d8: LockRect on the %s. This backend does not read "
                 "back from the GPU, so there is no buffer to hand over "
                 "-- refusing, as real D3D8 does for an unlockable "
                 "surface.\n",
                 KIND[s->kind]);
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  lr[0] = s->pitch;
  lr[1] = s->guest_pixels;
  if (rect) {
    /*
     * A RECT is (left, top, right, bottom) and the pointer handed back is
     * the first pixel INSIDE it; the pitch is unchanged, because the rows
     * are still the surface's rows. D3D8 requires the caller to stay
     * inside the rectangle, so nothing else moves.
     *
     * The movie player locks (0,0)-(640,480) of its 640x480 surface every
     * frame -- a "sub-rectangle" that is the whole surface. Refusing it
     * cost every movie frame, which is why this arithmetic is here rather
     * than a refusal: the offset is four multiplications, and not doing it
     * is not caution, it is a dropped frame.
     */
    const uint32_t *r = guest_memory_as<const uint32_t>(rect);
    uint32_t left = r[0], top = r[1], right = r[2], bottom = r[3];

    if (right <= left || bottom <= top || right > s->width ||
        bottom > s->height) {
      x2_log_error("d3d8: LockRect asked for (%u,%u)-(%u,%u) of a "
                   "%ux%u surface, which is empty or outside it.\n",
                   left, top, right, bottom, s->width, s->height);
      d3d8_ret(C, D3DERR_INVALIDCALL);
      return;
    }
    if (s->bytes_per_pixel) {
      lr[1] += top * s->pitch + left * s->bytes_per_pixel;
    } else {
      /*
       * Block-compressed: the origin must be on a 4x4 block boundary,
       * because there is no address for a pixel inside a block. The
       * block's size in bytes is recovered from the pitch, which the
       * texture computed from the format -- so DXT1 (8) and DXT2-5 (16)
       * are both right without this file knowing the format table.
       */
      uint32_t blocks_per_row = (s->width + 3u) / 4u;
      uint32_t block_bytes = blocks_per_row ? s->pitch / blocks_per_row : 0;
      if ((left & 3u) || (top & 3u) || !block_bytes) {
        x2_log_error("d3d8: LockRect asked for (%u,%u)-(%u,%u) of a "
                     "block-compressed surface; the origin must be "
                     "on a 4x4 block boundary and this one is not "
                     "(block size %u bytes).\n",
                     left, top, right, bottom, block_bytes);
        d3d8_ret(C, D3DERR_INVALIDCALL);
        return;
      }
      lr[1] += (top / 4u) * s->pitch + (left / 4u) * block_bytes;
    }
  }
  s->locked = 1;
  d3d8_ret(C, D3D_OK);
}

static void surf_UnlockRect(D3D8Object *self, CPU *C) {
  D3D8Surface *s = d3d8_surface_of(self);
  if (!s->locked)
    x2_log_error("d3d8: UnlockRect on a surface that was not locked\n");
  s->locked = 0;
  /* A texture level is the only surface whose bytes have somewhere to go.
     The unlock is the only moment the guest's writes are known to be
     finished, so it is where the level is uploaded -- exactly as
     IDirect3DTexture8::UnlockRect does, and through the same code. */
  if (s->kind == D3D8_SURF_TEXLEVEL && s->owner)
    d3d8_texture_level_unlocked(s->owner, s->level);
  d3d8_ret(C, D3D_OK);
}

static const D3D8MethodFn g_impl[] = {surf_QueryInterface,
                                      surf_AddRef,
                                      surf_Release,
                                      surf_GetDevice,
                                      NULL, /* 4 SetPrivateData */
                                      NULL, /* 5 GetPrivateData */
                                      NULL, /* 6 FreePrivateData */
                                      NULL, /* 7 GetContainer */
                                      surf_GetDesc,
                                      surf_LockRect,
                                      surf_UnlockRect};

void d3d8_surface_install(void) {
  d3d8_iface_implement(D3D8_IF_IDirect3DSurface8, g_impl,
                       (int)(sizeof g_impl / sizeof g_impl[0]));
}

void d3d8_surface_report(void) {
  int i, any = 0;
  for (i = 0; i < NKIND; i++)
    any += g_count[i];
  if (!any) {
    x2_log_info("  d3d8: no surface was ever created.\n");
    return;
  }
  x2_log_info("  d3d8 surfaces:");
  for (i = 0; i < NKIND; i++)
    if (g_count[i])
      x2_log_info("  %d %s", g_count[i], KIND[i]);
  x2_log_info("\n");
}

} // namespace x2::d3d8
