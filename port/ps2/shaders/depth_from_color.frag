#version 450
// A Z buffer's depth target from the colour target over the same memory (port/ps2/gs_gpu.cpp):
// the game draws Z buffers as colour too (a scene's depth downscaled for shadow volumes). The
// colour target holds the Z value's bytes as R, G, B, A; the depth is Z times the scale the
// primitives' depths use.
layout(set = 2, binding = 0) uniform sampler2D u_src;

layout(set = 3, binding = 0) uniform Conv {
    vec4 p; // scale (Z units to depth), whether 24-bit (A isn't Z), the source's offset from the destination (x, y)
} u;

void main()
{
    uvec4 c = uvec4(round(texelFetch(u_src, ivec2(gl_FragCoord.xy) + ivec2(u.p.zw), 0) * 255.0));
    uint z = c.r | (c.g << 8) | (c.b << 16);
    if (u.p.y == 0.0) {
        z |= c.a << 24;
    }
    gl_FragDepth = float(z) * u.p.x;
}
