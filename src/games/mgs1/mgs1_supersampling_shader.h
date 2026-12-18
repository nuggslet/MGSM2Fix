#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

// The collection presents the emulator picture with M2's generic colorTexture
// shaders and a point sampler, so an internal resolution above the screen's
// skips pixels instead of averaging them. Replacements keep the original
// signature and bindings and differ only when the source is minified.
namespace MGS1SupersamplingShader
{
    enum class Variant
    {
        Plain,
        Modulated,
    };

    struct Known
    {
        std::array<uint8_t, 16> Checksum;
        Variant Type;
    };

    // DXBC checksums of the presentation variants embedded in METAL GEAR SOLID.exe.
    inline constexpr std::array<Known, 2> PresentShaders { {
        { { 0x7c, 0xf2, 0x70, 0x0d, 0xbe, 0xd5, 0x37, 0x9d, 0x7d, 0x4c, 0x15, 0xd9, 0x67, 0x51, 0xdc, 0x45 },
            Variant::Plain },
        { { 0xf1, 0xe6, 0x3b, 0x8e, 0xd4, 0xb0, 0xbf, 0x2b, 0xe4, 0x26, 0x3a, 0x0f, 0x3b, 0xaf, 0x19, 0x76 },
            Variant::Modulated },
    } };

    inline std::optional<Variant> Recognise(const void *bytecode, size_t size)
    {
        const auto *bytes = static_cast<const uint8_t *>(bytecode);
        if (!bytes || size < 20 || std::memcmp(bytes, "DXBC", 4)) {
            return std::nullopt;
        }
        for (const auto & known : PresentShaders) {
            if (!std::memcmp(bytes + 4, known.Checksum.data(), known.Checksum.size())) {
                return known.Type;
            }
        }
        return std::nullopt;
    }

    // Averages the covered source area in linear light; magnified or 1:1
    // pixels take the original sample unchanged.
    inline constexpr char PixelSource[] = R"(
Texture2D colorTexture : register(t0);
SamplerState colorSampler : register(s0);

struct Input
{
    float4 Position : SV_Position;
    float4 Color : COLOR0;
    float2 TexCoord : TEXCOORD0;
};

static const float MaxExtent = 8.0;

float3 Decode(float3 color) { return pow(saturate(color), 2.2); }
float3 Encode(float3 color) { return pow(saturate(color), 1.0 / 2.2); }

float4 Filter(float2 uv)
{
    float2 dx = ddx(uv);
    float2 dy = ddy(uv);
    uint width, height;
    colorTexture.GetDimensions(width, height);
    float2 size = float2(width, height);
    float2 extent = (abs(dx) + abs(dy)) * size;
    [branch] if (extent.x <= 1.001 && extent.y <= 1.001) {
        return colorTexture.SampleGrad(colorSampler, uv, dx, dy);
    }
    extent = clamp(extent, 1.0, MaxExtent);
    float2 low = uv * size - extent * 0.5;
    float2 high = low + extent;
    int2 first = max(int2(floor(low)), int2(0, 0));
    int2 last = min(int2(ceil(high)) - 1, int2(width, height) - 1);
    float4 sum = 0;
    float total = 0;
    [loop] for (int y = first.y; y <= last.y; ++y) {
        float wy = min(high.y, y + 1.0) - max(low.y, float(y));
        [loop] for (int x = first.x; x <= last.x; ++x) {
            float weight = (min(high.x, x + 1.0) - max(low.x, float(x))) * wy;
            float4 texel = colorTexture.Load(int3(x, y, 0));
            sum += float4(Decode(texel.rgb), texel.a) * weight;
            total += weight;
        }
    }
    sum /= max(total, 1e-6);
    return float4(Encode(sum.rgb), sum.a);
}

float4 main(Input input) : SV_Target
{
    float4 color = Filter(input.TexCoord);
#if MODULATED
    color *= input.Color;
#endif
    return color;
}
)";
}
