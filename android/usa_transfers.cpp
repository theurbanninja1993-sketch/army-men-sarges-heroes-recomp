#include "usa_geometry.h"

namespace army {
namespace {
using U = std::uint32_t;
using dream::sh4::Ctx;
using dream::Memory;

U prefix(const Ctx& c, U count, U cost) {
    // Leave the final iteration to guest code to set all scratch registers.
    // Stop before the first back edge that must deliver an interrupt.
    if (count < 2 || c.next_event <= c.cycles) return 0;
    return static_cast<U>(std::min<std::uint64_t>(count - 1, (c.next_event - c.cycles - 1) / cost));
}
bool in_ram(U address, U bytes) {
    return Memory::is_ram(address) && (address & 0xffffffu) <= 0x1000000u - bytes;
}
}  // namespace

void copy_run(Ctx& c, Memory& m, int stride, unsigned src, unsigned dst, unsigned cost) {
    if (!m.fast_ram || !m.fast_stores) return;
    auto& r = c.r;
    const U n = prefix(c, r[6], cost);
    if (!n || n > 0x200000) return;
    const U bytes = n * static_cast<U>(stride < 0 ? -stride : stride);
    const U from = r[src] - (stride < 0 ? bytes : 0);
    const U to = r[dst] - (stride < 0 ? bytes : 0);
    if (!in_ram(from, bytes)) return;
    const auto* source = m.fast_ram + (from & 0xffffffu);
    if (in_ram(to, bytes)) {
        auto* output = m.fast_ram + (to & 0xffffffu);
        // Virtual aliases can reverse the overlap direction in physical RAM.
        if (stride > 0 ? output > source && output < source + bytes
                       : source > output && source < output + bytes) return;
        std::memmove(output, source, bytes);
    } else if (dst == 4 && m.fast_sq && Memory::is_sq(to) && !(to & 7u) &&
               bytes <= 64 - (to & 63u)) {
        // Header packets fill the store queues. PREF still flushes each one.
        std::memcpy(reinterpret_cast<std::uint8_t*>(m.fast_sq) + (to & 63), source, bytes);
    } else return;
    const U delta = stride < 0 ? 0u - bytes : bytes;
    r[src] += delta;
    r[dst] += delta;
    r[6] -= n;
    c.cycles += n * cost;
}

void fill_run(Ctx& c, Memory& m) {
    auto& r = c.r;
    if (!m.fast_ram || !m.fast_stores || r[7] >= r[6]) return;
    const U n = prefix(c, r[6] - r[7], 5);
    if (!n || n > 0x1000000u || !in_ram(r[0], n)) return;
    std::memset(m.fast_ram + (r[0] & 0xffffff), static_cast<int>(r[5] & 255), n);
    r[0] += n;
    r[7] += n;
    c.cycles += n * 5;
}

// Paired odd FMOV fields address the back bank. Pre-decrement stores
// visit the registers in reverse order, leaving the same layout in RAM.
bool matrix_load(Ctx& c, Memory& m) {
    if (!m.fast_ram || !in_ram(c.r[4], 64)) return false;
    std::memcpy(c.xf, m.fast_ram + (c.r[4] & 0xffffffu), 64);
    c.r[4] += 64;
    return true;
}

bool matrix_save(Ctx& c, Memory& m) {
    if (!m.fast_ram || !m.fast_stores || !in_ram(c.r[4] - 64, 64)) return false;
    c.r[4] -= 64;
    std::memcpy(m.fast_ram + (c.r[4] & 0xffffffu), c.xf, 64);
    return true;
}

// Transfer just one aligned queue. Keep the translated PREF and its
// side effects between the two halves of each decoded 8x8 block.
bool movie_queue(Ctx& c, Memory& m) {
    if (!m.fast_ram || !m.fast_sq || !in_ram(c.r[5], 32) ||
        (c.r[4] & 0xfc00001fu) != 0xe0000000u) return false;
    std::memcpy(c.fr, m.fast_ram + (c.r[5] & 0xffffffu), 32);
    std::memcpy(m.fast_sq + ((c.r[4] >> 2) & 8), c.fr, 32);
    c.r[5] += 32;
    c.r[4] += 24;
    return true;
}
}  // namespace army
