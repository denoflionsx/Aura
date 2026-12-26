// Reverse Z. PS2 focus uses two layers, each with a short transition.
float Circle_Of_Confusion(float depth, float projA, float projB, float focus, float farZ, int mode)
{
    float zEye = clamp(projB / max(depth - projA, 1e-6), 0.0, 1e7);
    if (mode == 1) {
        float nearBand = smoothstep(focus * 0.98, focus * 1.05, zEye) * 0.55;
        float farBand = smoothstep(farZ * 0.98, farZ * 1.05, zEye) * 0.45;
        return saturate(nearBand + farBand);
    }
    return smoothstep(focus, max(farZ, focus + 1.0), zEye);
}

float Nearest_Depth(Sampler2D source, float2 uv)
{
    float4 depth = source.GatherRed(uv);
    return max(max(depth.x, depth.y), max(depth.z, depth.w));
}

// Sample-zero MSAA can leave coverage in a neighboring pixel.
float Focus_Depth(Sampler2D source, float2 uv, float2 texel, bool sampleZero)
{
    if (sampleZero) {
        float2 offset = 0.5 * texel;
        return max(Nearest_Depth(source, uv - offset), Nearest_Depth(source, uv + offset));
    }
    return source.SampleLevel(uv, 0.0).r;
}

static const float kBrushSoftness = 0.15;

float Brush_Scale(float coc, float radius)
{
    return max(0.5, radius * (0.25 + 0.75 * coc * coc));
}

float4 Reconstruct_Paint(Sampler2D source, float2 uv, float2 texel, float coc, float radius)
{
    float4 center = source.SampleLevel(uv, 0.0);
    float2 extent = texel * (1.25 * Brush_Scale(coc, radius));
    float2 opposite = float2(extent.x, -extent.y);
    float4 upper_left = source.SampleLevel(uv - extent, 0.0);
    float4 lower_right = source.SampleLevel(uv + extent, 0.0);
    float4 lower_left = source.SampleLevel(uv - opposite, 0.0);
    float4 upper_right = source.SampleLevel(uv + opposite, 0.0);
    float4 average = 0.25 * (upper_left + lower_right + lower_left + upper_right);

    // Sharpen only low-contrast strokes with similar coverage.
    float3 minimum = min(min(upper_left.rgb, lower_right.rgb), min(lower_left.rgb, upper_right.rgb));
    float3 maximum = max(max(upper_left.rgb, lower_right.rgb), max(lower_left.rgb, upper_right.rgb));
    float3 detail = (center.rgb * average.a - average.rgb * center.a) / max(0.001, max(center.a, average.a));
    float3 range = max(maximum, center.rgb) - min(minimum, center.rgb);
    float strength = 1.2 * (1.0 - kBrushSoftness) * (1.0 - smoothstep(0.02, 0.10, max(max(range.x, range.y), range.z)));
    // Limit sharpening on both sides of a local extremum.
    float3 limit = 0.5 * max(0.0, min(center.rgb - minimum, maximum - center.rgb));
    float3 paint = center.rgb + clamp(detail * strength, -limit, limit);

    float support = max(center.a, (center.a + average.a) * 0.5);
    float blend = lerp(coc, support * support, 0.6);
    return float4(paint / max(center.a, 0.001), min(blend, center.a));
}
