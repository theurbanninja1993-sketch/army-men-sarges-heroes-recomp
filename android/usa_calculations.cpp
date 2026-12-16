#include "usa_geometry.h"
#include <cmath>

namespace army {
namespace {
using dream::Memory;
using dream::sh4::Ctx;
using U = std::uint32_t;
constexpr U mask = 0xffffffu;
std::uint8_t* span(Memory& m, U address, U size) {
    if (!Memory::is_ram(address) || (address & mask) > 0x1000000u - size) return nullptr;
    return m.fast_ram + (address & mask);
}
bool overlaps(const std::uint8_t* a, U n, const std::uint8_t* b, U size) {
    return a < b + size && b < a + n;
}
void store(std::uint8_t* dst, U x) { std::memcpy(dst, &x, 4); }

// Accumulate in guest order with a separate product and sum. The final
// multiply leaves its two operands and the prior sum in scratch registers.
template<unsigned N>
void row(Ctx& c, const std::uint8_t* a, const std::uint8_t* b, std::uint8_t* out) {
    float result[N]{};
    for (U k = 0; k < N; ++k) {
        const float x = load<float>(a + k * 4);
        for (U j = 0; j < N; ++j) {
            const float y = load<float>(b + k * 16 + j * 4);
            if (k == N - 1 && j == N - 1) {
                c.fr[0] = result[j];
                c.fr[1] = y;
            }
            result[j] = x * y + result[j];
        }
    }
    c.fr[2] = result[N - 1];
    std::memcpy(out, result, sizeof(result));
}
}  // namespace

// After 32 ROTCL/DIV1 pairs the final quotient bit is still in T.
// An even quotient leaves a negative, unrestored partial remainder.
static void quotient_bits(Ctx& c, U divisor, U& partial) {
    const U a = c.r[1], q = a / divisor;
    partial = a - q * divisor - ((q & 1) ? 0 : divisor);
    c.r[1] = q >> 1;
    c.sr = (c.sr & ~(dream::sh4::SR_Q | dream::sh4::SR_M)) |
           ((q & 1) ? 0u : dream::sh4::SR_Q);
    c.t = q & 1;
}

// Only take the library shortcut after a zero-extended, nonnegative
// setup. Signed operands and unusual initial flags use the guest code.
bool divide_steps(Ctx& c, unsigned partial) {
    const U b = c.r[0];
    if (!b || ((c.r[1] | b) >> 31) || c.r[partial] || c.t ||
        (c.sr & (dream::sh4::SR_Q | dream::sh4::SR_M))) return false;
    quotient_bits(c, b, c.r[partial]);
    return true;
}

// 0x01066e also includes the initial register setup.
bool positive_division(Ctx& c) {
    auto& r = c.r;
    const U a = r[1], b = r[2];
    if (!b || ((a | b) >> 31)) return false;
    quotient_bits(c, b, r[0]);
    r[3] = r[4] = 0;
    return true;
}

// 0x022688. Finish one row of the temporary 4x4 product. Keep the
// outer loop's poll and its copy from the stack to the final destination.
bool matrix_row(Ctx& c, Memory& m) {
    auto& r = c.r;
    if (!m.fast_ram || !m.fast_stores || r[0] != 4 || r[12] ||
        dream::sh4::f2u(c.fr[3]) || c.cycles + 321 >= c.next_event) return false;
    auto* stack = span(m, r[15], 88);
    if (!stack || load<U>(stack + 8) || load<U>(stack + 12) != r[15] + 24) return false;
    const U off = load<U>(stack);
    if (off > 48 || off % 16) return false;
    const auto* a = span(m, r[4] + off, 16);
    const auto* b = span(m, r[5], 64);
    if (!a || !b || overlaps(a, 16, stack, 88) || overlaps(b, 64, stack, 88)) return false;
    const U dst = r[15] + 24 + off;
    store(stack + 16, dst);
    store(stack + 20, dst);
    row<4>(c, a, b, stack + 24 + off);
    r[1] = 16;
    r[2] = r[15] + 20;
    r[3] = r[5] + 60;
    r[14] = r[4] + off;
    r[7] = r[14] + 12;
    r[8] = r[11] = 4;
    r[9] = 16;
    r[10] = 64;
    r[13] = dst + 12;
    c.t = 0;
    c.cycles += 341;
    return true;
}

// 0x01f27a. One row of a 3x3 product plus the matching component of
// the translation vector. The guest writes directly into the destination.
bool affine_row(Ctx& c, Memory& m) {
    auto& r = c.r;
    if (!m.fast_ram || !m.fast_stores || r[0] != 3 || r[12] ||
        dream::sh4::f2u(c.fr[3]) || c.cycles + 280 >= c.next_event) return false;
    auto* stack = span(m, r[15], 44);
    const auto* a = span(m, r[4], 64);
    const auto* b = span(m, r[5], 64);
    auto* out = span(m, r[6], 64);
    if (!stack || !a || !b || !out || overlaps(a,64,stack,44) || overlaps(b,64,stack,44) ||
        overlaps(out,64,stack,44) || overlaps(out,64,a,64) || overlaps(out,64,b,64))
        return false;
    const U col = load<U>(stack), off = load<U>(stack + 4);
    if (col > 8 || col % 4 || off != 4 * col || load<U>(stack + 28) ||
        load<U>(stack + 16) != r[6] + 12 || load<U>(stack + 20) != r[6] + 48 ||
        load<U>(stack + 24) != r[5] + 48 || load<U>(stack + 36) != r[4] + 48) return false;
    float translation = load<float>(b + 48 + col);
    for (U j = 0; j < 3; ++j)
        translation = load<float>(a + 48 + 4*j) * load<float>(b + 16*j + col) + translation;
    std::memcpy(out + 48 + col, &translation, 4);
    row<3>(c, a + off, b, out + off);
    store(out + off + 12, 0);
    store(stack + 8, 3);
    store(stack + 32, r[6] + 48 + col);
    store(stack + 40, r[6] + off);
    r[1] = 12;
    r[2] = r[15] + 40;
    r[3] = r[11] = 3;
    r[14] = r[4] + off;
    r[7] = r[14] + 8;
    r[8] = r[10] = 48;
    r[9] = 12;
    r[13] = r[6] + off + 8;
    c.t = 0;
    c.cycles += 306;
    return true;
}

// 0x020566. Preserve the short-vector branch, including unordered compares.
// Leave both optional lighting calls and the loop's interrupt poll in place.
int normalize(Ctx& c, Memory& m) {
    if (!m.fast_ram || !m.fast_stores) return 0;
    auto& r = c.r;
    auto& f = c.fr;
    const auto* slot = span(m, r[15] + 12, 4);
    if (!slot) return 0;
    const U addr = load<U>(slot);
    auto* p = span(m, addr, 12);
    const auto* mode = span(m, r[9] + 0x8c146048u, 1);
    if (!p || !mode) return 0;
    r[1] = addr;
    r[3] = addr + 4;
    r[4] = addr + 8;
    r[0] = 0x0c020618u;
    f[2] = load<float>(p);
    const float y = load<float>(p + 4), z = load<float>(p + 8);
    f[1] = z * z;
    f[3] = std::fabs(std::sqrt((f[2]*f[2] + y*y) + f[1]));
    f[0] = load<float>(m.fast_ram + (r[0] & mask));
    c.t = f[3] > f[0];
    if (!c.t) { c.cycles += 21; return 1; }
    f[1] = 1.f / f[3];
    f[2] *= f[1];
    f[0] = z * f[1];
    const float unit[3] = {f[2], y * f[1], f[0]};
    std::memcpy(p, unit, 12);
    r[0] = *mode;
    c.t = !r[0];
    c.cycles += 36 + c.t;
    return c.t ? 2 : 3;
}

// 0x062114 builds two axis-aligned rectangles on the stack. Store only
// X and Z, preserving the unused Y words and the original comparison order
// (including equal values, signed zero and unordered operands).
bool bounds_setup(Ctx& c, Memory& m) {
    auto& r = c.r;
    if (!m.fast_ram || !m.fast_stores ||
        (c.fpscr & (dream::sh4::FPSCR_PR | dream::sh4::FPSCR_SZ))) return false;
    auto* stack = span(m, r[15] - 100, 100);
    if (!stack) return false;
    const std::uint8_t* point[4];
    for (U i = 0; i < 4; ++i) {
        point[i] = span(m, r[4+i], 12);
        if (!point[i] || overlaps(point[i], 12, stack, 100)) return false;
    }
    store(stack + 96, r[14]);
    for (int i : {2, 0}) {
        auto* p = stack + i * 24;
        for (U axis : {0u, 8u}) {
            const float a = load<float>(point[i] + axis);
            const float b = load<float>(point[i+1] + axis);
            const bool ordered = b > a;
            const float low = ordered ? a : b, high = ordered ? b : a;
            const U lo = dream::sh4::f2u(low), hi = dream::sh4::f2u(high);
            store(p + axis, lo);
            store(p + 12 + axis, hi);
            store(p + 24 + axis, axis ? lo : hi);
            store(p + 36 + axis, axis ? hi : lo);
            if (i == 0) {
                c.fr[axis ? 6 : 2] = low;
                c.fr[axis ? 8 : 4] = high;
                c.fr[0] = high;
                c.fr[1] = a;
                c.t = ordered;
            }
        }
    }
    r[15] -= 100;
    r[0] = 4; r[1] = 3;
    r[4] = r[15] + 56; r[5] = r[15] + 48;
    r[6] = r[7] = r[14] = 0;
    c.cycles += 79;
    return true;
}
}  // namespace army
