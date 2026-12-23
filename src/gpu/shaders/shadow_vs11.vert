/*
 * A VS 1.1 draw into the shadow map: the guest's program
 * (vs11_program.glsl), then shadow_tiles.glsl's transform of its oPos.
 */
#version 450
#extension GL_GOOGLE_include_directive : require

#include "vs11_program.glsl"
#include "shadow_tiles.glsl"

void main()
{
    vs11_run();
    shadow_place(vs11_reg[VS11_OUT_POS], vs11_reg[VS11_OUT_T0].xy);
}
