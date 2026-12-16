#pragma once

#include "dream/runtime/memory.h"
#include "dream/runtime/sh4/ops.h"
#include <algorithm>

namespace army {
void batch_wait(dream::sh4::Ctx&, dream::Memory&, std::uint32_t);
// Fold only taken iterations before the next interrupt. The generated loop
// still performs the last add, sets T, and handles wraparound and IRQs.
inline void movie_spin(dream::sh4::Ctx& c) {
    if (c.r[1] <= c.r[0] || c.cycles >= c.next_event) return;
    const auto n = std::min<std::uint64_t>((c.r[1] - c.r[0] - 1) / 2,
                                           (c.next_event - c.cycles - 1) / 4);
    c.r[0] += static_cast<std::uint32_t>(2 * n);
    c.cycles += 4 * n;
}

// A register spill is contiguous in guest RAM when the compiler pushes
// registers in descending order and optionally saves PR last. Check the
// whole range before accessing it. Retain individual accesses (including
// SP at each access) for devices, watched writes and mirror crossings.
template<unsigned First, unsigned Count, bool Link, bool Save>
inline void stack_run(dream::sh4::Ctx& c, dream::Memory& m) {
    static_assert(Count > 0 && First + Count <= 15);
    constexpr unsigned bytes = 4 * (Count + Link);
    auto& sp = c.r[15];
    const auto address = Save ? sp - bytes : sp;
    const auto off = address & 0xffffffu;
    if (m.fast_ram && (!Save || m.fast_stores) && dream::Memory::is_ram(address) &&
        off <= 0x1000000u - bytes) {
        auto* p = m.fast_ram + off;
        if constexpr (Save) {
            if constexpr (Link) std::memcpy(p, &c.pr, 4);
            std::memcpy(p + 4 * Link, c.r + First, 4 * Count);
            sp = address;
        } else {
            if constexpr (Link) std::memcpy(&c.pr, p, 4);
            std::memcpy(c.r + First, p + 4 * Link, 4 * Count);
            sp += bytes;
        }
    } else if constexpr (Save) {
        for (unsigned i = First + Count; i > First; --i) {
            sp -= 4;
            m.write32(sp, c.r[i - 1]);
        }
        if constexpr (Link) { sp -= 4; m.write32(sp, c.pr); }
    } else {
        if constexpr (Link) { c.pr = m.read32(sp); sp += 4; }
        for (unsigned i = First; i < First + Count; ++i) {
            c.r[i] = m.read32(sp);
            sp += 4;
        }
    }
}

// 0 = guest fallback, 1 = committed strips, 2 = prepared material change.
int submit_group(dream::sh4::Ctx&, dream::Memory&);
void copy_run(dream::sh4::Ctx&, dream::Memory&, int stride, unsigned src, unsigned dst, unsigned cost);
void fill_run(dream::sh4::Ctx&, dream::Memory&);
// Repeated paired stores in the movie coefficient clear. A nonzero pair
// still uses the original instructions, as do watched or wrapping stores.
template<unsigned Address, unsigned First, unsigned Count>
inline bool clear_pairs(dream::sh4::Ctx& c, dream::Memory& m) {
    constexpr unsigned bytes = Count * 8;
    const auto a = c.r[Address] - bytes;
    if (!m.fast_ram || !m.fast_stores || !dream::Memory::is_ram(a) ||
        (a & 0xffffffu) > 0x1000000u - bytes ||
        dream::sh4::fmov_pair_store(c, First)) return false;
    std::memset(m.fast_ram + (a & 0xffffffu), 0, bytes);
    c.r[Address] = a;
    return true;
}

bool matrix_load(dream::sh4::Ctx&, dream::Memory&);
bool matrix_save(dream::sh4::Ctx&, dream::Memory&);
bool movie_queue(dream::sh4::Ctx&, dream::Memory&);
bool bounds_setup(dream::sh4::Ctx&, dream::Memory&);
bool movie_copy(dream::sh4::Ctx&, dream::Memory&);
bool movie_vertical(dream::sh4::Ctx&, dream::Memory&);
bool movie_horizontal(dream::sh4::Ctx&, dream::Memory&);
bool movie_diagonal(dream::sh4::Ctx&, dream::Memory&);
bool movie_matrix(dream::sh4::Ctx&, dream::Memory&);
bool movie_columns(dream::sh4::Ctx&, dream::Memory&);
bool movie_output(dream::sh4::Ctx&, dream::Memory&);
bool movie_average(dream::sh4::Ctx&, dream::Memory&);
bool movie_residual(dream::sh4::Ctx&, dream::Memory&);
bool movie_add(dream::sh4::Ctx&, dream::Memory&);
bool movie_unpack(dream::sh4::Ctx&, dream::Memory&);
bool divide_steps(dream::sh4::Ctx& c, unsigned partial);
bool positive_division(dream::sh4::Ctx& c);
bool affine_row(dream::sh4::Ctx& c, dream::Memory& m);
bool matrix_row(dream::sh4::Ctx& c, dream::Memory& m);
int normalize(dream::sh4::Ctx& c, dream::Memory& m);
bool project(dream::sh4::Ctx& c, dream::Memory& m);
bool project_run(dream::sh4::Ctx& c, dream::Memory& m);
int visibility(dream::sh4::Ctx& c, dream::Memory& m);
bool submit_strip(dream::sh4::Ctx& c, dream::Memory& m);
bool accumulate_normal(dream::sh4::Ctx& c, dream::Memory& m);

enum Corner { First, Second, Continue, Last };

template<class T>
inline T load(const std::uint8_t* p) {
    T value;
    std::memcpy(&value, p, sizeof(value));
    return value;
}

// USA single-precision submission loop. Resolve whole records in main RAM,
// then commit the eight SQ words together. No register or queue changes until
// every read has been checked. MMIO, page crossings and watched stores take
// the original path. Each PREF still runs separately and may change memory.
template<Corner corner>
inline bool vertex(dream::sh4::Ctx& c, dream::Memory& m) {
    using U = std::uint32_t;
    using H = std::uint16_t;
    auto& r = c.r;
    const U dest = r[12] + (corner == Second ? 32u : 0u);
    if (!m.fast_sq || !m.fast_ram || (dest & 0xfc00001fu) != 0xe0000000u)
        return false;
    const auto span = [&](U a, U bytes) -> const std::uint8_t* {
        const U off = a & 0xffffffu;
        if (!dream::Memory::is_ram(a) || off > 0x1000000u - bytes) return nullptr;
        return m.fast_ram + off;
    };
    constexpr U globals = 0x8c146230u;
    const U table = (corner == First || corner == Last) ? globals : r[9];
    const auto* bases = span(table + 12, 20);
    if (!bases) return false;
    U index_list, faces;
    if constexpr (corner == Continue) {
        index_list = r[4];
        faces = r[10];
    } else {
        const auto* indices = span(r[14] + 4, 4);
        const auto* records = span(r[8] + 36, 4);
        if (!indices || !records) return false;
        index_list = load<U>(indices);
        faces = load<U>(records);
    }
    const U offset = corner == First ? 2 * r[13] : corner == Second ? r[5] :
                     corner == Continue ? r[3] - 2 : 2 * r[13] - 2;
    const auto* index = span(index_list + offset, 2);
    if (!index) return false;
    const U face_offset = 26 * load<H>(index);
    const U record = faces + face_offset + (corner == First ? 2 : corner == Second ? 10 : 18);
    const auto* fields = span(record, 8);
    if (!fields) return false;
    const U i = load<H>(fields);
    const U points = corner == Continue ? r[11] : load<U>(bases);
    const U xyz = points + 28 * i + 16;
    const U uv = load<U>(bases + 8) + 8 * load<H>(fields + 4);
    const U color_offset = 4 * load<H>(fields + 6);
    const U color = load<U>(bases + 12) + color_offset;
    const auto* pos = span(xyz, 12);
    const auto* tex = span(uv, 8);
    const auto* base = span(color, 4);
    const auto* extra = span(load<U>(bases + 16) + 4 * i, 4);
    if (!pos || !tex || !base || !extra) return false;

    constexpr U command = corner == Last ? 0xf0000000u : 0xe0000000u;
    const U packet[8] = {command, load<U>(pos), load<U>(pos + 4), load<U>(pos + 8),
                         load<U>(tex), load<U>(tex + 4), load<U>(base), load<U>(extra)};
    std::memcpy(m.fast_sq + ((dest >> 2) & 8), packet, sizeof(packet));
    // Keep the guest register state visible at PREF, including scratch registers.
    c.t = false;
    c.macl = face_offset;
    std::memcpy(&c.fr[0], packet + 1, 4);
    r[12] = dest;
    if constexpr (corner == First || corner == Second) {
        r[0] = command;
        r[1] = uv;
        r[3] = xyz + (corner == First ? 4 : 8);
        r[4] = xyz;
        r[5] = corner == First ? 2 * r[13] : uv + 4;
        r[6] = corner == First ? xyz + 8 : packet[7];
        r[7] = color_offset;
        if constexpr (corner == First) {
            r[9] = globals;
            r[10] = color;
        }
    } else if constexpr (corner == Continue) {
        r[0] = command;
        r[1] = xyz + 8;
        r[3] = color;
        r[4] = 8 * load<H>(fields + 4);
        r[5] = uv;
        r[6] = xyz;
        r[7] = 4 * i;
        r[10] = record;
    } else {
        r[0] = xyz + 4;
        r[3] = xyz + 8;
        r[4] = uv + 4;
        r[5] = points;
        r[6] = color;
        r[7] = xyz;
        r[9] = uv;
        r[10] = record;
        r[11] = command;
    }
    return true;
}
// Process complete taken iterations only. The last iteration and the one
// reaching the next IRQ still execute in the original loop. Keep source,
// destination and loop metadata disjoint even across physical RAM aliases.
enum ColorMode { Tint, Solid, Clear };
template<ColorMode mode>
inline void colors(dream::sh4::Ctx& c, dream::Memory& m) {
    using U = std::uint32_t;
    auto& r = c.r;
    constexpr U cost = mode == Tint ? 45 : mode == Solid ? 14 : 12;
    constexpr unsigned index = mode == Tint ? 3 : mode == Solid ? 14 : 8;
    const U limit = mode == Clear ? r[3] : r[4];
    constexpr U mask = 0x00ffffffu;
    const auto fits = [](U a, U size) {
        return dream::Memory::is_ram(a) && (a & mask) <= 0x1000000u - size;
    };
    if (!m.fast_stores || !m.fast_ram || !fits(limit, 2) || c.next_event <= c.cycles ||
        r[index] >= 65535) return;
    const U count = load<std::uint16_t>(m.fast_ram + (limit & mask));
    if (count <= r[index] + 1) return;
    const U n = static_cast<U>(std::min<std::uint64_t>(count - r[index] - 1,
                                                       (c.next_event - c.cycles - 1) / cost));
    if (!n) return;
    const U bytes = 4 * n;
    U dst;
    if constexpr (mode == Clear) {
        if (!fits(r[7] + 28, 4)) return;
        dst = load<U>(m.fast_ram + ((r[7] + 28) & mask)) + r[0];
    } else {
        dst = mode == Tint ? r[5] : r[7];
    }
    if (!fits(dst, bytes)) return;
    const U off = dst & mask;
    const auto overlaps = [&](U a, U size) {
        return (a & mask) < off + bytes && off < (a & mask) + size;
    };
    if (overlaps(limit, 2)) return;
    auto* out = m.fast_ram + off;
    if constexpr (mode == Tint) {
        if (!fits(r[1], bytes) || overlaps(r[1], bytes)) return;
        const auto* in = m.fast_ram + (r[1] & mask);
        U j = 0;
#if defined(__aarch64__)
        // Eight interleaved BGRA records at once. FCVTZS saturates at signed
        // limits. For NaN its zero has the same low byte as guest 0x80000000.
        // Narrow by truncation, since the original stores just that byte.
        for (; j + 32 <= bytes; j += 32) {
            auto pixels = vld4_u8(in + j);
            for (U k = 0; k < 4; ++k) {
                const auto x = vmovl_u8(pixels.val[k]);
                const auto tint = [&](uint16x4_t values) {
                    const auto f = vcvtq_f32_u32(vmovl_u16(values));
                    return vmovn_s32(vcvtq_s32_f32(vmulq_n_f32(f, c.fr[3 - k])));
                };
                const auto pair = vcombine_s16(tint(vget_low_u16(x)), tint(vget_high_u16(x)));
                pixels.val[k] = vmovn_u16(vreinterpretq_u16_s16(pair));
            }
            vst4_u8(out + j, pixels);
        }
#endif
        for (; j < bytes; j += 4) {
            for (U channel = 0; channel < 4; ++channel) {
                const float v = c.fr[channel] * static_cast<float>(in[j + 3 - channel]);
                out[j + 3 - channel] = static_cast<std::uint8_t>(dream::sh4::ftrc(v));
            }
        }
        c.fr[7] = in[bytes - 2];
        c.fr[6] = in[bytes - 3];
        c.fr[5] = in[bytes - 4];
        c.fr[4] = c.fr[3] * c.fr[5];
        c.fpul = dream::sh4::ftrc(c.fr[4]);
        r[1] += bytes;
        r[5] += bytes;
        r[0] = count;
    } else {
        if (mode == Clear && overlaps(r[7] + 28, 4)) return;
        const U color = mode == Clear ? (r[6] & mask) | (r[4] << 24) :
            (r[6] << 24) | ((r[5] & 255u) << 16) | ((r[3] & 255u) << 8) | (r[1] & 255u);
        for (U j = 0; j < bytes; j += 4)
            std::memcpy(out + j, &color, 4);
        if constexpr (mode == Clear) {
            r[0] += bytes;
            r[1] = count;
        } else {
            r[7] += bytes;
            r[0] = count;
        }
    }
    r[index] += n;
    c.t = 1;
    c.cycles += n * cost;
}
}  // namespace army
