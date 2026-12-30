#include "shadow_policy.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "test_shadow_policy: line %d failed: %s\n", __LINE__,    \
              #condition);                                                     \
      exit(1);                                                                 \
    }                                                                          \
    checks++;                                                                  \
  } while (0)

static const uint32_t RESOLUTION = 1024;
static const float NEAR_PLANE = 50.0f, FAR_PLANE = 4000.0f;
static const float TAN_HALF_FOV = 0.57735f, ASPECT = 1.3333f;
static const float EYE_X = 100.0f, EYE_Y = 300.0f, EYE_Z = -200.0f;

static void identity(float matrix[16]) {
  memset(matrix, 0, sizeof(float) * 16);
  matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1.0f;
}

static GpuDraw scene_draw(void) {
  GpuDraw draw;
  memset(&draw, 0, sizeof draw);
  draw.vertex_stride = 24;
  draw.pos_offset = 0;
  draw.normal_offset = 12;
  draw.prim = GPU_PRIM_TRIANGLELIST;
  draw.prim_count = 2;
  draw.depth_test = 1;
  draw.depth_write = 1;
  draw.lighting = 1;
  draw.nlights = 1;
  draw.light[0].type = GPU_LIGHT_DIRECTIONAL;
  draw.light[0].diffuse[0] = draw.light[0].diffuse[1] = 1.0f;
  draw.light[0].diffuse[2] = draw.light[0].diffuse[3] = 1.0f;
  draw.light[0].direction[1] = -0.70710678f;
  draw.light[0].direction[2] = -0.70710678f;
  identity(draw.world);
  identity(draw.mvp);
  return draw;
}

/* A camera at (x, y, z) looking down +z with a D3D left-handed projection, in
 * the row-vector convention: clip = [p 1] * mvp. */
static GpuDraw camera_draw(float x, float y, float z) {
  GpuDraw draw = scene_draw();
  float range = FAR_PLANE / (FAR_PLANE - NEAR_PLANE);
  memset(draw.mvp, 0, sizeof draw.mvp);
  draw.mvp[0] = 1.0f / (TAN_HALF_FOV * ASPECT);
  draw.mvp[5] = 1.0f / TAN_HALF_FOV;
  draw.mvp[10] = range;
  draw.mvp[11] = 1.0f;
  draw.mvp[12] = -x * draw.mvp[0];
  draw.mvp[13] = -y * draw.mvp[5];
  draw.mvp[14] = -(z + NEAR_PLANE) * range;
  draw.mvp[15] = -z;
  return draw;
}

static void light_clip(const float matrix[16], const float p[3], float out[3]) {
  for (unsigned column = 0; column < 3; column++)
    out[column] = p[0] * matrix[column] + p[1] * matrix[4 + column] +
                  p[2] * matrix[8 + column] + matrix[12 + column];
}

static void test_roles_and_matrices(void) {
  GpuDraw draw = scene_draw();
  x2::gpu::GpuShadowFramePolicy frame;
  float matrix[16];
  unsigned roles = x2::gpu::gpu_shadow_draw_roles(&draw);

  CHECK((roles & x2::gpu::GPU_SHADOW_CASTER) != 0);
  CHECK((roles & x2::gpu::GPU_SHADOW_RECEIVER) != 0);
  /* The identity camera is orthographic: view depth runs along its axis. */
  CHECK(x2::gpu::gpu_shadow_frame_policy(&draw, nullptr, RESOLUTION, &frame));
  CHECK(frame.view_near == 0.0f && fabsf(frame.view_far - 1.0f) < 1e-5f);
  for (unsigned c = 0; c < x2::gpu::GPU_SHADOW_CASCADES; c++) {
    x2::gpu::gpu_shadow_draw_matrix(&frame, c, &draw, matrix);
    for (unsigned i = 0; i < 16; i++)
      CHECK(isfinite(matrix[i]));
  }

  draw.programmable = 1;
  roles = x2::gpu::gpu_shadow_draw_roles(&draw);
  CHECK((roles & x2::gpu::GPU_SHADOW_CASTER) != 0);
  CHECK((roles & x2::gpu::GPU_SHADOW_RECEIVER) != 0);
  x2::gpu::gpu_shadow_draw_matrix(&frame, 0, &draw, matrix);
  for (unsigned i = 0; i < 16; i++)
    CHECK(isfinite(matrix[i]));

  draw.alpha_test = 1;
  draw.uv_offset = 16;
  CHECK((x2::gpu::gpu_shadow_draw_roles(&draw) & x2::gpu::GPU_SHADOW_CASTER) !=
        0);
  draw.uv_offset = -1;
  CHECK(x2::gpu::gpu_shadow_draw_roles(&draw) == x2::gpu::GPU_SHADOW_NONE);
  draw.alpha_test = 0;
  draw.blend_enable = 1;
  CHECK(x2::gpu::gpu_shadow_draw_roles(&draw) == x2::gpu::GPU_SHADOW_NONE);
  draw.blend_enable = 0;
  draw.pretransformed = 1;
  CHECK(x2::gpu::gpu_shadow_draw_roles(&draw) == x2::gpu::GPU_SHADOW_NONE);
}

static void test_splits_and_fit(void) {
  GpuDraw draw = camera_draw(EYE_X, EYE_Y, EYE_Z);
  x2::gpu::GpuShadowFramePolicy frame;
  CHECK(x2::gpu::gpu_shadow_frame_policy(&draw, nullptr, RESOLUTION, &frame));
  CHECK(fabsf(frame.view_near - NEAR_PLANE) < 0.1f);
  CHECK(fabsf(frame.view_far - FAR_PLANE) < 1.0f);
  CHECK(frame.cascade[0].slice_near == frame.view_near);
  CHECK(frame.cascade[x2::gpu::GPU_SHADOW_CASCADES - 1].split_far ==
        frame.view_far);
  for (unsigned c = 0; c < x2::gpu::GPU_SHADOW_CASCADES; c++) {
    const x2::gpu::GpuShadowCascade *cascade = &frame.cascade[c];
    CHECK(cascade->split_far > cascade->slice_near);
    CHECK(cascade->blend_start > cascade->slice_near &&
          cascade->blend_start < cascade->split_far);
    if (c) {
      const x2::gpu::GpuShadowCascade *previous = &frame.cascade[c - 1];
      CHECK(cascade->split_far > previous->split_far);
      /* Each slice starts where the previous cascade's blend band does. */
      CHECK(cascade->slice_near == previous->blend_start);
      CHECK(cascade->texel_world > previous->texel_world);
    }
    for (unsigned corner = 0; corner < 8; corner++) {
      float depth = corner < 4 ? cascade->slice_near : cascade->split_far;
      float half_y = depth * TAN_HALF_FOV, half_x = half_y * ASPECT;
      float world[3] = {EYE_X + (corner & 1 ? half_x : -half_x),
                        EYE_Y + (corner & 2 ? half_y : -half_y), EYE_Z + depth};
      float clip[3];
      light_clip(cascade->light_view_projection, world, clip);
      CHECK(clip[0] >= -1.0001f && clip[0] <= 1.0001f);
      CHECK(clip[1] >= -1.0001f && clip[1] <= 1.0001f);
      CHECK(clip[2] >= -0.0001f && clip[2] <= 1.0001f);
    }
    /* A caster a thousand units toward the light, outside the view, still
     * lands inside the depth range. */
    {
      float on_slice[3] = {EYE_X, EYE_Y, EYE_Z + cascade->slice_near};
      float lifted[3], clip[3];
      for (unsigned axis = 0; axis < 3; axis++)
        lifted[axis] = on_slice[axis] - frame.light_direction[axis] * 1000.0f;
      light_clip(cascade->light_view_projection, lifted, clip);
      CHECK(clip[2] >= 0.0f && clip[2] <= 1.0f);
    }
  }
  /* The old single fit left 6.85 world units per texel. */
  CHECK(frame.cascade[0].texel_world < 1.0f);
}

static void test_texel_snapping(void) {
  GpuDraw base = camera_draw(500.0f, EYE_Y, 0.0f);
  x2::gpu::GpuShadowFramePolicy reference;
  CHECK(
      x2::gpu::gpu_shadow_frame_policy(&base, nullptr, RESOLUTION, &reference));
  for (unsigned c = 0; c < x2::gpu::GPU_SHADOW_CASCADES; c++) {
    const float texel = reference.cascade[c].texel_world;
    float previous[16];
    unsigned changes = 0;
    for (unsigned step = 0; step < 20; step++) {
      /* This light's right axis is world x, so the camera slides along it. */
      GpuDraw draw =
          camera_draw(500.0f + (float)step * 0.05f * texel, EYE_Y, 0.0f);
      x2::gpu::GpuShadowFramePolicy frame;
      const float *matrix;
      CHECK(
          x2::gpu::gpu_shadow_frame_policy(&draw, nullptr, RESOLUTION, &frame));
      matrix = frame.cascade[c].light_view_projection;
      if (step) {
        for (unsigned i = 0; i < 16; i++)
          if (i != 12)
            CHECK(matrix[i] == previous[i]);
        if (matrix[12] != previous[12])
          changes++;
      }
      memcpy(previous, matrix, sizeof previous);
    }
    /* Moving under one texel shifts the snapped centre at most once. */
    CHECK(changes <= 1);
    {
      GpuDraw moved = camera_draw(500.0f + 3.0f * texel, EYE_Y, 0.0f);
      x2::gpu::GpuShadowFramePolicy shifted;
      CHECK(x2::gpu::gpu_shadow_frame_policy(&moved, nullptr, RESOLUTION,
                                             &shifted));
      CHECK(shifted.cascade[c].light_view_projection[12] !=
            reference.cascade[c].light_view_projection[12]);
    }
  }
}

/* The game hands its draws and its light over relative to the camera. A spot on
 * the ground must keep its place between the map's texels while the camera
 * moves and turns, or every shadow's edge crawls and flickers. */
static void test_shadows_stay_while_the_camera_moves(void) {
  const float spot[3] = {1200.0f, 900.0f, 0.0f};
  const float light[3] = {0.4f, 0.3f, -0.866f};
  float first[x2::gpu::GPU_SHADOW_CASCADES][2];
  for (unsigned step = 0; step < 40; step++) {
    const float turned = 0.02f * (float)step, tilt = 0.6f;
    const float ct = cosf(turned), st = sinf(turned);
    const float cp = cosf(tilt), sp = sinf(tilt);
    const float eye[3] = {1000.0f + 3.37f * (float)step,
                          700.0f + 1.91f * (float)step, 900.0f};
    /* Rows: the scene's axes in the camera's space, looking along +z. */
    const float x[3] = {ct, st, 0.0f};
    const float y[3] = {st * sp, -ct * sp, cp};
    float ahead[3], view[16], length;
    const x2::gpu::GpuShadowScene scene = {view, false};
    GpuDraw draw = camera_draw(0.0f, 0.0f, 0.0f);
    float at[3], spot_seen[3];
    x2::gpu::GpuShadowFramePolicy frame;
    /* The third axis completes the other two. */
    ahead[0] = x[1] * y[2] - x[2] * y[1];
    ahead[1] = x[2] * y[0] - x[0] * y[2];
    ahead[2] = x[0] * y[1] - x[1] * y[0];
    length =
        sqrtf(ahead[0] * ahead[0] + ahead[1] * ahead[1] + ahead[2] * ahead[2]);
    identity(view);
    for (unsigned axis = 0; axis < 3; axis++) {
      view[axis * 4 + 0] = x[axis];
      view[axis * 4 + 1] = y[axis];
      view[axis * 4 + 2] = ahead[axis] / length;
    }
    for (unsigned column = 0; column < 3; column++) {
      view[12 + column] = -(eye[0] * view[column] + eye[1] * view[4 + column] +
                            eye[2] * view[8 + column]);
      draw.light[0].direction[column] = light[0] * view[column] +
                                        light[1] * view[4 + column] +
                                        light[2] * view[8 + column];
      spot_seen[column] = spot[0] * view[column] + spot[1] * view[4 + column] +
                          spot[2] * view[8 + column] + view[12 + column];
    }
    CHECK(x2::gpu::gpu_shadow_frame_policy(&draw, &scene, RESOLUTION, &frame));
    for (unsigned c = 0; c < x2::gpu::GPU_SHADOW_CASCADES; c++) {
      light_clip(frame.cascade[c].light_view_projection, spot_seen, at);
      for (unsigned k = 0; k < 2; k++) {
        const float texels = at[k] * 0.5f * (float)RESOLUTION;
        const float between = texels - floorf(texels);
        float moved;
        if (!step)
          first[c][k] = between;
        moved = fabsf(between - first[c][k]);
        CHECK(fminf(moved, 1.0f - moved) < 0.05f);
      }
    }
  }
}

/* Lamps come as directional lights as long as their way to the object drawn,
 * and vary with it. Taken for the sun, they swing every shadow about. */
static void test_lamps_are_not_the_sun(void) {
  float view[16];
  GpuDraw draw = camera_draw(0.0f, 0.0f, 0.0f);
  x2::gpu::GpuShadowFramePolicy frame;
  x2::gpu::GpuShadowScene scene = {view, false};
  identity(view);
  draw.light[1] = draw.light[0];
  draw.light[0].direction[0] = -58.0f;
  draw.light[0].direction[1] = -617.0f;
  draw.light[0].direction[2] = -3.0f;
  draw.nlights = 2;
  CHECK(x2::gpu::gpu_shadow_frame_policy(&draw, &scene, RESOLUTION, &frame));
  CHECK(fabsf(frame.light_direction[0]) < 1e-4f);
  CHECK(fabsf(frame.light_direction[1] + 0.7071f) < 1e-3f);
  /* A draw with lamps only waits for one with the sun, unless there is none. */
  draw.nlights = 1;
  CHECK(!x2::gpu::gpu_shadow_frame_policy(&draw, &scene, RESOLUTION, &frame));
  scene.sunless = true;
  CHECK(x2::gpu::gpu_shadow_frame_policy(&draw, &scene, RESOLUTION, &frame));
  CHECK(frame.light_direction[2] == -1.0f);
}

static float coordinate(uint32_t *state, float reach) {
  *state = *state * 1664525u + 1013904223u;
  return ((float)(*state >> 8) / 16777216.0f * 2.0f - 1.0f) * reach;
}

/* A cascade may only leave a caster out when no receiver it serves could be
 * shadowed by it. Receivers are points of the view inside the cascade's slice;
 * a caster shadows one when the ray from the receiver back to the light passes
 * through the caster's box, grown by the texels the filter reaches. Most
 * casters away from a slice must be left out, or the check excludes nothing.
 */
static int ray_meets_box(const float receiver[3], const float light[3],
                         const float turn[2], const float at[3],
                         const x2::gpu::GpuVertexBox *box, float grown) {
  float near_t = 0.0f, far_t = INFINITY, p[3], d[3];
  const float rel[3] = {receiver[0] - at[0], receiver[1] - at[1],
                        receiver[2] - at[2]};
  /* Into the box's own axes: the transpose of its turn about y. */
  p[0] = rel[0] * turn[0] - rel[2] * turn[1];
  p[1] = rel[1];
  p[2] = rel[0] * turn[1] + rel[2] * turn[0];
  d[0] = -(light[0] * turn[0] - light[2] * turn[1]);
  d[1] = -light[1];
  d[2] = -(light[0] * turn[1] + light[2] * turn[0]);
  for (unsigned axis = 0; axis < 3; axis++) {
    const float low = box->low[axis] - grown, high = box->high[axis] + grown;
    float a, b;
    if (fabsf(d[axis]) < 1e-6f) {
      if (p[axis] < low || p[axis] > high)
        return 0;
      continue;
    }
    a = (low - p[axis]) / d[axis];
    b = (high - p[axis]) / d[axis];
    near_t = fmaxf(near_t, fminf(a, b));
    far_t = fminf(far_t, fmaxf(a, b));
  }
  return near_t <= far_t;
}

static void test_casters_left_out(void) {
  GpuDraw draw = camera_draw(EYE_X, EYE_Y, EYE_Z);
  x2::gpu::GpuShadowFramePolicy frame;
  unsigned left_out[x2::gpu::GPU_SHADOW_CASCADES] = {0};
  unsigned shadowing = 0;
  uint32_t state = 7;
  CHECK(x2::gpu::gpu_shadow_frame_policy(&draw, nullptr, RESOLUTION, &frame));
  for (unsigned c = 0; c < x2::gpu::GPU_SHADOW_CASCADES; c++)
    CHECK(frame.cascade[c].outline.edges >= 4 &&
          frame.cascade[c].outline.edges <= 8);
  for (unsigned n = 0; n < 3000; n++) {
    const float angle = coordinate(&state, 3.14159f);
    const float turn[2] = {cosf(angle), sinf(angle)};
    const float depth = 2100.0f + coordinate(&state, 2100.0f);
    const float at[3] = {EYE_X + coordinate(&state, depth),
                         EYE_Y + coordinate(&state, depth), EYE_Z + depth};
    x2::gpu::GpuVertexBox box;
    identity(draw.world);
    draw.world[0] = draw.world[10] = turn[0];
    draw.world[2] = -turn[1];
    draw.world[8] = turn[1];
    memcpy(&draw.world[12], at, sizeof at);
    for (unsigned axis = 0; axis < 3; axis++) {
      box.low[axis] = coordinate(&state, 100.0f);
      box.high[axis] = box.low[axis] + 100.0f + coordinate(&state, 100.0f);
    }
    for (unsigned c = 0; c < x2::gpu::GPU_SHADOW_CASCADES; c++) {
      const x2::gpu::GpuShadowCascade *cascade = &frame.cascade[c];
      float matrix[16];
      int reaches;
      x2::gpu::gpu_shadow_draw_matrix(&frame, c, &draw, matrix);
      reaches =
          x2::gpu::gpu_shadow_caster_reaches(&cascade->outline, matrix, &box);
      left_out[c] += !reaches;
      for (unsigned r = 0; r < 60; r++) {
        const float middle = 0.5f * (cascade->slice_near + cascade->split_far);
        const float d =
            middle + coordinate(&state, 0.5f * (cascade->split_far -
                                                cascade->slice_near));
        const float receiver[3] = {
            EYE_X + coordinate(&state, d * TAN_HALF_FOV * ASPECT),
            EYE_Y + coordinate(&state, d * TAN_HALF_FOV), EYE_Z + d};
        if (ray_meets_box(receiver, frame.light_direction, turn, at, &box,
                          3.0f * cascade->texel_world)) {
          shadowing++;
          CHECK(reaches);
        }
      }
    }
  }
  CHECK(shadowing > 1000);
  CHECK(left_out[0] > 2000 && left_out[1] > 1500 && left_out[2] > 750);

  /* Behind everything the slice holds, a caster shadows nothing; nearer the
   * light than the clip box, it still does. */
  {
    const x2::gpu::GpuShadowOutline *outline = &frame.cascade[1].outline;
    x2::gpu::GpuVertexBox box = {{-0.1f, -0.1f, -50.0f}, {0.1f, 0.1f, -40.0f}};
    float matrix[16];
    identity(matrix);
    CHECK(x2::gpu::gpu_shadow_caster_reaches(outline, matrix, &box));
    matrix[14] = 60.0f;
    CHECK(!x2::gpu::gpu_shadow_caster_reaches(outline, matrix, &box));
    matrix[3] = 0.5f; /* the outline moves with w */
    CHECK(x2::gpu::gpu_shadow_caster_reaches(outline, matrix, &box));
  }
}

int main(void) {
  test_roles_and_matrices();
  test_splits_and_fit();
  test_texel_snapping();
  test_shadows_stay_while_the_camera_moves();
  test_lamps_are_not_the_sun();
  test_casters_left_out();
  printf("test_shadow_policy: %d checks passed\n", checks);
  return 0;
}
