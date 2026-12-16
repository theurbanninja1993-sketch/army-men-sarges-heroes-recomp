#include "usa_geometry.h"

namespace army {
namespace {
using dream::Memory;
using namespace dream::sh4;
using U = std::uint32_t;
using Byte = std::uint8_t;
using Half = std::int16_t;

Byte* ram(Memory& m, U a, U size) {
    const U offset = a & 0xffffffu;
    if (!Memory::is_ram(a) || offset > 0x1000000u - size) return nullptr;
    return m.fast_ram + offset;
}

bool overlap(const Byte* a, U n, const Byte* b, U size) {
    return a < b + size && b < a + n;
}

// A taken back edge checks for interrupts. There is no final poll.
bool ready(const Ctx& c, const Memory& m, U last_poll) {
    return m.fast_ram && m.fast_stores && c.cycles < c.next_event &&
           last_poll < c.next_event - c.cycles;
}

// Run whole rows up to the next scheduler boundary. If an event is due
// mid-block, leave the polling row to the generated loop. It re-enters
// the helper with the remaining count after the poll. Returning false
// after a prefix is safe because the CPU now points at the same label.
template<U cost>
U rows_to_run(const Ctx& c, const Memory& m, U remaining, U limit = 8) {
    if (!remaining || remaining > limit || !ready(c, m, 0)) return 0;
    const auto budget = c.next_event - c.cycles - 1;
    if (budget >= (remaining - 1) * cost) return remaining;
    return static_cast<U>(budget) / cost;
}

template<U cost>
bool finish_rows(Ctx& c, U& remaining, U done) {
    remaining -= done;
    c.cycles += done * cost;
    c.t = remaining == 0;
    return c.t;
}

bool paired(const Ctx& c) {
    return (c.fpscr & (FPSCR_PR | FPSCR_SZ)) == FPSCR_SZ;
}

// Lookup indices are signed 16-bit residuals plus at most one unsigned
// byte. Check the entire possible range, including negative indices.
const Byte* lookup(Memory& m, U base, const Byte* out, U size) {
    const auto* table = ram(m, base - 32768, 65536 + 255);
    if (!table || overlap(out, size, table, 65536 + 255)) return nullptr;
    return table + 32768;
}

U sx(Byte b) { return static_cast<std::int8_t>(b); }

template<bool residual>
bool blend(Ctx& c, Memory& m) {
    constexpr U cost = residual ? 98 : 74;
    auto& r = c.r;
    const U rows = rows_to_run<cost>(c, m, r[12]);
    if (!rows || r[3] != r[5]) return false;
    const U size = 8 * rows;
    auto* a = ram(m, r[5], size);
    const auto* b = ram(m, r[6], size);
    if (!a || !b || overlap(a, size, b, size)) return false;
    if constexpr (residual) {
        const auto* diff = ram(m, r[7], 2 * size);
        const auto* table = lookup(m, r[0], a, size);
        if (!diff || !table || overlap(a, size, diff, 2 * size)) return false;
        for (U i = 0; i < size; ++i)
            a[i] = table[((a[i] + b[i] + 1) >> 1) + load<Half>(diff + i * 2)];
        r[1] = sx(a[size - 2]); r[9] = sx(a[size - 1]);
        r[2] = load<Half>(diff + 2 * size - 4); r[10] = load<Half>(diff + 2 * size - 2);
        r[7] += 2 * size;
    } else {
        for (U i = 0; i < size; ++i) a[i] = (a[i] + b[i] + 1) >> 1;
        r[1] = a[size - 2]; r[9] = a[size - 1];
        r[2] = b[size - 2]; r[10] = b[size - 1];
    }
    r[3] += size; r[5] += size; r[6] += size;
    return finish_rows<cost>(c, r[12], rows);
}

// XMTRX stays fixed across a whole block. Expand it once and use
// the same double products, sum order and final rounding as SH-4 FTRV.
struct MovieMatrix {
#if defined(__ANDROID__) && defined(__aarch64__)
    float64x2_t coeff[8];
    explicit MovieMatrix(const Ctx& c) {
        for (U i = 0; i < 8; ++i) coeff[i] = vcvt_f64_f32(vld1_f32(c.xf + 2*i));
    }
    void apply(Ctx& c, U n) const {
        auto* v = c.fr + n;
        const auto xy = vcvt_f64_f32(vld1_f32(v));
        const auto zw = vcvt_f64_f32(vld1_f32(v + 2));
        for (U i = 0; i < 2; ++i) {
            auto pair = vmulq_laneq_f64(coeff[i], xy, 0);
            pair = vaddq_f64(pair, vmulq_laneq_f64(coeff[i+2], xy, 1));
            pair = vaddq_f64(pair, vmulq_laneq_f64(coeff[i+4], zw, 0));
            pair = vaddq_f64(pair, vmulq_laneq_f64(coeff[i+6], zw, 1));
            vst1_f32(v + 2*i, vcvt_f32_f64(pair));
        }
    }
#else
    explicit MovieMatrix(const Ctx&) {}
    void apply(Ctx& c, U n) const { ftrv(c, n); }
#endif
};

void convert_row(Ctx& c, U (&values)[8]) {
#if defined(__ANDROID__) && defined(__aarch64__)
    for (U j : {0u, 4u}) {
        auto v = vaddq_f32(vld1q_f32(c.fr + j), vdupq_n_f32(c.fr[12]));
        vst1q_f32(c.fr + j, v);
        // FCVTZS saturates at the signed limits but returns zero for NaN.
        auto ints = vreinterpretq_u32_s32(vcvtq_s32_f32(v));
        vst1q_u32(values + j, vbslq_u32(vceqq_f32(v, v), ints, vdupq_n_u32(0x80000000u)));
    }
#else
    for (U j = 0; j < 8; ++j) {
        c.fr[j] += c.fr[12];
        values[j] = ftrc(c.fr[j]);
    }
#endif
}

// Both passes use the same paired loads and butterfly. The first pass
// writes four columns of floats and prefetches after the stores. The
// second prefetches before the stores and writes eight halfword columns.
template<bool final>
bool columns(Ctx& c, Memory& m) {
    constexpr U limit = final ? 8 : 4, cost = final ? 62 : 28;
    auto& r = c.r;
    const U count = rows_to_run<cost>(c, m, r[2], limit);
    if (!paired(c) || !count) return false;
    for (U i = 0; i < 7; ++i)
        if (r[8 + i] != 16 * (i + 1)) return false;
    auto* dst = ram(m, r[0], 128);
    const auto* even = ram(m, r[3], count * 16);
    const auto* odd = ram(m, r[1], count * 16);
    auto* state = final ? ram(m, r[7], 52) : nullptr;
    if (!dst || !even || !odd || (final && (!state || overlap(dst, 128, state, 52))))
        return false;
    // The guest stores the difference half in reverse row order.
    constexpr U offset[] = {0, 32, 64, 96, 112, 80, 48, 16};
    auto& f = c.fr;
    const MovieMatrix matrix(c);
    for (U i = 0; i < count; ++i) {
        matrix.apply(c, 8);
        std::memcpy(f + 2, even + i * 16, 8);
        std::memcpy(f, even + i * 16 + 8, 8);
        for (U j = 0; j < 4; ++j) {
            f[4+j] = f[j] - f[8+j];
            f[j] += f[8+j];
        }
        if constexpr (final) {
            std::memcpy(f + 12, state, 8);
            std::memcpy(f + 8, odd + i * 16, 16);
            const U cursor = r[3] + (i + 1) * 16;
            std::memcpy(state + 48, &cursor, 4);
            const U bias = load<U>(state + 24);
            U values[8];
            convert_row(c, values);
            c.fpul = values[7];
            r[4] = values[6] - bias;
            r[5] = values[7] - bias;
            for (U j = 0; j < 8; ++j) {
                const auto sample = static_cast<std::uint16_t>(values[j] - bias);
                std::memcpy(dst + offset[j] + i * 2, &sample, 2);
            }
        } else {
            for (U j = 0; j < 8; ++j)
                std::memcpy(dst + offset[j] + i * 4, f + j, 4);
            std::memcpy(f + 8, odd + i * 16, 16);
        }
    }
    r[0] += count * (final ? 2 : 4); r[1] += count * 16; r[3] += count * 16;
    return finish_rows<cost>(c, r[2], count);
}
}  // namespace

bool movie_columns(Ctx& c, Memory& m) { return columns<false>(c, m); }
bool movie_output(Ctx& c, Memory& m) { return columns<true>(c, m); }
bool movie_average(Ctx& c, Memory& m) { return blend<false>(c, m); }
bool movie_residual(Ctx& c, Memory& m) { return blend<true>(c, m); }

// Motion compensation for 8x8 movie blocks. The guest reads one sample
// into the next row on the two vertical paths, including after row eight.
// Preserve those reads, the scratch registers and the last possible poll.
bool movie_copy(Ctx& c, Memory& m) {
    auto& r = c.r;
    const U stride = r[6];
    if (stride < 8 || stride > 4096 || !ready(c, m, 0)) return false;
    const U size = stride * 7 + 8;
    auto* dst = ram(m, r[4], 64);
    const auto* src = ram(m, r[5], size);
    if (!dst || !src || overlap(dst, 64, src, size)) return false;
    for (U i = 0; i < 8; ++i) std::memcpy(dst + 8*i, src + stride*i, 8);
    r[0] = load<U>(dst + 36);
    r[2] = load<U>(dst + 40);
    r[7] = load<U>(dst + 48);
    r[1] = load<U>(dst + 52);
    r[3] = load<U>(dst + 56);
    r[5] = load<U>(dst + 60);
    r[6] -= 4;
    c.cycles += 41;
    return true;
}

bool movie_horizontal(Ctx& c, Memory& m) {
    auto& r = c.r;
    const U stride = r[14] + 8;
    const U rows = rows_to_run<54>(c, m, r[1]);
    if (!rows || stride < 9 || stride > 4096) return false;
    for (U i = 1; i < 8; ++i) if (r[6 + i] != i) return false;
    const U size = stride * (rows - 1) + 9;
    auto* dst = ram(m, r[0] + 8, 8 * rows);
    const auto* src = ram(m, r[6], size);
    if (!dst || !src || overlap(dst, 8 * rows, src, size)) return false;
    for (U i = 0; i < rows; ++i) {
        const auto* row = src + stride*i;
        // In this translation the shift leaves the low bit in T for
        // the next ADDC. Only the first pair starts with a set carry.
        U carry = 1;
        for (U j = 0; j < 8; ++j) {
            const U sum = row[j] + row[j+1] + carry;
            dst[8*i+j] = static_cast<Byte>(sum >> 1);
            carry = sum & 1;
        }
        if (i + 1 == rows) r[2] = row[8];
    }
    r[3] = dst[8 * rows - 3]; r[4] = dst[8 * rows - 2]; r[5] = dst[8 * rows - 1];
    r[6] += rows * stride;
    r[0] += 8 * rows;
    return finish_rows<54>(c, r[1], rows);
}

template<bool diagonal>
static bool movie_interpolate(Ctx& c, Memory& m) {
    constexpr U cost = diagonal ? 90 : 69, last = diagonal ? 8 : 7;
    auto& r = c.r;
    const U stride = r[14] + last;
    const U rows = rows_to_run<cost>(c, m, r[1]);
    if (!rows || stride <= last || stride > 4096) return false;
    const U size = stride * rows + 1;
    auto* dst = ram(m, r[13], 8 * rows);
    const auto* a = ram(m, r[6] - 1, size);
    const auto* b = ram(m, r[7] - 1, size);
    if (!dst || !a || !b || overlap(dst, 8 * rows, a, size) || overlap(dst, 8 * rows, b, size) ||
        a[0] != (r[2] & 255) || b[0] != (r[3] & 255)) return false;
    for (U i = 0; i < rows; ++i, a += stride, b += stride) {
        U carry = 1;
        for (U j = 0; j < 8; ++j) {
            if constexpr (diagonal)
                dst[8*i+j] = (a[j] + b[j] + a[j+1] + b[j+1] + 2) >> 2;
            else {
                const U sum = a[j] + b[j] + carry;
                dst[8*i+j] = static_cast<Byte>(sum >> 1);
                carry = sum & 1;
            }
        }
    }
    r[0] = dst[8 * rows - 1];
    r[2] = sx(*a); r[3] = sx(*b);
    a -= stride; b -= stride;
    if constexpr (diagonal) {
        r[4] = a[7] + b[7]; r[5] = b[7];
        r[11] = a[8] + b[8]; r[12] = b[8];
    } else {
        r[4] = a[7]; r[5] = sx(b[7]);
    }
    r[6] += rows * stride; r[7] += rows * stride; r[13] += 8 * rows;
    return finish_rows<cost>(c, r[1], rows);
}

bool movie_vertical(Ctx& c, Memory& m) { return movie_interpolate<false>(c, m); }
bool movie_diagonal(Ctx& c, Memory& m) { return movie_interpolate<true>(c, m); }

bool movie_matrix(Ctx& c, Memory& m) {
    const auto& r = c.r;
    if (!paired(c) || !m.fast_ram || !m.fast_stores || r[2] != r[1] + 16 ||
        r[3] != r[1] + 32 || r[4] != r[1] + 48) return false;
    auto* p = ram(m, r[1], 128);
    if (!p) return false;
    const MovieMatrix matrix(c);
    for (U i = 0; i < 8; ++i, p += 16) {
        const U n = 4 * (i & 3);
        std::memcpy(c.fr + n, p, 16);
        matrix.apply(c, n);
        // The two pre-decrement pair stores swap the halves.
        std::memcpy(p, c.fr + n + 2, 8);
        std::memcpy(p + 8, c.fr + n, 8);
    }
    c.cycles += 48;
    return true;
}

bool movie_add(Ctx& c, Memory& m) {
    auto& r = c.r;
    if (!ready(c, m, 5 + 7 * 58)) return false;
    auto* out = ram(m, r[5], 65);
    const auto* diff = ram(m, r[6], 130);
    if (!out || !diff || overlap(out, 64, diff, 130)) return false;
    const auto* table = lookup(m, r[0], out, 64);
    if (!table) return false;
    for (U i = 0; i < 64; ++i)
        out[i] = table[out[i] + load<Half>(diff + 2 * i)];
    // The software pipeline reads one pair beyond the last pixel.
    r[1] = out[64]; r[2] = load<Half>(diff + 128);
    r[10] = load<Half>(diff + 126); r[11] = sx(out[63]);
    r[3] = r[5] + 64; r[5] += 65; r[6] += 130;
    r[13] = 0;
    c.t = true;
    c.cycles += 5 + 8 * 58;
    return true;
}

bool movie_unpack(Ctx& c, Memory& m) {
    auto& r = c.r;
    const U rows = rows_to_run<38>(c, m, r[3]);
    if (!rows || r[13] < 8 || r[13] > 4096) return false;
    const U size = (rows - 1) * r[13] + 8;
    auto* dst = ram(m, r[12], size);
    const auto* src = ram(m, r[4], rows * 16);
    if (!dst || !src || overlap(dst, size, src, rows * 16)) return false;
    const auto* table = lookup(m, r[0], dst, size);
    if (!table) return false;
    // Both paths cost 38 cycles. Aligned MOVCA writes are fully
    // overwritten before the next poll and cannot alias the input.
    for (U i = 0; i < rows; ++i)
        for (U j = 0; j < 8; ++j)
            dst[i * r[13] + j] = table[load<Half>(src + i * 16 + j * 2)];
    r[1] = sx(dst[size - 2]); r[2] = sx(dst[size - 1]);
    r[4] += rows * 16; r[12] += rows * r[13];
    return finish_rows<38>(c, r[3], rows);
}
}  // namespace army
