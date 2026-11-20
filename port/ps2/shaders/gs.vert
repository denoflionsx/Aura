#version 450
// The GPU renderer's vertex stage (port/ps2/gs_gpu.cpp): GS window coordinates in pixels to the
// render target. GS attributes interpolate linearly in screen space (noperspective), with the
// texture's division by Q per pixel; the GS samples at integer pixel positions, a GPU at centres,
// so positions move half a pixel.
layout(location = 0) in vec4 a_pos; // x, y (pixels), z (0..1), fog (0..255)
layout(location = 1) in vec4 a_col; // 0..255
layout(location = 2) in vec3 a_tex; // S, T, Q; or U, V (texels), 1

layout(set = 1, binding = 0) uniform Target {
    vec4 size; // width, height (pixels)
} u_target;

layout(location = 0) noperspective out vec4 v_col;
layout(location = 1) noperspective out vec3 v_tex;
layout(location = 2) noperspective out float v_fog;
// Flat shading (a sprite, IIP off): the provoking vertex's color and fog exactly. Interpolating a
// constant needn't give it back exactly on a GPU (128 can come out 127.99), and the pipeline
// truncates, as the GS does.
layout(location = 3) flat out vec4 v_flat_col;
layout(location = 4) flat out float v_flat_fog;

void main()
{
    // SDL_GPU's clip space has y up on every backend (the top row at +1).
    vec2 p = (a_pos.xy + 0.5) / u_target.size.xy * 2.0 - 1.0;
    gl_Position = vec4(p.x, -p.y, a_pos.z, 1.0);
    v_col = a_col;
    v_tex = a_tex;
    v_fog = a_pos.w;
    v_flat_col = a_col;
    v_flat_fog = a_pos.w;
}
