#include "../config/environment.h"
#include "../native/x2_log.h"
/*
 * IDirect3DTexture8, IDirect3DVertexBuffer8 and IDirect3DIndexBuffer8.
 *
 * All three are the same shape: the guest creates one, LOCKS it to get a
 * pointer, writes through that pointer, and unlocks. So all three keep a
 * guest-addressable staging copy -- the guest must be able to hold the
 * pointer in 32 bits, and it writes with ordinary stores this host never sees
 * -- and UPLOAD to the GPU on unlock. There is no way to observe the writes as
 * they happen, so the unlock is the only honest moment to copy.
 *
 * That costs one copy per lock. It is not a design to be proud of and it is
 * also the only one available: a persistently-mapped GPU buffer would have to
 * live below 4 GB in the guest's address space, and SDL_GPU does not offer
 * that.
 */
#include "d3d8_com.h"
#include "d3d8_gpu_format.h"
#include "d3d8_kept.h"
#include "d3d8_resource.h"
#include "d3d8_surface.h"
#include "d3d8_texture_layout.h"
#include "d3d8_texture_luma.h"
#include "d3d8_types.h"

#include "fmv_probe.h"
#include "gpu_device.h" /* gpu_frames_presented, for the relock census */
#include "gpu_draw.h"
#include "guest_heap.h"
#include "guest_memory.h"
#include "x86rt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define D3DRTYPE_TEXTURE 3
#define D3DRTYPE_CUBETEXTURE 5
#define D3DRTYPE_VERTEXBUFFER 6
#define D3DRTYPE_INDEXBUFFER 7

typedef struct {
  int is_texture;
  /* buffers */
  GpuBuffer gbuf;
  uint32_t bytes;
  uint32_t fvf;          /* vertex buffers only */
  uint32_t index_format; /* index buffers only */
  /* textures */
  GpuTexture gtex;
  uint32_t w, h, levels, format;
  /*
   * 1 for a 2D texture, 6 for a cube map.
   *
   * Everything below indexes a texture by ONE number, the SUB-RESOURCE
   * INDEX -- face * levels + level -- because that is what a level surface
   * carries back to us on unlock (d3d8_surface only knows "the level it was
   * made for") and because it makes the 2D case, where face is always 0,
   * literally the same code.
   */
  uint32_t faces;
  uint32_t chain_bytes; /* one face's whole mip chain, in bytes */
  uint32_t usage, pool;
  /* the staging copy the guest locks */
  uint32_t guest_bytes; /* guest address of the staging block */
  uint32_t guest_size;
  uint32_t locked_sub;
  int locked;
  uint32_t lock_flags;             /* the flags of the CURRENT lock */
  unsigned long unlocked_in_frame; /* which presented frame, for the
                                      relock census above */
  unsigned long drawn_in_frame;    /* the last frame a draw READ this buffer */
  int ever_unlocked;
  int ever_drawn;
  /* textures: the surface handed out for each level, made on first ask and
     then kept, because D3D8's level surfaces are persistent children -- a
     fresh object per call would let the engine compare two pointers to the
     same level and find them different. */
  D3D8Object **level_surface;
  unsigned long uploads;
  uint32_t last_upload_level;
  x2::d3d8::D3D8TextureProvenance provenance;
} Resource;

static unsigned long g_textures, g_cubetextures, g_vbuffers, g_ibuffers;

/*
 * THE DYNAMIC-BUFFER CENSUS.
 *
 * Two symptoms arrived together once the lights were fixed: warped geometry
 * and a frame rate far below the control's. Both have the same candidate
 * cause, which is why they are counted together here.
 *
 * D3D8's Lock takes FLAGS this device did not read at all:
 *
 *   D3DLOCK_DISCARD (0x2000)      "the old contents are dead -- RENAME the
 *                                 buffer". The driver hands back fresh
 *                                 storage so draws already submitted, which
 *                                 still reference the old storage, keep the
 *                                 vertices they were drawn with.
 *   D3DLOCK_NOOVERWRITE (0x1000)  "I will only write bytes no submitted draw
 *                                 reads" -- so no rename is needed.
 *
 * Unlock used to upload into the SAME backing buffer every time. Under
 * NOOVERWRITE that was merely wasteful; under DISCARD it overwrote storage
 * that earlier draws in this frame were still going to read, and those draws
 * then rendered with whatever mesh was written last. gpu_buffer_upload now
 * gives an already-drawn buffer new storage -- it cycles a vertex buffer and
 * moves an index buffer to a new region (gpu_index_storage.h) -- which
 * implements the rename D3D8 requires.
 * Count the locks by flag, count what Unlock actually moves, and count
 * the case that discriminates -- a buffer unlocked MORE THAN ONCE between one
 * Present and the next, which is the only situation in which a rename can
 * matter. All three go in the heartbeat with their denominators, because a
 * counter that only prints at shutdown cannot measure a program that never
 * stops on its own.
 */
#define D3DLOCK_READONLY 0x00000010u
#define D3DLOCK_NOOVERWRITE 0x00001000u
#define D3DLOCK_DISCARD 0x00002000u

static unsigned long g_lock_calls, g_lock_discard, g_lock_nooverwrite,
    g_lock_readonly, g_lock_plain, g_lock_other_flags;
static unsigned long g_unlocks, g_unlock_bytes;
static unsigned long g_relocked_in_frame;
static unsigned long g_generations_after_draw; /* renames the path exercised */
static uint32_t g_lock_other_bits;

static Resource *res_of(D3D8Object *o) {
  return (Resource *)d3d8_object_ctx(o);
}
static const Resource *const_res_of(const D3D8Object *o) {
  return (const Resource *)d3d8_object_ctx(o);
}

/* ---- addressing one mip level of one face ------------------------------ */

static uint32_t level_offset(Resource *r, uint32_t level) {
  uint32_t off = 0, lw = r->w, lh = r->h, i;
  for (i = 0; i < level; i++) {
    off += x2::d3d8::d3d8_level_bytes(r->format, lw ? lw : 1, lh ? lh : 1);
    lw >>= 1;
    lh >>= 1;
  }
  return off;
}

/*
 * The sub-resource index -- see the comment on Resource::faces.
 *
 * sub_index turns a (face, level) pair into it; sub_offset turns it back into
 * a byte offset in the staging block. Every path below speaks sub-resource
 * indices only, so the 2D case IS the cube case with face 0.
 */
static uint32_t sub_index(Resource *r, uint32_t face, uint32_t level) {
  return face * r->levels + level;
}

static uint32_t sub_count(Resource *r) { return r->levels * r->faces; }

static uint32_t sub_offset(Resource *r, uint32_t sub) {
  return (sub / r->levels) * r->chain_bytes + level_offset(r, sub % r->levels);
}

/* The dimensions of a sub-resource's level. */
static void sub_dims(Resource *r, uint32_t sub, uint32_t *w, uint32_t *h) {
  uint32_t level = sub % r->levels;
  *w = r->w >> level;
  if (!*w)
    *w = 1;
  *h = r->h >> level;
  if (!*h)
    *h = 1;
}

/* ---- creation ---------------------------------------------------------- */

/*
 * A 2D texture (faces == 1) or a cube map (faces == 6).
 *
 * The staging block holds the faces end to end, each one a whole mip chain, so
 * the address of a sub-resource is face * chain_bytes + level_offset. A cube's
 * six faces in one allocation is not a space trick: it means the two kinds
 * share every line of the lock, unlock and upload paths below, and a fix to
 * one cannot miss the other.
 */
static D3D8Object *texture_new(uint32_t w, uint32_t h, uint32_t levels,
                               uint32_t usage, uint32_t format, uint32_t pool,
                               uint32_t faces) {
  GpuFormat gf = d3d8_gpu_format(format);
  Resource *r;
  const char *who = (faces == 6) ? "CreateCubeTexture" : "CreateTexture";

  if (!gf) {
    x2_log_error("d3d8: %s in format %u (0x%08x), which this "
                 "backend does not have. Refusing rather than "
                 "substituting one that samples differently.\n",
                 who, format, format);
    return NULL;
  }
  const x2::d3d8::D3D8MipChain chain =
      x2::d3d8::d3d8_mip_chain(format, w, h, levels, faces);
  if (!chain.levels) {
    x2_log_error("d3d8: %s of %ux%u with %u level(s) -- REFUSED, no texture "
                 "is that.\n",
                 who, w, h, levels);
    return NULL;
  }
  levels = chain.levels;
  const uint32_t total = chain.bytes * faces;
  r = (Resource *)calloc(1, sizeof *r);
  if (!r)
    return NULL;
  r->is_texture = 1;
  r->w = w;
  r->h = h;
  r->levels = levels;
  r->format = format;
  r->usage = usage;
  r->pool = pool;
  r->faces = faces;
  x2::d3d8::d3d8_texture_provenance_init(&r->provenance, w, h, format, levels,
                                         faces);
  r->chain_bytes = chain.bytes;
  r->gtex = (faces == 6) ? gpu_texture_create_cube(w, gf, levels)
                         : gpu_texture_create(w, h, gf, levels);
  if (!r->gtex) {
    free(r);
    return NULL;
  }
  r->guest_size = total;
  r->guest_bytes = guest_malloc(total);
  if (!r->guest_bytes) {
    x2_log_error("d3d8: no guest memory for a %ux%u texture's staging "
                 "copy (%u face(s), %u bytes)\n",
                 w, h, faces, total);
    gpu_texture_destroy(r->gtex);
    free(r);
    return NULL;
  }
  r->level_surface =
      (D3D8Object **)calloc(levels * faces, sizeof *r->level_surface);
  if (!r->level_surface) {
    x2_log_error("d3d8: out of memory for a texture's %u level "
                 "surface slot(s)\n",
                 levels * faces);
    guest_free(r->guest_bytes);
    gpu_texture_destroy(r->gtex);
    free(r);
    return NULL;
  }
  memset(guest_memory_pointer(r->guest_bytes), 0, total);
  if (faces == 6)
    g_cubetextures++;
  else
    g_textures++;
  return d3d8_object_new(faces == 6 ? D3D8_IF_IDirect3DCubeTexture8
                                    : D3D8_IF_IDirect3DTexture8,
                         r);
}

D3D8Object *d3d8_texture_new(uint32_t w, uint32_t h, uint32_t levels,
                             uint32_t usage, uint32_t format, uint32_t pool) {
  return texture_new(w, h, levels, usage, format, pool, 1);
}

D3D8Object *d3d8_cubetexture_new(uint32_t size, uint32_t levels, uint32_t usage,
                                 uint32_t format, uint32_t pool) {
  return texture_new(size, size, levels, usage, format, pool, 6);
}

static D3D8Object *buffer_new(D3D8IfaceId iface, uint32_t bytes, uint32_t fvf,
                              uint32_t index_format, uint32_t usage,
                              uint32_t pool) {
  Resource *r;
  GpuBufferKind kind =
      (iface == D3D8_IF_IDirect3DIndexBuffer8) ? GPU_BUF_INDEX : GPU_BUF_VERTEX;

  if (!bytes) {
    x2_log_error("d3d8: a zero-length buffer was asked for.\n");
    return NULL;
  }
  r = (Resource *)calloc(1, sizeof *r);
  if (!r)
    return NULL;
  r->bytes = bytes;
  r->fvf = fvf;
  r->index_format = index_format;
  r->usage = usage;
  r->pool = pool;
  r->gbuf = gpu_buffer_create(kind, bytes);
  if (!r->gbuf) {
    free(r);
    return NULL;
  }
  r->guest_size = bytes;
  r->guest_bytes = guest_malloc(bytes);
  if (!r->guest_bytes) {
    x2_log_error("d3d8: no guest memory for a %u byte buffer\n", bytes);
    gpu_buffer_destroy(r->gbuf);
    free(r);
    return NULL;
  }
  memset(guest_memory_pointer(r->guest_bytes), 0, bytes);
  if (kind == GPU_BUF_INDEX)
    g_ibuffers++;
  else
    g_vbuffers++;
  return d3d8_object_new(iface, r);
}

D3D8Object *d3d8_vertexbuffer_new(uint32_t bytes, uint32_t usage, uint32_t fvf,
                                  uint32_t pool) {
  return buffer_new(D3D8_IF_IDirect3DVertexBuffer8, bytes, fvf, 0, usage, pool);
}

D3D8Object *d3d8_indexbuffer_new(uint32_t bytes, uint32_t usage,
                                 uint32_t format, uint32_t pool) {
  return buffer_new(D3D8_IF_IDirect3DIndexBuffer8, bytes, 0, format, usage,
                    pool);
}

GpuBuffer d3d8_resource_buffer(D3D8Object *o) { return res_of(o)->gbuf; }
GpuTexture d3d8_resource_texture(D3D8Object *o) { return res_of(o)->gtex; }
uint32_t d3d8_resource_fvf(D3D8Object *o) { return res_of(o)->fvf; }
uint32_t d3d8_resource_bytes(D3D8Object *o) { return res_of(o)->bytes; }
/* The guest address of the buffer's own bytes. A D3D8 buffer's contents live
   in guest memory and are uploaded from there on Unlock, so index data is
   always readable on the CPU -- which is what lets an indexed TRIANGLEFAN be
   expanded rather than refused. */
uint32_t d3d8_resource_guest_bytes(D3D8Object *o) {
  return res_of(o)->guest_bytes;
}
int d3d8_resource_index_is_32bit(D3D8Object *o) {
  /* D3DFMT_INDEX32 is 102; D3DFMT_INDEX16 is 101. */
  return res_of(o)->index_format == 102;
}

int d3d8_resource_texture_provenance(const D3D8Object *o,
                                     x2::d3d8::D3D8TextureProvenance *out) {
  const Resource *r;
  D3D8IfaceId iface;
  if (!out)
    return 0;
  memset(out, 0, sizeof *out);
  if (!o)
    return 0;
  iface = d3d8_object_iface(o);
  if (iface != D3D8_IF_IDirect3DTexture8 &&
      iface != D3D8_IF_IDirect3DCubeTexture8)
    return 0;
  r = const_res_of(o);
  if (!r || !r->is_texture)
    return 0;
  *out = r->provenance;
  return 1;
}

/* ---- the shared IUnknown / IDirect3DResource8 half --------------------- */

static void res_QueryInterface(D3D8Object *self, CPU *C) {
  uint32_t ppv = d3d8_arg(C, 1);
  (void)self;
  if (ppv)
    WR32(ppv, 0);
  d3d8_ret(C, E_NOINTERFACE);
}
static void res_AddRef(D3D8Object *self, CPU *C) {
  d3d8_ret(C, (uint32_t)d3d8_object_addref(self));
}

static void res_destroyed(D3D8Object *o) {
  Resource *r = res_of(o);
  uint32_t i;
  /* The level surfaces are views into guest_bytes, which is about to go
     back to the arena. Telling them so is what turns a later lock into a
     named refusal instead of a write into whatever was allocated next.
     They are not freed, for the same reason d3d8_com.cpp retires rather than
     frees an object: a stale guest pointer must stay diagnosable. */
  for (i = 0; r->level_surface && i < sub_count(r); i++)
    if (r->level_surface[i])
      x2::d3d8::d3d8_surface_storage_gone(r->level_surface[i]);
  if (r->gtex)
    gpu_texture_destroy(r->gtex);
  if (r->gbuf)
    gpu_buffer_destroy(r->gbuf);
  if (r->guest_bytes)
    guest_free(r->guest_bytes);
  r->gtex = 0;
  r->gbuf = 0;
  r->guest_bytes = 0;
}

static void res_Release(D3D8Object *self, CPU *C) {
  d3d8_ret(C, (uint32_t)d3d8_object_release(self));
}

static void res_GetDevice(D3D8Object *self, CPU *C) {
  uint32_t out = d3d8_arg(C, 0);
  (void)self;
  if (out)
    WR32(out, 0);
  d3d8_ret(C, D3DERR_INVALIDCALL);
}
static void res_SetPriority(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, 0);
} /* the previous priority: none */
static void res_GetPriority(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, 0);
}
static void res_PreLoad(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, 0);
} /* everything is already resident */

/* ---- textures ---------------------------------------------------------- */

static void tex_GetType(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, D3DRTYPE_TEXTURE);
}
static void tex_GetLevelCount(D3D8Object *self, CPU *C) {
  d3d8_ret(C, res_of(self)->levels);
}
static void tex_SetLOD(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, 0);
}
static void tex_GetLOD(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, 0);
}

static void tex_GetLevelDesc(D3D8Object *self, CPU *C) {
  Resource *r = res_of(self);
  uint32_t level = d3d8_arg(C, 0);
  uint32_t *d = (uint32_t *)d3d8_guest_ptr(d3d8_arg(C, 1), "level description");
  uint32_t lw, lh;

  if (!d || level >= r->levels) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  lw = r->w >> level;
  if (!lw)
    lw = 1;
  lh = r->h >> level;
  if (!lh)
    lh = 1;
  d[0] = r->format;
  d[1] = D3DRTYPE_TEXTURE;
  d[2] = r->usage;
  d[3] = r->pool;
  d[4] = x2::d3d8::d3d8_level_bytes(r->format, lw, lh);
  d[5] = 0; /* D3DMULTISAMPLE_NONE */
  d[6] = lw;
  d[7] = lh;
  d3d8_ret(C, D3D_OK);
}

/* The body of both LockRects: the 2D one passes face 0. */
static void lock_sub(D3D8Object *self, CPU *C, uint32_t face, uint32_t level,
                     uint32_t lr_addr, uint32_t rect) {
  Resource *r = res_of(self);
  uint32_t *lr = (uint32_t *)d3d8_guest_ptr(lr_addr, "locked rect");
  uint32_t sub, lw, lh;

  if (!lr || level >= r->levels || face >= r->faces) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  sub = sub_index(r, face, level);
  sub_dims(r, sub, &lw, &lh);
  lr[0] = x2::d3d8::d3d8_row_pitch(r->format, lw);
  lr[1] = r->guest_bytes + sub_offset(r, sub);
  if (rect) {
    /* (left, top, right, bottom); the pointer is the first pixel inside
       it and the pitch is unchanged -- the same arithmetic as
       d3d8_surface.cpp's LockRect, and see the comment there for why it is
       arithmetic rather than a refusal. */
    const uint32_t *q = guest_memory_as<const uint32_t>(rect);
    uint32_t left = q[0], top = q[1], right = q[2], bottom = q[3];
    uint32_t bpp = x2::d3d8::d3d8_format_bpp(r->format);

    if (right <= left || bottom <= top || right > lw || bottom > lh) {
      x2_log_error("d3d8: LockRect asked for (%u,%u)-(%u,%u) of a "
                   "%ux%u texture level, which is empty or outside "
                   "it.\n",
                   left, top, right, bottom, lw, lh);
      d3d8_ret(C, D3DERR_INVALIDCALL);
      return;
    }
    if (bpp) {
      lr[1] += top * lr[0] + left * bpp;
    } else if ((left & 3u) || (top & 3u)) {
      x2_log_error("d3d8: LockRect asked for (%u,%u)-(%u,%u) of a "
                   "block-compressed level; the origin must be on a "
                   "4x4 block boundary.\n",
                   left, top, right, bottom);
      d3d8_ret(C, D3DERR_INVALIDCALL);
      return;
    } else {
      uint32_t blocks = (lw + 3u) / 4u;
      lr[1] +=
          (top / 4u) * lr[0] + (left / 4u) * (lr[0] / (blocks ? blocks : 1u));
    }
  }
  r->locked = 1;
  r->locked_sub = sub;
  d3d8_ret(C, D3D_OK);
}

static void tex_LockRect(D3D8Object *self, CPU *C) {
  lock_sub(self, C, 0, d3d8_arg(C, 0), d3d8_arg(C, 1), d3d8_arg(C, 2));
}

/*
 * IDirect3DTexture8::GetSurfaceLevel -- the level as an IDirect3DSurface8.
 *
 * The engine asks for this before it fills a texture: igDx8 loads image data
 * through a surface, not through the texture's own LockRect. So the surface
 * MUST be a view onto the texture's bytes -- a surface with a buffer of its own
 * would accept every write and upload none of them, and the texture would
 * sample as whatever it was cleared to, which reads as an art bug.
 *
 * Returned with a reference, as COM requires, and that reference is the
 * TEXTURE's (see d3d8_object_set_owner): the level cannot outlive the storage
 * it points into.
 */
static void get_surface_sub(D3D8Object *self, CPU *C, uint32_t face,
                            uint32_t level, uint32_t out) {
  Resource *r = res_of(self);
  uint32_t sub, lw, lh;

  if (!out) {
    x2_log_error("d3d8: the surface for face %u level %u was asked for "
                 "with nowhere to put it.\n",
                 face, level);
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  if (level >= r->levels || face >= r->faces) {
    x2_log_error("d3d8: face %u level %u of a texture with %u face(s) "
                 "and %u level(s).\n",
                 face, level, r->faces, r->levels);
    WR32(out, 0);
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  sub = sub_index(r, face, level);
  if (!r->level_surface[sub]) {
    sub_dims(r, sub, &lw, &lh);
    r->level_surface[sub] = x2::d3d8::d3d8_surface_new_texlevel(
        self, sub, lw, lh, r->format, r->usage, r->pool,
        x2::d3d8::d3d8_row_pitch(r->format, lw),
        x2::d3d8::d3d8_level_bytes(r->format, lw, lh),
        r->guest_bytes + sub_offset(r, sub));
    if (!r->level_surface[sub]) {
      WR32(out, 0);
      d3d8_ret(C, D3DERR_INVALIDCALL);
      return;
    }
  }
  d3d8_object_addref(self); /* the one the caller will Release */
  WR32(out, d3d8_object_guest(r->level_surface[sub]));
  d3d8_ret(C, D3D_OK);
}

static void tex_GetSurfaceLevel(D3D8Object *self, CPU *C) {
  get_surface_sub(self, C, 0, d3d8_arg(C, 0), d3d8_arg(C, 1));
}

void d3d8_texture_level_unlocked(D3D8Object *tex, uint32_t sub) {
  Resource *r = res_of(tex);
  const void *bytes;
  uint32_t byte_count;
  uint32_t lw, lh;

  if (sub >= sub_count(r)) {
    x2_log_error("d3d8: an unlock of texture sub-resource %u, which has "
                 "only %u (%u face(s) x %u level(s)). Nothing was "
                 "uploaded.\n",
                 sub, sub_count(r), r->faces, r->levels);
    return;
  }
  sub_dims(r, sub, &lw, &lh);
  bytes = guest_memory_const_pointer(r->guest_bytes + sub_offset(r, sub));
  byte_count = x2::d3d8::d3d8_level_bytes(r->format, lw, lh);
  /* The unlock is the only moment the guest's writes are known to be
     finished, so it is where the upload happens. */
  if (!gpu_texture_upload_face(r->gtex, sub / r->levels, sub % r->levels, bytes,
                               byte_count)) {
    x2_log_error("d3d8: the backend REFUSED the upload of texture face "
                 "%u level %u (%ux%u). That level will sample as "
                 "whatever it held before.\n",
                 sub / r->levels, sub % r->levels, lw, lh);
    return;
  }
  {
    const char *want =
        config_override_get(x2::config::ConfigOverride::TextureLevels);
    if (want && (*want == '*' || strtoul(want, NULL, 0) == r->gtex))
      x2_log_error(
          "d3d8: texture %u uploaded face %u level %u of %u "
          "(%ux%u, format %u, %u bytes, %016llx)\n",
          r->gtex, sub / r->levels, sub % r->levels, r->levels, lw, lh,
          r->format, byte_count,
          (unsigned long long)x2::d3d8::d3d8_fingerprint(bytes, byte_count));
  }
  x2::d3d8::d3d8_texture_provenance_uploaded(
      &r->provenance, sub / r->levels, sub % r->levels, bytes, byte_count);
  if ((sub % r->levels) == 0)
    x2::d3d8::d3d8_texture_luma_note(
        static_cast<uint32_t>(r->gtex), r->format, lw, lh,
        static_cast<const uint8_t *>(bytes), byte_count);
  if ((sub % r->levels) == 0 &&
      (r->format == D3DFMT_A8R8G8B8 || r->format == D3DFMT_X8R8G8B8))
    x2::media::fmv_probe_upload(static_cast<const uint8_t *>(bytes), byte_count,
                                static_cast<int>(lw), static_cast<int>(lh),
                                x2::d3d8::d3d8_row_pitch(r->format, lw));
  r->uploads++;
  r->last_upload_level = sub % r->levels;
}

unsigned long d3d8_texture_uploads(D3D8Object *o) { return res_of(o)->uploads; }
uint32_t d3d8_texture_last_upload_level(D3D8Object *o) {
  return res_of(o)->last_upload_level;
}

static void unlock_sub(D3D8Object *self, CPU *C, uint32_t face,
                       uint32_t level) {
  Resource *r = res_of(self);

  if (!r->locked) {
    x2_log_error("d3d8: UnlockRect on a texture that was not locked\n");
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  if (level >= r->levels || face >= r->faces) {
    x2_log_error("d3d8: UnlockRect of face %u level %u on a texture "
                 "with %u face(s) and %u level(s).\n",
                 face, level, r->faces, r->levels);
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  d3d8_texture_level_unlocked(self, sub_index(r, face, level));
  r->locked = 0;
  d3d8_ret(C, D3D_OK);
}

static void tex_UnlockRect(D3D8Object *self, CPU *C) {
  unlock_sub(self, C, 0, d3d8_arg(C, 0));
}

static void tex_AddDirtyRect(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, D3D_OK);
} /* nothing is deferred, so nothing dirties */

/* ---- cube maps --------------------------------------------------------- */

/*
 * IDirect3DCubeTexture8 is IDirect3DTexture8 with a face index in front of
 * every level index, so all of it delegates to the shared bodies above. The
 * face order is D3D8's D3DCUBEMAP_FACES enumeration -- +X, -X, +Y, -Y, +Z, -Z
 * as 0..5 -- which is the layer order the backend wants, so the number is
 * passed through rather than remapped.
 */
static void cube_GetType(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, D3DRTYPE_CUBETEXTURE);
}

static void cube_GetLevelDesc(D3D8Object *self, CPU *C) {
  Resource *r = res_of(self);
  uint32_t level = d3d8_arg(C, 0);
  uint32_t *d = (uint32_t *)d3d8_guest_ptr(d3d8_arg(C, 1), "level description");
  uint32_t lw, lh;

  if (!d || level >= r->levels) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  sub_dims(r, level, &lw, &lh);
  d[0] = r->format;
  d[1] = D3DRTYPE_CUBETEXTURE;
  d[2] = r->usage;
  d[3] = r->pool;
  d[4] = x2::d3d8::d3d8_level_bytes(r->format, lw, lh);
  d[5] = 0; /* D3DMULTISAMPLE_NONE */
  d[6] = lw;
  d[7] = lh;
  d3d8_ret(C, D3D_OK);
}

static void cube_GetCubeMapSurface(D3D8Object *self, CPU *C) {
  get_surface_sub(self, C, d3d8_arg(C, 0), d3d8_arg(C, 1), d3d8_arg(C, 2));
}

static void cube_LockRect(D3D8Object *self, CPU *C) {
  lock_sub(self, C, d3d8_arg(C, 0), d3d8_arg(C, 1), d3d8_arg(C, 2),
           d3d8_arg(C, 3));
}

static void cube_UnlockRect(D3D8Object *self, CPU *C) {
  unlock_sub(self, C, d3d8_arg(C, 0), d3d8_arg(C, 1));
}

static const D3D8MethodFn g_tex_impl[] = {res_QueryInterface,
                                          res_AddRef,
                                          res_Release,
                                          res_GetDevice,
                                          NULL,
                                          NULL,
                                          NULL, /* 4-6 private data */
                                          res_SetPriority,
                                          res_GetPriority,
                                          res_PreLoad,
                                          tex_GetType,
                                          tex_SetLOD,
                                          tex_GetLOD,
                                          tex_GetLevelCount,
                                          tex_GetLevelDesc,
                                          tex_GetSurfaceLevel,
                                          tex_LockRect,
                                          tex_UnlockRect,
                                          tex_AddDirtyRect};

static const D3D8MethodFn g_cube_impl[] = {res_QueryInterface,
                                           res_AddRef,
                                           res_Release,
                                           res_GetDevice,
                                           NULL,
                                           NULL,
                                           NULL, /* 4-6 private data */
                                           res_SetPriority,
                                           res_GetPriority,
                                           res_PreLoad,
                                           cube_GetType,
                                           tex_SetLOD,
                                           tex_GetLOD,
                                           tex_GetLevelCount,
                                           cube_GetLevelDesc,
                                           cube_GetCubeMapSurface,
                                           cube_LockRect,
                                           cube_UnlockRect,
                                           tex_AddDirtyRect};

/* ---- vertex and index buffers ------------------------------------------ */

static void buf_Lock(D3D8Object *self, CPU *C) {
  Resource *r = res_of(self);
  uint32_t offset = d3d8_arg(C, 0), size = d3d8_arg(C, 1);
  uint32_t out = d3d8_arg(C, 2);

  if (!out) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  if (!size)
    size = r->bytes - offset; /* 0 means "to the end" */
  if ((uint64_t)offset + size > r->bytes) {
    x2_log_error("d3d8: Lock(%u, %u) is outside a %u byte buffer.\n", offset,
                 size, r->bytes);
    WR32(out, 0);
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  {
    uint32_t flags = d3d8_arg(C, 3);
    uint32_t known = D3DLOCK_READONLY | D3DLOCK_NOOVERWRITE | D3DLOCK_DISCARD;
    g_lock_calls++;
    if (flags & D3DLOCK_DISCARD)
      g_lock_discard++;
    if (flags & D3DLOCK_NOOVERWRITE)
      g_lock_nooverwrite++;
    if (flags & D3DLOCK_READONLY)
      g_lock_readonly++;
    if (!flags)
      g_lock_plain++;
    if (flags & ~known) {
      g_lock_other_flags++;
      g_lock_other_bits |= flags & ~known;
    }
    r->lock_flags = flags;
  }
  r->locked = 1;
  WR32(out, r->guest_bytes + offset);
  d3d8_ret(C, D3D_OK);
}

/*
 * How many buffers have been unlocked more than once since the last Present,
 * and the totals behind the heartbeat line. Reported AT ZERO: "no buffer is
 * ever rewritten mid-frame" would mean renaming cannot matter and the warping
 * is something else entirely, and that is a result, not a missing line.
 */
void d3d8_buffer_lock_counts(unsigned long *locks, unsigned long *discard,
                             unsigned long *nooverwrite, unsigned long *unlocks,
                             unsigned long *bytes, unsigned long *relocked,
                             unsigned long *generations) {
  *locks = g_lock_calls;
  *discard = g_lock_discard;
  *nooverwrite = g_lock_nooverwrite;
  *unlocks = g_unlocks;
  *bytes = g_unlock_bytes;
  *relocked = g_relocked_in_frame;
  *generations = g_generations_after_draw;
}

/*
 * A draw is about to READ this buffer. Remember the frame, so a later Unlock
 * in the same frame can be recognised as requiring a new backing generation.
 *
 * Called for the vertex and index buffers of every draw, whatever the draw
 * then does with them -- a draw that is later refused still recorded nothing,
 * and the count would only be too HIGH, never too low, which is the safe
 * direction for proving the rename path is exercised.
 */
void d3d8_resource_note_drawn(D3D8Object *o) {
  Resource *r = res_of(o);
  if (!r || r->is_texture)
    return;
  r->drawn_in_frame = gpu_frames_presented();
  r->ever_drawn = 1;
}

static void buf_Unlock(D3D8Object *self, CPU *C) {
  Resource *r = res_of(self);
  if (!r->locked) {
    x2_log_error("d3d8: Unlock on a buffer that was not locked\n");
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  /*
   * The WHOLE buffer is uploaded, not just the locked range.
   *
   * Lock records no range because D3D8's discard/nooverwrite flags mean the
   * guest may legitimately write outside what it asked for, and uploading a
   * subrange it did not write is harmless while missing one it did write is
   * geometry that silently does not move.
   */
  if (r->unlocked_in_frame == gpu_frames_presented() && r->ever_unlocked)
    g_relocked_in_frame++;
  if (r->ever_drawn && r->drawn_in_frame == gpu_frames_presented()) {
    static int told;
    g_generations_after_draw++;
    if (!told++)
      x2_log_error("d3d8: a buffer this frame's draws ALREADY READ is "
                   "being rewritten (%u bytes) before the frame is submitted. "
                   "gpu_buffer_upload gives it new storage, "
                   "so earlier draws retain their bytes and later draws use "
                   "this generation. Reported once; the total is in the "
                   "heartbeat.\n",
                   r->bytes);
  }
  r->unlocked_in_frame = gpu_frames_presented();
  r->ever_unlocked = 1;
  g_unlocks++;
  g_unlock_bytes += r->bytes;
  gpu_buffer_upload(r->gbuf, 0, guest_memory_const_pointer(r->guest_bytes),
                    r->bytes);
  r->locked = 0;
  d3d8_ret(C, D3D_OK);
}

static void vbuf_GetType(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, D3DRTYPE_VERTEXBUFFER);
}
static void ibuf_GetType(D3D8Object *self, CPU *C) {
  (void)self;
  d3d8_ret(C, D3DRTYPE_INDEXBUFFER);
}

static void vbuf_GetDesc(D3D8Object *self, CPU *C) {
  Resource *r = res_of(self);
  uint32_t *d = (uint32_t *)d3d8_guest_ptr(d3d8_arg(C, 0), "description");
  if (!d) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  d[0] = 0; /* Format: D3DFMT_VERTEXDATA */
  d[1] = D3DRTYPE_VERTEXBUFFER;
  d[2] = r->usage;
  d[3] = r->pool;
  d[4] = r->bytes;
  d[5] = r->fvf;
  d3d8_ret(C, D3D_OK);
}

static void ibuf_GetDesc(D3D8Object *self, CPU *C) {
  Resource *r = res_of(self);
  uint32_t *d = (uint32_t *)d3d8_guest_ptr(d3d8_arg(C, 0), "description");
  if (!d) {
    d3d8_ret(C, D3DERR_INVALIDCALL);
    return;
  }
  d[0] = r->index_format;
  d[1] = D3DRTYPE_INDEXBUFFER;
  d[2] = r->usage;
  d[3] = r->pool;
  d[4] = r->bytes;
  d3d8_ret(C, D3D_OK);
}

static const D3D8MethodFn g_vbuf_impl[] = {res_QueryInterface,
                                           res_AddRef,
                                           res_Release,
                                           res_GetDevice,
                                           NULL,
                                           NULL,
                                           NULL,
                                           res_SetPriority,
                                           res_GetPriority,
                                           res_PreLoad,
                                           vbuf_GetType,
                                           buf_Lock,
                                           buf_Unlock,
                                           vbuf_GetDesc};

static const D3D8MethodFn g_ibuf_impl[] = {res_QueryInterface,
                                           res_AddRef,
                                           res_Release,
                                           res_GetDevice,
                                           NULL,
                                           NULL,
                                           NULL,
                                           res_SetPriority,
                                           res_GetPriority,
                                           res_PreLoad,
                                           ibuf_GetType,
                                           buf_Lock,
                                           buf_Unlock,
                                           ibuf_GetDesc};

void d3d8_resource_install(void) {
  d3d8_iface_implement(D3D8_IF_IDirect3DTexture8, g_tex_impl,
                       (int)(sizeof g_tex_impl / sizeof g_tex_impl[0]));
  d3d8_iface_implement(D3D8_IF_IDirect3DCubeTexture8, g_cube_impl,
                       (int)(sizeof g_cube_impl / sizeof g_cube_impl[0]));
  d3d8_iface_implement(D3D8_IF_IDirect3DVertexBuffer8, g_vbuf_impl,
                       (int)(sizeof g_vbuf_impl / sizeof g_vbuf_impl[0]));
  d3d8_iface_implement(D3D8_IF_IDirect3DIndexBuffer8, g_ibuf_impl,
                       (int)(sizeof g_ibuf_impl / sizeof g_ibuf_impl[0]));
}

void *x2::d3d8::d3d8_resource_state(void *resource, D3D8IfaceId kind,
                                    x2::kept::Stream &stream) {
  auto *r = static_cast<Resource *>(resource);
  if (!r && !(r = static_cast<Resource *>(calloc(1, sizeof *r))))
    throw x2::kept::Error("There is not enough memory.");
  D3D8Object **surfaces = r->level_surface;
  uint8_t has_surfaces = surfaces != nullptr;
  stream.raw(r, sizeof *r);
  stream.value(has_surfaces);
  if (stream.loading())
    surfaces = has_surfaces ? static_cast<D3D8Object **>(
                                  calloc(sub_count(r) + 1u, sizeof *surfaces))
                            : nullptr;
  for (uint32_t i = 0; surfaces && i < sub_count(r); i++)
    kept_object(surfaces[i], stream);
  if (!stream.loading())
    return r;
  r->level_surface = surfaces;
  r->gtex = 0;
  r->gbuf = 0;
  if (!r->guest_bytes) /* released */
    return r;
  if (r->is_texture) {
    r->gtex = r->faces == 6
                  ? gpu_texture_create_cube(r->w, d3d8_gpu_format(r->format),
                                            r->levels)
                  : gpu_texture_create(r->w, r->h, d3d8_gpu_format(r->format),
                                       r->levels);
    for (uint32_t sub = 0; r->gtex && sub < sub_count(r); sub++) {
      uint32_t w, h;
      sub_dims(r, sub, &w, &h);
      if (!gpu_texture_upload_face(
              r->gtex, sub / r->levels, sub % r->levels,
              guest_memory_const_pointer(r->guest_bytes + sub_offset(r, sub)),
              d3d8_level_bytes(r->format, w, h)))
        throw x2::kept::Error("A picture could not be made again.");
    }
  } else {
    r->gbuf = gpu_buffer_create(
        kind == D3D8_IF_IDirect3DIndexBuffer8 ? GPU_BUF_INDEX : GPU_BUF_VERTEX,
        r->bytes);
    if (r->gbuf &&
        !gpu_buffer_upload(
            r->gbuf, 0, guest_memory_const_pointer(r->guest_bytes), r->bytes))
      throw x2::kept::Error("A shape could not be made again.");
  }
  if (!r->gtex && !r->gbuf)
    throw x2::kept::Error("A picture could not be made again.");
  return r;
}

void d3d8_resource_attach_destructor(D3D8Object *o) {
  d3d8_object_set_destructor(o, res_destroyed);
}

void d3d8_resource_report(void) {
  x2_log_info(
      "  d3d8 resources: %lu texture(s), %lu cube texture(s), %lu vertex "
      "buffer(s), %lu index buffer(s)\n",
      g_textures, g_cubetextures, g_vbuffers, g_ibuffers);
  x2::d3d8::d3d8_texture_luma_report();
}
