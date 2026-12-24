#version 450

/* The finished picture through a power curve: black and white stay where they
 * are, and what lies between moves most in the dark. */
layout(set = 2, binding = 0) uniform sampler2D picture;
layout(set = 3, binding = 0) uniform Brightness {
    float exponent;
} brightness;

layout(location = 0) out vec4 o_color;

void main()
{
    vec4 color = texelFetch(picture, ivec2(gl_FragCoord.xy), 0);
    o_color = vec4(pow(color.rgb, vec3(brightness.exponent)), color.a);
}
