// See fog.h.
#include "dream/render/fog.h"

#include <algorithm>
#include <cmath>
#include <bit>

namespace dream::render {

namespace {

constexpr std::size_t kFogColRam = 0x0B0 / 4;
constexpr std::size_t kFogColVert = 0x0B4 / 4;
constexpr std::size_t kFogDensity = 0x0B8 / 4;
constexpr std::size_t kFogClampMax = 0x0BC / 4;
constexpr std::size_t kFogClampMin = 0x0C0 / 4;
constexpr std::size_t kFogTable = 0x200 / 4;

// A PVR colour register is 0x00RRGGBB; the renderer wants RGBA8888 with the alpha opaque.
std::uint32_t colour_of(std::uint32_t reg) {
    const std::uint32_t r = (reg >> 16) & 0xFFu, g = (reg >> 8) & 0xFFu, b = reg & 0xFFu;
    return r | (g << 8) | (b << 16) | (0xFFu << 24);
}

}  // namespace

void describe_fog(const std::uint32_t* pvr_regs, FogSettings& out) {
    out = FogSettings{};
    if (!pvr_regs)
        return;

    // FOG_DENSITY: mantissa in the high byte over a *signed* exponent in the low one. Reading the
    // exponent as unsigned turns a fog that thins with distance into one that does not move.
    const std::uint32_t density = pvr_regs[kFogDensity];
    const auto exponent = static_cast<std::int8_t>(density & 0xFFu);
    const auto mantissa = static_cast<std::uint8_t>((density >> 8) & 0xFFu);
    out.density =
        static_cast<float>(mantissa) / 128.0f * std::pow(2.0f, static_cast<float>(exponent));

    out.table_colour = colour_of(pvr_regs[kFogColRam]);
    out.vertex_colour = colour_of(pvr_regs[kFogColVert]);
    out.clamp_min = pvr_regs[kFogClampMin];
    out.clamp_max = pvr_regs[kFogClampMax];
    out.clamping = out.clamp_min != 0 || out.clamp_max != 0xFFFFFFFFu;

    // The table is 128 words, each holding one entry's blend factor and the delta to the next.
    for (std::size_t i = 0; i < 128; ++i) {
        const std::uint32_t w = pvr_regs[kFogTable + i];
        out.factor[i] = static_cast<std::uint8_t>((w >> 8) & 0xFFu);
        out.delta[i] = static_cast<std::uint8_t>(w & 0xFFu);
    }
}

namespace {
// After clamping to [1,256), the three exponent bits and top four mantissa
// bits select an entry. The remaining mantissa bits are the interpolation fraction.
std::uint32_t fog_depth_bits(float density, float inv_w) {
    const float z = density * inv_w;
    return std::bit_cast<std::uint32_t>(z >= 1.0f ? std::min(z, 255.9999f) : 1.0f);
}
}  // namespace

float fog_table_index(float density, float inv_w) {
    return static_cast<float>((fog_depth_bits(density, inv_w) - 0x3f800000u) >> 19);
}

float fog_table_value(const FogSettings& fog, float inv_w) {
    const auto bits = fog_depth_bits(fog.density, inv_w);
    const auto idx = (bits - 0x3f800000u) >> 19;
    const float frac = static_cast<float>(bits & 0x7ffffu) * 0x1p-19f;
    // Flycast's texture: row 0 the low byte (`delta` here), row 1 the high byte (`factor`); the
    // lookup's v = 0.75 - frac / 2 runs from row 1 at frac 0 to row 0 at frac 1.
    const float hi = static_cast<float>(fog.factor[static_cast<std::size_t>(idx)]);
    const float lo = static_cast<float>(fog.delta[static_cast<std::size_t>(idx)]);
    return (hi + (lo - hi) * frac) / 255.0f;
}

}  // namespace dream::render
