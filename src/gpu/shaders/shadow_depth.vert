#version 450
#extension GL_GOOGLE_include_directive : require

layout(location = 0) in vec4 in_pos;
layout(location = 1) in vec2 in_uv;

#include "shadow_tiles.glsl"

void main()
{
    shadow_place(in_pos, in_uv);
}
