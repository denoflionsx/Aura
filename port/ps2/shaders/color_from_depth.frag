#version 450
// A Z buffer read as colour (port/ps2/gs_gpu.cpp): a page of a depth target into the colour
// target over the same memory, as the Z value's bytes in R, G, B, A (24-bit Z: A 0).
layout(set = 2, binding = 0) uniform sampler2D u_depth;

layout(set = 3, binding = 0) uniform Conv {
    ivec4 p; // the source pixel's offset from the destination's (x, y); bits (32, 24 or 16)
} u;

layout(location = 0) out vec4 o_col;

void main()
{
    float f = texelFetch(u_depth, ivec2(gl_FragCoord.xy) + u.p.xy, 0).r;
    uint z;
    if (u.p.z == 32) {
        z = uint(min(f * 4294967296.0, 4294967040.0)); // (the largest float under 2^32)
    }
    else if (u.p.z == 24) {
        z = uint(min(f * 16777216.0, 16777215.0));
    }
    else {
        z = uint(min(f * 65536.0, 65535.0));
    }
    o_col = vec4(float(z & 255u), float((z >> 8) & 255u), float((z >> 16) & 255u), float(z >> 24)) / 255.0;
}
