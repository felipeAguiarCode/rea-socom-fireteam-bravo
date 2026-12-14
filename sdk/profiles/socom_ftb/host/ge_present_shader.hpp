#pragma once

namespace socom {

// Final presentation pass: one fullscreen triangle that samples the resolved
// GE framebuffer target (t0) with the presentation sampler (s0). The viewport
// set by the caller performs aspect-correct letterboxing and scaling.
// PresentTaps 0 samples once (the source is not larger than the viewport);
// otherwise PresentTaps bilinear taps per axis are averaged over the source
// footprint of each destination pixel: an area filter, so a higher internal
// resolution is reduced to the output without skipping pixels.
inline constexpr char kSocomPresentShaderHlsl[] = R"PRESENT_HLSL(
Texture2D<float4> PresentSource : register(t0);
SamplerState PresentSampler : register(s0);

cbuffer PresentConstants : register(b1) {
    float2 PresentSourceTexel;
    float2 PresentFootprint;
    uint2 PresentTaps;
};

struct PresentVertexOutput {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

PresentVertexOutput PresentVS(uint id : SV_VertexID) {
    // Vertex ids 0..2 cover clip space with a single oversized triangle.
    const float2 uv = float2((id << 1) & 2, id & 2);
    PresentVertexOutput output;
    output.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    output.uv = uv;
    return output;
}

float4 PresentPS(PresentVertexOutput input) : SV_TARGET {
    if (PresentTaps.x == 0u) return PresentSource.SampleLevel(PresentSampler, input.uv, 0.0);
    const float2 span = PresentFootprint * PresentSourceTexel;
    const float2 tap_step = span / float2(PresentTaps);
    const float2 first = input.uv - 0.5 * span + 0.5 * tap_step;
    float4 sum = 0.0;
    [loop] for (uint y = 0u; y < PresentTaps.y; ++y) {
        [loop] for (uint x = 0u; x < PresentTaps.x; ++x)
            sum += PresentSource.SampleLevel(PresentSampler, first + tap_step * float2(x, y), 0.0);
    }
    return sum / float(PresentTaps.x * PresentTaps.y);
}
)PRESENT_HLSL";

} // namespace socom
