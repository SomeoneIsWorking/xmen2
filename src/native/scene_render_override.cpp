/*
 * The start and end of a scene, for the port's own shadows.
 *
 * The game draws through scenes. The one a level is in keeps the level's
 * lights itself: before each render it picks up to four of the level's own
 * directional lights and up to four of its lamps, then renders. A lamp reaches
 * the renderer as a directional light too, pointing to each object it lights,
 * so only here is the sun known for what it is, and known before the first
 * draw (decomp docs/notes/shadows.md).
 *
 * The render sets the camera's projection and hands its view to the walk of
 * the scene. That call is where the shadows learn camera and sun together.
 */
#include "../gpu/gpu_shadow.h"

#include "guest_body.h"
#include "guest_memory.h"
#include "libigsg_symbols.hpp"
#include "ui_transform.h"
#include "x86rt.h"
#include "x86rt_native.h"
#include "xmen2_symbols.hpp"

#include <cstdint>

namespace x2::native {

namespace {

namespace exe = x2::symbols::xmen2;
namespace igsg = x2::symbols::libigsg;

constexpr std::uint32_t kExeBase = 0x00400000u;

/* The scene's chosen directional lights. */
constexpr std::uint32_t kLights = 0x1f9cu;
constexpr std::uint32_t kLightCount = 0x20a0u;
constexpr std::uint32_t kMostLights = 4u;
struct SceneLight {
  /* kWorldLight, or one that lights the characters only. */
  std::uint32_t kind;
  float direction[3];
  float attenuation[3];
  float ambient[4];
  float diffuse[4];
  std::uint32_t on;
};
static_assert(sizeof(SceneLight) == 0x40);
constexpr std::uint32_t kWorldLight = 2u;

/* The lit scene being rendered, or 0. */
std::uint32_t s_scene;

void find_sun(std::uint32_t scene, x2::gpu::GpuShadowScene *out) {
  const std::uint32_t count = RD32(scene + kLightCount);
  for (std::uint32_t i = 0; i < count && i < kMostLights; i++) {
    SceneLight light;
    guest_memory_read(scene + kLights + i * sizeof light, &light, sizeof light);
    if (light.kind != kWorldLight ||
        light.diffuse[0] + light.diffuse[1] + light.diffuse[2] <= 0.0f)
      continue;
    out->has_sun = true;
    for (int k = 0; k < 3; k++)
      out->sun[k] = light.direction[k];
    return;
  }
}

/* Scene::render(root, bool), of every kind of scene. */
void scene_render(CPU *C) {
  const std::uint32_t scene = C->reg[kX86pEcx];
  const std::uint32_t outer = s_scene;
  const std::uint32_t lit =
      x86_module_base("XMen2.exe") + (exe::LitScene_Virtuals - kExeBase);
  s_scene = RD32(scene) == lit ? scene : 0u;
  x86_guest_body(C, "XMen2.exe", exe::Scene_Render);
  if (s_scene)
    gpu_shadow_scene_end();
  s_scene = outer;
}

/* igCommonTraversal::setViewMatrix(view). */
void set_view_matrix(CPU *C) {
  const std::uint32_t view = RD32(C->reg[kX86pEsp] + 4u);
  x2::gpu::GpuShadowScene scene{};
  if (s_scene && ui_transform_camera(scene.view_projection)) {
    guest_memory_read(view, scene.view, sizeof scene.view);
    find_sun(s_scene, &scene);
    gpu_shadow_scene_begin(&scene);
  }
  x86_guest_body(C, "libIGSg.dll", igsg::igCommonTraversal_setViewMatrix);
}

__attribute__((constructor)) void register_scene_render(void) {
  x86_register_override("XMen2.exe", exe::Scene_Render, scene_render);
  x86_register_override("libIGSg.dll", igsg::igCommonTraversal_setViewMatrix,
                        set_view_matrix);
}

} // namespace

} // namespace x2::native
