#version 450
// The GPU renderer's fragment stage (port/ps2/gs_gpu.cpp): the GS pixel pipeline up to the frame
// buffer, as gs.cpp's rasterizer has it (shade, sample, tex_function, the alpha test), in 8-bit
// integer steps. Blending and the depth test are the pipeline's.
layout(location = 0) noperspective in vec4 v_col;
layout(location = 1) noperspective in vec3 v_tex;
layout(location = 2) noperspective in float v_fog;
layout(location = 3) flat in vec4 v_flat_col;
layout(location = 4) flat in float v_flat_fog;

layout(location = 0) out vec4 o_col;

layout(set = 2, binding = 0) uniform sampler2D u_tex;

layout(set = 3, binding = 0) uniform Draw {
    ivec4 tex;    // width, height, TFX, flags: 1 TME, 2 TCC, 4 FST, 8 FGE, 16 bilinear, 32 IIP;
                  // bits 8-11: mipmap levels (a texture pack's replacement: each half the one before)
    ivec4 wrap;   // WMS, WMT, MINU | MAXU << 16, MINV | MAXV << 16
    ivec4 test;   // ATE, ATST, AREF, which pixels: 0 all, 1 passing, 2 failing
    ivec4 outp;   // what alpha goes out: 0 the stored alpha (a | FBA), 1 the blend factor As/128,
                  // 2 the blend factor FIX/128; FIX; FBA; texel alpha: bit 0 from TEXA (a 24-bit
                  // texture read from a render target), TA0 << 8, AEM << 16
    vec4 fogcol;  // 0..255; w: the texture's scale (a render target sampled at the GPU's scale: 1..4)
} u;

int wrap_coord(int c, int mode, int size, int mn, int mx)
{
    if (mode == 0) {
        return c & (size - 1);
    }
    if (mode == 1) {
        return clamp(c, 0, size - 1);
    }
    if (mode == 2) {
        return clamp(c, mn, mx);
    }
    return (c & mn) | mx;
}

// A coordinate in texels of a texture at s times the GS's resolution: wrapped as the GS would wrap
// the texel it lies in (native units), keeping its place inside it unless clamped.
int wrap_scaled(int c, int mode, int size, int mn, int mx, int s)
{
    if (s == 1) {
        return clamp(wrap_coord(c, mode, size, mn, mx), 0, size - 1);
    }
    int ci = c >= 0 ? c / s : (c - s + 1) / s;
    int f = c - ci * s;
    int cw = clamp(wrap_coord(ci, mode, size, mn, mx), 0, size - 1);
    if (cw != ci && (mode == 1 || mode == 2)) {
        f = ci < cw ? 0 : s - 1; // clamped: the edge texel's edge
    }
    return cw * s + f;
}

// The texel at (x, y) of mipmap level `level`, whose scale is s (texels per the game's texel).
ivec4 texel(int x, int y, int s, int level)
{
    x = wrap_scaled(x, u.wrap.x, u.tex.x, u.wrap.z & 0xffff, u.wrap.z >> 16, s);
    y = wrap_scaled(y, u.wrap.y, u.tex.y, u.wrap.w & 0xffff, u.wrap.w >> 16, s);
    ivec4 t = ivec4(round(texelFetch(u_tex, ivec2(x, y), level) * 255.0));
    if ((u.outp.w & 1) != 0) {
        t.a = ((u.outp.w >> 16) != 0 && t.r == 0 && t.g == 0 && t.b == 0) ? 0 : ((u.outp.w >> 8) & 0xff);
    }
    return t;
}

ivec4 lerp8(ivec4 a, ivec4 b, int f) // a + (b - a) * f / 256, as gs.cpp's lerp_rgba
{
    return (a * (256 - f) + b * f) >> 8;
}

// tu, tv: in the game's texels. level: the mipmap level (0 the texture's own).
ivec4 sample_tex(float tu, float tv, int level)
{
    int s = max(int(u.fogcol.w), 1) >> level; // (texels at the level's scale)
    tu *= float(s);
    tv *= float(s);
    if ((u.tex.w & 16) == 0) {
        // (a coordinate interpolated to just under a whole texel, as a GPU may, still floors to it)
        return texel(int(floor(tu + 1.0 / 512.0)), int(floor(tv + 1.0 / 512.0)), s, level);
    }
    tu -= 0.5;
    tv -= 0.5;
    int iu = int(floor(tu)), iv = int(floor(tv));
    int au = int((tu - float(iu)) * 256.0), av = int((tv - float(iv)) * 256.0);
    ivec4 t00 = texel(iu, iv, s, level), t10 = texel(iu + 1, iv, s, level), t01 = texel(iu, iv + 1, s, level), t11 = texel(iu + 1, iv + 1, s, level);
    return lerp8(lerp8(t00, t10, au), lerp8(t01, t11, au), av);
}

bool alpha_pass(int a)
{
    int atst = u.test.y, aref = u.test.z;
    switch (atst) {
    case 0: return false;
    case 1: return true;
    case 2: return a < aref;
    case 3: return a <= aref;
    case 4: return a == aref;
    case 5: return a >= aref;
    case 6: return a > aref;
    default: return a != aref;
    }
}

void main()
{
    bool iip = (u.tex.w & 32) != 0;
    ivec4 c = clamp(ivec4(iip ? v_col : v_flat_col), 0, 255);
    float fog = iip ? v_fog : v_flat_fog;
    if ((u.tex.w & 1) != 0) {
        float tu, tv;
        if ((u.tex.w & 4) != 0) {
            tu = v_tex.x;
            tv = v_tex.y;
        }
        else {
            float q = v_tex.z != 0.0 ? v_tex.z : 1e-20;
            tu = v_tex.x / q * float(u.tex.x);
            tv = v_tex.y / q * float(u.tex.y);
        }
        // A replacement's mipmap: the level whose texels a pixel spans about one of (the derivatives
        // are taken here, in the draw-uniform branch).
        int levels = (u.tex.w >> 8) & 15, level = 0;
        if (levels > 1) {
            vec2 st = vec2(tu, tv) * max(u.fogcol.w, 1.0);
            vec2 dx = dFdx(st), dy = dFdy(st);
            float lod = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12));
            level = clamp(int(floor(lod + 0.5)), 0, levels - 1);
        }
        ivec4 t = sample_tex(tu, tv, level);
        bool tcc = (u.tex.w & 2) != 0;
        int tfx = u.tex.z;
        ivec4 o;
        if (tfx == 0) {
            o.rgb = clamp((c.rgb * t.rgb) >> 7, 0, 255);
            o.a = tcc ? clamp((c.a * t.a) >> 7, 0, 255) : c.a;
        }
        else if (tfx == 1) {
            o.rgb = t.rgb;
            o.a = tcc ? t.a : c.a;
        }
        else if (tfx == 2) {
            o.rgb = clamp(((c.rgb * t.rgb) >> 7) + c.a, 0, 255);
            o.a = tcc ? clamp(t.a + c.a, 0, 255) : c.a;
        }
        else {
            o.rgb = clamp(((c.rgb * t.rgb) >> 7) + c.a, 0, 255);
            o.a = tcc ? t.a : c.a;
        }
        c = o;
    }
    if ((u.tex.w & 8) != 0) {
        int f = clamp(int(fog), 0, 255);
        c.rgb = (f * c.rgb + (255 - f) * ivec3(u.fogcol.rgb)) >> 8;
    }
    if (u.test.x != 0 && u.test.w != 0) {
        bool pass = alpha_pass(c.a);
        if ((u.test.w == 1) != pass) {
            discard;
        }
    }
    float a;
    if (u.outp.x == 1) {
        a = min(float(c.a) / 128.0, 1.0);
    }
    else if (u.outp.x == 2) {
        a = min(float(u.outp.y) / 128.0, 1.0);
    }
    else {
        a = float((c.a | (u.outp.z != 0 ? 0x80 : 0)) & 0xff) / 255.0;
    }
    o_col = vec4(vec3(c.rgb) / 255.0, a);
}
