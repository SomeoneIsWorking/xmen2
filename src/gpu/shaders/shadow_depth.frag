#version 450

layout(location = 0) in vec2 v_uv;
#ifndef X2_SHADOW_CLIP_DISTANCE
layout(location = 1) in vec3 v_tile; /* see shadow_tiles.glsl */
#endif
layout(set = 2, binding = 0) uniform sampler2D caster_texture;
layout(set = 3, binding = 0) uniform ShadowCasterPixel {
    uint alpha_test;
    float alpha_ref;
} caster;

void main()
{
#ifndef X2_SHADOW_CLIP_DISTANCE
    if (any(greaterThan(abs(v_tile.xy), v_tile.zz))) discard;
#endif
    if (caster.alpha_test != 0u &&
        texture(caster_texture, v_uv).a < caster.alpha_ref) discard;
}
