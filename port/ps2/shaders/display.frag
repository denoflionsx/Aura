#version 450
// The displayed frame (port/ps2/gs_gpu.cpp's compose_display): the two read circuits merged as the
// PCRTC does, from the targets the displayed buffers are, in 8-bit integer steps as gs.cpp's
// read-out has them. Circuit 2 (or the background colour) is the back, circuit 1 blended over
// it by its alpha (or PMODE's ALP), alpha out 255.
layout(set = 2, binding = 0) uniform sampler2D u_c1;
layout(set = 2, binding = 1) uniform sampler2D u_c2;

layout(set = 3, binding = 0) uniform Display {
    ivec4 flags;  // 1 circuit 1 on, 2 circuit 2 on, 4 SLBG, 8 MMOD, 16 circuit 1 24-bit, 32 circuit 2
                  // 24-bit; y: ALP; z: BGCOLOR (0xBBGGRR)
    ivec4 c1;     // circuit 1: its region's origin in the target (x, y), the offset into it (x, y)
    ivec4 c1size; // circuit 1: the region's size, its offset from circuit 2 (x, y)
    ivec4 c2;
    ivec4 c2size; // circuit 2: the region's size; zw: circuit 1's displayed size
} u;

layout(location = 0) out vec4 o_col;

// A circuit's pixel (x, y), 0 outside its region; a 24-bit buffer's alpha 0x80.
ivec4 circuit(sampler2D s, ivec4 c, ivec2 size, bool is24, int x, int y)
{
    x += c.z;
    y += c.w;
    if (x < 0 || y < 0 || x >= size.x || y >= size.y) {
        return ivec4(0);
    }
    ivec4 v = ivec4(round(texelFetch(s, ivec2(c.x + x, c.y + y), 0) * 255.0));
    if (is24) {
        v.a = 0x80;
    }
    return v;
}

void main()
{
    int x = int(gl_FragCoord.x), y = int(gl_FragCoord.y);
    int f = u.flags.x;
    ivec4 back;
    if ((f & 2) != 0 && (f & 4) == 0) {
        back = circuit(u_c2, u.c2, u.c2size.xy, (f & 32) != 0, x, y);
    }
    else {
        back = ivec4(u.flags.z & 255, (u.flags.z >> 8) & 255, (u.flags.z >> 16) & 255, 0);
    }
    ivec4 o = back;
    if ((f & 1) != 0) {
        int x1 = x - u.c1size.z, y1 = y - u.c1size.w;
        if (x1 >= 0 && y1 >= 0 && x1 < u.c2size.z && y1 < u.c2size.w) {
            ivec4 front = circuit(u_c1, u.c1, u.c1size.xy, (f & 16) != 0, x1, y1);
            int a = (f & 8) != 0 ? u.flags.y : min(255, front.a * 2);
            int t = a + (a >> 7);
            o = (back * (256 - t) + front * t) >> 8;
        }
    }
    o_col = vec4(vec3(o.rgb) / 255.0, 1.0);
}
