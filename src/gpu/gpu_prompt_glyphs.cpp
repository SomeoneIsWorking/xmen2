/*
 * Native prompt glyph drawing, independent of the guest D3D8 objects.
 *
 * The text engine still owns layout. prompt_glyph_draw.cpp captures its local
 * rectangle and batch colour; this owner retains the port's RGBA SVG atlas
 * and the runtime key label sheet (keycap_labels.h), has gpu_outline_text
 * place outline glyphs at their drawn size, turns each rectangle into two
 * triangles in the stock (x, 0, y) text plane,
 * and submits them through the host GPU. The engine draw bridge supplies the
 * text batch's finalized matrix when it calls this module, so this owner
 * contains no guest addresses or CPU state.
 */
#include "gpu_prompt_glyphs.h"
#include "../native/x2_log.h"

#include "button_look.h"
#include "gpu_controller_picture.h"
#include "gpu_device.h"
#include "gpu_draw.h"
#include "gpu_outline_text.h"
#include "gpu_png_sheet.h"
#include "keycap_labels.h"
#include "outline_glyph_atlas.hpp"
#include "pad_glyph_codes.h"
#include "prompt_glyph_atlas.h"
#include "prompt_glyph_quads.h"
#include "settings_store.h"

#include <array>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace x2::gpu {

struct PromptVertex {
  float x, y, z;
  uint32_t color;
  float u, v;
};

static_assert(x2::native::kOutlineTextSheet > X2_PICTURE_SHEET);

static GpuTexture g_atlas;
static GpuTexture g_labels;
/* The controller picture of one make, loaded at the frame after the one that
   first asks for it: most runs never show it. */
static GpuTexture g_picture;
static int g_picture_make = -1;
static int g_picture_wanted = -1;
static std::array<PromptVertex, x2::native::kPromptQuadsMax * 6u> g_staged;
/* Each quad's sheet, outline glyphs resolved to their page. */
static std::array<x2::native::PromptQuad, x2::native::kPromptQuadsMax>
    g_resolved;
static std::array<uint8_t, x2::native::kPromptQuadsMax> g_group;
static uint64_t g_labels_uploaded; /* the sheet generation g_labels holds */
static GpuBuffer g_vertices;
static unsigned long g_frames_ready, g_render_calls, g_drawn, g_refused;

static void release_resources(void) {
  if (g_vertices)
    gpu_buffer_destroy(g_vertices);
  if (g_picture)
    gpu_texture_destroy(g_picture);
  if (g_labels)
    gpu_texture_destroy(g_labels);
  if (g_atlas)
    gpu_texture_destroy(g_atlas);
  gpu_outline_text_shutdown();
  g_vertices = 0;
  g_picture = 0;
  g_picture_make = -1;
  g_labels = 0;
  g_atlas = 0;
  g_labels_uploaded = 0;
}

static GpuTexture atlas_create(void) {
  const std::vector<std::uint8_t> sheet =
      gpu_png_sheet("prompt_atlas.png", X2_PROMPT_ATLAS_W, X2_PROMPT_ATLAS_H);
  if (sheet.empty())
    return 0;
  const GpuTexture atlas = gpu_texture_create(
      X2_PROMPT_ATLAS_W, X2_PROMPT_ATLAS_H, GPU_FMT_RGBA8, 1);
  if (atlas &&
      !gpu_texture_upload(atlas, 0, sheet.data(), (uint32_t)sheet.size())) {
    gpu_texture_destroy(atlas);
    return 0;
  }
  return atlas;
}

static int ensure_resources(void) {
  if (g_atlas && g_labels && g_vertices)
    return 1;
  if (!gpu_device_ready())
    return 0;
  g_atlas = atlas_create();
  g_labels =
      gpu_texture_create(x2::native::kKeycapLabelSheetW,
                         x2::native::kKeycapLabelSheetH, GPU_FMT_RGBA8, 1);
  g_vertices = gpu_buffer_create(GPU_BUF_VERTEX,
                                 x2::native::kPromptQuadsMax * 6u *
                                     (uint32_t)sizeof(struct PromptVertex));
  if (!g_atlas || !g_labels || !g_vertices) {
    release_resources();
    x2_log_error("prompt GPU: atlas, label sheet or vertex-buffer creation "
                 "failed; native prompt batches will be refused.\n");
    return 0;
  }
  return 1;
}

/* One that fails to load is logged and not tried again. */
static void load_wanted_picture(void) {
  if (g_picture_wanted == g_picture_make)
    return;
  if (g_picture)
    gpu_texture_destroy(g_picture);
  g_picture_make = g_picture_wanted;
  g_picture = gpu_controller_picture_create((unsigned)g_picture_make);
}

/* Upload the key label sheet if a label was lettered since the last one. */
static int labels_current(void) {
  uint64_t generation;
  const uint8_t *sheet = x2::native::keycap_label_sheet(&generation);
  if (generation == g_labels_uploaded)
    return 1;
  if (!gpu_texture_upload(g_labels, 0, sheet,
                          x2::native::kKeycapLabelSheetW *
                              x2::native::kKeycapLabelSheetH * 4u))
    return 0;
  g_labels_uploaded = generation;
  return 1;
}

/* One draw of `count` quads from quad `first`, sampling `texture`. */
static int draw_sheet(GpuTexture texture, unsigned first, unsigned count,
                      const float mvp[16]) {
  GpuDraw draw;
  if (!count)
    return 1;
  if (!texture)
    return 0;
  memset(&draw, 0, sizeof draw);
  draw.vertices = g_vertices;
  draw.vertex_stride = sizeof(struct PromptVertex);
  draw.prim = GPU_PRIM_TRIANGLELIST;
  draw.pos_offset = 0;
  draw.pretransformed = 0;
  draw.color_offset = 12;
  draw.uv_offset = 16;
  draw.normal_offset = -1;
  draw.texture = texture;
  draw.texop = GPU_TEXOP_MODULATE;
  draw.alpha_op = GPU_TEXOP_MODULATE;
  draw.texture_clamp = 1;
  draw.texture_mip = texture == g_picture ? 2 : 0;
  draw.blend_enable = 1;
  draw.src_blend = GPU_BLEND_SRCALPHA;
  draw.dst_blend = GPU_BLEND_INVSRCALPHA;
  draw.depth_func = GPU_CMP_ALWAYS;
  draw.cull = GPU_CULL_NONE;
  draw.first_vertex = first * 6u;
  draw.prim_count = count * 2u;
  memcpy(draw.mvp, mvp, sizeof draw.mvp);
  return gpu_draw(&draw);
}

static void write_quad(struct PromptVertex *v,
                       const struct x2::native::PromptQuad *q) {
  /* Generated UVs follow D3D's bottom-origin convention. SDL_GPU samples
     the top-down RGBA byte image, so the conversion belongs exactly here. */
  float top = 1.0f - q->v1;
  float bottom = 1.0f - q->v0;
  const struct PromptVertex corners[4] = {
      {q->x0, 0.0f, q->y0, q->color, q->u0, top},
      {q->x1, 0.0f, q->y0, q->color, q->u1, top},
      {q->x1, 0.0f, q->y1, q->color, q->u1, bottom},
      {q->x0, 0.0f, q->y1, q->color, q->u0, bottom},
  };
  v[0] = corners[0];
  v[1] = corners[1];
  v[2] = corners[2];
  v[3] = corners[0];
  v[4] = corners[2];
  v[5] = corners[3];
}

void gpu_prompt_glyphs_frame_begin(void) {
  x2::native::prompt_quads_reset();
  x2::native::button_look_set_art(x2::config::settings_store()->button_art);
  gpu_outline_text_frame_begin();
  if (ensure_resources()) {
    load_wanted_picture();
    g_frames_ready++;
  }
}

int gpu_prompt_glyphs_render(const struct x2::native::PromptQuad *quads,
                             unsigned count, const float mvp[16]) {
  /* Outline text first, page by page, then prompt art, then key letters
     over their caps, then the controller picture. */
  constexpr unsigned kAtlasGroup = x2::native::kOutlinePagesMax;
  constexpr unsigned kLabelGroup = kAtlasGroup + 1u;
  constexpr unsigned kPictureGroup = kLabelGroup + 1u;
  constexpr unsigned kGroups = kPictureGroup + 1u;
  std::array<unsigned, kGroups> first{}, counts{};
  unsigned i, kept = 0, labels = 0;

  g_render_calls++;
  if (!count)
    return 1;
  if (!quads || count > x2::native::kPromptQuadsMax || !mvp || !g_atlas ||
      !g_labels || !g_vertices || !gpu_frame_in_progress()) {
    g_refused += count;
    return 0;
  }
  for (i = 0; i < count; i++) {
    unsigned group;
    if (quads[i].sheet == x2::native::kOutlineTextSheet) {
      if (!gpu_outline_text_place(quads[i], mvp, &g_resolved[kept], &group))
        continue;
    } else if (quads[i].sheet == X2_PICTURE_SHEET &&
               (!g_picture || quads[i].face != g_picture_make)) {
      g_picture_wanted = quads[i].face;
      continue;
    } else {
      g_resolved[kept] = quads[i];
      group = quads[i].sheet == X2_KEYCAP_SHEET_LABELS ? kLabelGroup
              : quads[i].sheet == X2_PICTURE_SHEET     ? kPictureGroup
                                                       : kAtlasGroup;
    }
    labels += (unsigned)(group == kLabelGroup);
    g_group[kept++] = (uint8_t)group;
    counts[group]++;
  }
  for (unsigned k = 1; k < kGroups; k++)
    first[k] = first[k - 1] + counts[k - 1];
  {
    std::array<unsigned, kGroups> at = first;
    for (i = 0; i < kept; i++)
      write_quad(&g_staged[at[g_group[i]]++ * 6u], &g_resolved[i]);
  }
  if (!gpu_outline_text_upload() || (labels && !labels_current()) ||
      (kept && !gpu_buffer_upload(g_vertices, 0, g_staged.data(),
                                  kept * 6u * (uint32_t)sizeof g_staged[0]))) {
    g_refused += count;
    return 0;
  }
  for (unsigned k = 0; k < kGroups; k++) {
    const GpuTexture texture = k == kAtlasGroup     ? g_atlas
                               : k == kLabelGroup   ? g_labels
                               : k == kPictureGroup ? g_picture
                                                    : gpu_outline_text_page(k);
    if (!draw_sheet(texture, first[k], counts[k], mvp)) {
      g_refused += count;
      return 0;
    }
  }
  g_drawn += kept;
  return 1;
}

void gpu_prompt_glyphs_shutdown(void) { release_resources(); }

void gpu_prompt_glyphs_report(void) {
  gpu_outline_text_report();
  x2_log_info("  Prompt GPU: %lu text-boundary call(s), %lu glyph quad(s) "
              "submitted, "
              "%lu refused; resources ready at %lu frame begin(s)\n",
              g_render_calls, g_drawn, g_refused, g_frames_ready);
  if (!g_render_calls)
    x2_log_info("        ZERO text-boundary calls -- the engine override "
                "never ran; this says nothing about atlas pixels.\n");
}

int gpu_prompt_glyphs_selftest(void) {
#ifndef X2_WITH_SDL
  x2_log_info("prompt GPU selftest: SKIPPED -- built without SDL.\n");
  return 77;
#else
  static uint32_t pixels[96u * 64u];
  /* Row-vector matrix for the same (x, 0, y) plane used by stock text. */
  static const float pixel_mvp[16] = {
      2.0f / 96.0f, 0.0f,          0.0f, 0.0f, 0.0f,  1.0f, 0.0f, 0.0f,
      0.0f,         -2.0f / 64.0f, 0.0f, 0.0f, -1.0f, 1.0f, 0.5f, 1.0f,
  };
  /* Red face B. */
  const struct x2_button_picture *cell =
      x2::native::button_picture(X2_PAD_GLYPH_FACE_B);
  struct x2::native::PromptQuad full = {
      4.0f, 12.0f, 44.0f, 52.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xffffffffu, 0x81u,
  };
  struct x2::native::PromptQuad half = full;
  struct PromptVertex check[6];
  struct x2::native::PromptQuad quads[2];
  unsigned i, changed = 0;
  unsigned full_red = 0, half_red = 0;
  int failed = 0;

  x2_log_info(
      "\n=== prompt GPU selftest: RGBA atlas, V orientation and alpha ===\n");
  full.u0 = cell->u0;
  full.v0 = cell->v0;
  full.u1 = cell->u1;
  full.v1 = cell->v1;
  half = full;
  half.x0 = 52.0f;
  half.x1 = 92.0f;
  half.color = 0x80ffffffu;
  write_quad(check, &full);
  if (check[0].v != 1.0f - cell->v1 || check[2].v != 1.0f - cell->v0) {
    x2_log_info("prompt GPU selftest: FAILED -- bottom-origin atlas UVs were "
                "not flipped at the native sampler boundary.\n");
    return 1;
  }
  if (!gpu_device_create())
    return 1;
  gpu_prompt_glyphs_frame_begin();
  quads[0] = full;
  quads[1] = half;
  if (!gpu_offscreen_begin(96, 64, 0.0f, 0.0f, 1.0f, 1.0f) ||
      !gpu_prompt_glyphs_render(quads, 2u, pixel_mvp) ||
      !gpu_offscreen_read(pixels, sizeof pixels)) {
    x2_log_info("prompt GPU selftest: FAILED -- the production atlas draw "
                "could not be read back.\n");
    gpu_offscreen_end();
    gpu_device_destroy();
    return 1;
  }
  gpu_offscreen_end();
  for (i = 0; i < 96u * 64u; i++) {
    uint32_t p = pixels[i];
    unsigned x = i % 96u;
    unsigned red = (p >> 16) & 0xffu;
    if (p != 0xff0000ffu)
      changed++;
    if (x < 48u && red > full_red)
      full_red = red;
    if (x >= 48u && red > half_red)
      half_red = red;
  }
  if (pixels[0] != 0xff0000ffu || changed < 100u) {
    x2_log_info("prompt GPU selftest: FAILED -- transparent atlas pixels did "
                "not preserve the blue background (%u pixels changed).\n",
                changed);
    failed = 1;
  }
  if (full_red < 180u || half_red < 60u || full_red <= half_red + 30u) {
    x2_log_info("prompt GPU selftest: FAILED -- RGBA red/alpha did not survive "
                "the production path (full R=%u, half R=%u).\n",
                full_red, half_red);
    failed = 1;
  }
  gpu_device_destroy();
  x2_log_info("prompt GPU selftest: %s -- %u non-background pixels; full R=%u, "
              "half R=%u.\n",
              failed ? "FAILED" : "PASS", changed, full_red, half_red);
  return failed;
#endif
}

} // namespace x2::gpu
