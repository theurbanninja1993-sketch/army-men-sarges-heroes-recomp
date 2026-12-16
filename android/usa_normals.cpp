#include "usa_geometry.h"

namespace army {
// USA 0x0c0203c8, single precision. Each triangle contributes its cross
// product to three running vertex normals. The guest also keeps intermediate
// values in the stack frame and registers across the next IRQ poll.
bool accumulate_normal(dream::sh4::Ctx& c, dream::Memory& m) {
    using U = std::uint32_t;
    constexpr U globals = 0x8c146230u, mask = 0xffffffu;
    auto& r = c.r;
    if (!m.fast_ram || !m.fast_stores || r[4] > 65535 || r[11] > 65535)
        return false;
    const auto span = [&](U a, U size) -> std::uint8_t* {
        if (!dream::Memory::is_ram(a) || (a & mask) > 0x1000000u - size) return nullptr;
        return m.fast_ram + (a & mask);
    };
    auto* stack = span(r[15], 40);
    if (!stack) return false;
    const auto* strip = span(load<U>(stack + 20) + 4, 4);
    const auto* model = span(load<U>(stack) + 36, 4);
    if (!strip || !model) return false;
    const auto* face = span(load<U>(strip) + r[14], 2);
    if (!face) return false;
    const U offset = 26 * load<std::uint16_t>(face);
    const auto* third = span(load<U>(model) + 18 + offset, 2);
    if (!third) return false;
    const U idx[3] = {r[4], r[11], load<std::uint16_t>(third)};
    const auto* table = m.fast_ram + (globals & mask) + 12;
    const U points = load<U>(table), normals = load<U>(table + 4);
    // Stack spills precede position reads. Stores to the normals must not
    // change either the reloaded base pointer or the stack counter.
    const auto overlaps = [](const std::uint8_t* p, const std::uint8_t* q, U size) {
        return p < q + size && q < p + 12;
    };
    if (overlaps(stack + 28, table, 8)) return false;
    const std::uint8_t* point[3];
    std::uint8_t* dst[3];
    for (unsigned i = 0; i < 3; ++i) {
        point[i] = span(points + 28 * idx[i] + 4, 12);
        dst[i] = span(normals + 12 * idx[i], 12);
        if (!point[i] || !dst[i] || overlaps(point[i], stack + 28, 12) ||
            overlaps(dst[i], stack + 28, 12) || overlaps(dst[i], table, 8))
            return false;
    }

    auto& f = c.fr;
    const float x = load<float>(point[0]), y = load<float>(point[0]+4), z = load<float>(point[0]+8);
    const float dx = load<float>(point[1]) - x, dy = load<float>(point[1]+4) - y;
    const float dz = load<float>(point[1]+8) - z;
    f[6] = load<float>(point[2]) - x;
    f[5] = load<float>(point[2]+4) - y;
    f[4] = load<float>(point[2]+8) - z;
    f[1] = dz * f[5];
    f[2] = dy * f[6];
    f[9] = dx * f[4];
    f[8] = dy * f[4] - f[1];
    f[7] = dz * f[6] - f[9];
    f[3] = dx * f[5] - f[2];
    const float normal[3] = {f[8], f[7], f[3]};
    // Repeated indices must accumulate in order. Do not prefetch all three sums.
    for (auto* d : dst) {
#if defined(__ANDROID__) && defined(__aarch64__)
        // Each entry is only 12 bytes. Pair X/Y without reading a fourth
        // component across the end of the buffer. FR0 ends on the last Z.
        float32x2_t xy;
        std::memcpy(&xy, d, sizeof(xy));
        xy = vadd_f32(xy, vld1_f32(normal));
        std::memcpy(d, &xy, sizeof(xy));
        f[0] = load<float>(d + 8) + normal[2];
        std::memcpy(d + 8, &f[0], 4);
#else
        for (unsigned j = 0; j < 3; ++j) {
            f[0] = load<float>(d + 4*j) + normal[j];
            std::memcpy(d + 4*j, &f[0], 4);
        }
#endif
    }
    r[0] = normals + 12 * idx[2] + 8;
    r[1] = load<U>(stack + 28) + 1;
    r[2] = r[15] + 36;
    r[3] = 12 * idx[2];
    r[4] = 12 * idx[1];
    r[5] = points + 28 * idx[2] + 4;
    r[6] = points + 28 * idx[0] + 8;
    r[7] = r[5] + 8;
    r[8] = points + 28 * idx[1] + 12;
    r[9] = 28 * idx[2];
    r[10] = 12 * idx[0];
    r[12] = idx[2];
    r[13] = globals;
    r[14] += 2;
    const U spills[3] = {r[1], r[6], r[6] + 4};
    std::memcpy(stack + 28, spills, sizeof(spills));
    c.macl = offset;
    c.t = 0;
    c.cycles += 157;
    return true;
}
}  // namespace army
