/*
 * The vertex half of the shadow pass: one instance of the draw per cascade it
 * is wanted in, each placed in and clipped to that cascade's tile of the 2x2
 * atlas. The pass's viewport is the whole atlas.
 *
 * With X2_SHADOW_CLIP_DISTANCE the hardware clips to the tile; without it (the
 * browser, whose WebGPU has no clip distances) shadow_depth.frag discards what
 * falls outside.
 */
layout(location = 0) out vec2 v_uv;
#ifdef X2_SHADOW_CLIP_DISTANCE
out gl_PerVertex {
    vec4 gl_Position;
    float gl_ClipDistance[4];
};
#else
layout(location = 1) out vec3 v_tile;
#endif

layout(set = 1, binding = 0) uniform ShadowCasterState {
    mat4 shadow_mvp[4]; /* by instance: to the cascade's light clip box */
    uvec4 cascade;      /* by instance: the tile, counted along the rows */
} shadow;

void shadow_place(vec4 position, vec2 uv)
{
    vec4 p = shadow.shadow_mvp[gl_InstanceIndex] * position;
    uint tile = shadow.cascade[gl_InstanceIndex];
    /* Clip space has y up; the atlas's first row is its top one. */
    vec2 centre = vec2((tile & 1u) == 0u ? -0.5 : 0.5, tile < 2u ? 0.5 : -0.5);
#ifdef X2_SHADOW_CLIP_DISTANCE
    gl_ClipDistance[0] = p.w - p.x;
    gl_ClipDistance[1] = p.w + p.x;
    gl_ClipDistance[2] = p.w - p.y;
    gl_ClipDistance[3] = p.w + p.y;
#else
    v_tile = p.xyw;
#endif
    gl_Position = vec4(p.xy * 0.5 + centre * p.w, p.zw);
    v_uv = uv;
}
