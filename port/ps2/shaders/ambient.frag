#version 450
// The background behind a picture narrower (or shorter) than the window (port/host/host_sdl.cpp,
// "ambient mode"): a tiny copy of the frame stretched over the whole window, filtered, and dimmed.
layout(set = 2, binding = 0) uniform sampler2D u_src;

layout(set = 3, binding = 0) uniform Ambient {
    vec4 p; // the target's width and height, how bright (0..1)
} u;

layout(location = 0) out vec4 o_col;

void main()
{
    vec3 c = texture(u_src, gl_FragCoord.xy / u.p.xy).rgb;
    o_col = vec4(c * u.p.z, 1.0);
}
