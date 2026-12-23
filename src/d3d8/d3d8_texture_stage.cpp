#include "d3d8_texture_stage.h"
#include "../native/x2_log.h"
#include "d3d8_com.h"
#include "d3d8_drawcall.h"
#include "d3d8_pixel_shader.h"
#include "d3d8_resource.h"

#include <stdio.h>
#include <string.h>

namespace x2::d3d8 {

#define D3DTS_TEXTURE0 16

#define D3DTSS_COLOROP 1
#define D3DTSS_COLORARG1 2
#define D3DTSS_COLORARG2 3
#define D3DTSS_ALPHAOP 4
#define D3DTSS_ALPHAARG1 5
#define D3DTSS_ALPHAARG2 6
#define D3DTSS_TEXCOORDINDEX 11
#define D3DTSS_ADDRESSU 13
#define D3DTSS_MAGFILTER 16
#define D3DTSS_MINFILTER 17
#define D3DTSS_MIPFILTER 18
#define D3DTSS_MIPMAPLODBIAS 19
#define D3DTSS_MAXANISOTROPY 21
#define D3DTSS_TEXTURETRANSFORMFLAGS 24

#define D3DTOP_DISABLE 1
#define D3DTOP_MODULATE 4

static unsigned long g_texture_unresolved;

GpuTexture d3d8_texture_stage_resolve(unsigned stage, uint32_t guest) {
  D3D8Object *texture = guest ? d3d8_object_from_guest(guest) : NULL;
  GpuTexture gpu = texture ? d3d8_resource_texture(texture) : 0;
  static uint8_t told[D3D8_MAX_STAGES];

  if (guest && !gpu) {
    g_texture_unresolved++;
    if (!told[stage]++)
      x2_log_error("d3d8: texture stage %u binds guest 0x%08x, but "
                   "it has no GPU texture; draws using it cannot "
                   "sample that stage. Reported once.\n",
                   stage, guest);
  }
  return gpu;
}

void d3d8_texture_stage_unresolved(unsigned long *count) {
  *count = g_texture_unresolved;
}

int d3d8_texture_arg(uint32_t value, const char *what) {
  switch (value) {
  case 0u:
    return GPU_TA_DIFFUSE;
  case 1u:
    return GPU_TA_CURRENT;
  case 2u:
    return GPU_TA_TEXTURE;
  case 3u:
    return GPU_TA_TFACTOR;
  default: {
    static int told;
    if (!told++)
      x2_log_error("d3d8: %s = 0x%x is an unsupported combiner "
                   "argument (SPECULAR, TEMP, or a modifier).\n",
                   what, value);
    return -1;
  }
  }
}

/* What a second texture is sampled with, from the stage that holds it: a
   camera-space normal through that stage's matrix, and its filters. */
static int lower_sampling(const D3D8State *state, unsigned stage,
                          GpuTexture texture, GpuDraw *draw) {
  static const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0,
                                     0, 0, 1, 0, 0, 0, 0, 1};
  const auto *const at = state->stage[stage];
  const uint32_t tci = at[D3DTSS_TEXCOORDINDEX].value;
  const uint32_t ttf = at[D3DTSS_TEXTURETRANSFORMFLAGS].value;
  const float *matrix;

  if ((ttf != 0u && ttf != 2u) || (tci & 0xffff0000u) != 0x00010000u) {
    x2_log_error("d3d8: stage %u asks TEXTURETRANSFORMFLAGS 0x%x and "
                 "TEXCOORDINDEX 0x%x; only CAMERASPACENORMAL with a disabled "
                 "or COUNT2 transform is implemented there. Draw refused.\n",
                 stage, ttf, tci);
    return 0;
  }
  draw->texture1 = texture;
  draw->texgen1 = GPU_TEXGEN_CAMERA_NORMAL;
  draw->texture_transform1 = (int)ttf;
  matrix = state->transform_set[D3DTS_TEXTURE0 + stage]
               ? state->transform[D3DTS_TEXTURE0 + stage].m
               : identity;
  memcpy(draw->texture_matrix1, matrix, sizeof draw->texture_matrix1);
  d3d8_worldview_transform(state, draw->worldview);
  draw->texture_clamp1 = at[D3DTSS_ADDRESSU].value == 3;
  draw->texture_point1 = at[D3DTSS_MAGFILTER].value == 1;
  draw->texture_min_filter1 =
      at[D3DTSS_MINFILTER].set ? (int)at[D3DTSS_MINFILTER].value : 1;
  draw->texture_max_anisotropy1 =
      at[D3DTSS_MAXANISOTROPY].set ? (int)at[D3DTSS_MAXANISOTROPY].value : 1;
  draw->texture_mip1 =
      at[D3DTSS_MIPFILTER].set ? (int)at[D3DTSS_MIPFILTER].value : 0;
  if (at[D3DTSS_MIPMAPLODBIAS].set) {
    uint32_t bits = at[D3DTSS_MIPMAPLODBIAS].value;
    memcpy(&draw->texture_lod_bias1, &bits, sizeof bits);
  }
  if (draw->texture_mip1 < 0 || draw->texture_mip1 > 2) {
    x2_log_error("d3d8: stage %u MIPFILTER %d is not NONE, POINT, "
                 "or LINEAR; draw refused.\n",
                 stage, draw->texture_mip1);
    return 0;
  }
  if (draw->texture_min_filter1 < 1 || draw->texture_min_filter1 > 3) {
    x2_log_error("d3d8: stage %u MINFILTER %d is not POINT, LINEAR, "
                 "or ANISOTROPIC; draw refused.\n",
                 stage, draw->texture_min_filter1);
    return 0;
  }
  return 1;
}

/* A bound pixel shader replaces every stage's operation. */
static int lower_program(const D3D8State *state, PixelProgram program,
                         GpuDraw *draw) {
  const bool textured = program == PixelProgram::GlossOnTexture;
  const unsigned reflection = textured ? 2u : 1u;
  const GpuTexture texture =
      d3d8_texture_stage_resolve(reflection, state->texture[reflection]);

  draw->texop = textured ? GPU_TEXOP_MODULATE : GPU_TEXOP_NONE;
  draw->alpha_op = draw->texop;
  draw->color_arg1 = draw->alpha_arg1 = GPU_TA_TEXTURE;
  draw->color_arg2 = draw->alpha_arg2 = GPU_TA_DIFFUSE;
  if (textured && state->texture[1] != state->texture[0]) {
    static int told;
    if (!told++)
      x2_log_error("d3d8: a reflection's gloss map is not its base texture; "
                   "the base's colours are used as its gloss. Reported "
                   "once.\n");
  }
  if (!texture)
    return 1;
  draw->texop1 = GPU_TEXOP_ADD_GLOSSED;
  draw->alpha_op1 = GPU_TEXOP_SELECT_ARG2;
  draw->alpha_arg2_1 = GPU_TA_CURRENT;
  return lower_sampling(state, reflection, texture, draw);
}

int d3d8_texture_stage1_lower(const D3D8State *state, GpuTexture texture,
                              GpuDraw *draw) {
  uint32_t op = state->stage[1][D3DTSS_COLOROP].set
                    ? state->stage[1][D3DTSS_COLOROP].value
                    : D3DTOP_DISABLE;
  uint32_t alpha_op;
  unsigned stage;
  const PixelProgram program = d3d8_ps_program(state->pixel_shader);

  if (program != PixelProgram::None)
    return lower_program(state, program, draw);

  /* As at stage 0, an enabled operation that requires TEXTURE while no
     texture is bound preserves CURRENT. Alchemy leaves this stale state on
     ordinary packets; only a bound stage-1 texture makes it a second pass. */
  if (op != D3DTOP_DISABLE && texture) {
    alpha_op = state->stage[1][D3DTSS_ALPHAOP].value;
    if (op != D3DTOP_MODULATE || alpha_op != D3DTOP_MODULATE) {
      x2_log_error("d3d8: stage 1 asks COLOROP %u, ALPHAOP %u; only the "
                   "observed MODULATE/MODULATE is implemented. "
                   "Draw refused.\n",
                   op, alpha_op);
      return 0;
    }
    draw->texop1 = GPU_TEXOP_MODULATE;
    draw->alpha_op1 = GPU_TEXOP_MODULATE;
    draw->color_arg1_1 = d3d8_texture_arg(
        state->stage[1][D3DTSS_COLORARG1].value, "stage 1 COLORARG1");
    draw->color_arg2_1 = d3d8_texture_arg(
        state->stage[1][D3DTSS_COLORARG2].value, "stage 1 COLORARG2");
    draw->alpha_arg1_1 = d3d8_texture_arg(
        state->stage[1][D3DTSS_ALPHAARG1].value, "stage 1 ALPHAARG1");
    draw->alpha_arg2_1 = d3d8_texture_arg(
        state->stage[1][D3DTSS_ALPHAARG2].value, "stage 1 ALPHAARG2");
    if (draw->color_arg1_1 < 0 || draw->color_arg2_1 < 0 ||
        draw->alpha_arg1_1 < 0 || draw->alpha_arg2_1 < 0)
      return 0;
    if (!lower_sampling(state, 1, texture, draw))
      return 0;
  }

  for (stage = 2; stage < D3D8_MAX_STAGES; stage++)
    if (state->stage[stage][D3DTSS_COLOROP].set &&
        state->stage[stage][D3DTSS_COLOROP].value != D3DTOP_DISABLE) {
      x2_log_error("d3d8: texture stage %u is enabled; this host "
                   "implements stages 0 and 1. Draw refused.\n",
                   stage);
      return 0;
    }
  return 1;
}

} // namespace x2::d3d8
