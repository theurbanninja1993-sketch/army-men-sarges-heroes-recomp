#include "usa_geometry.h"
#ifndef ARMY_SUBMISSION_STANDALONE
#include "dream/runtime/system.h"
#endif

namespace army {
namespace {
using U = std::uint32_t;
using H = std::uint16_t;
using dream::Memory;
using dream::sh4::Ctx;
constexpr U mask = 0xffffffu;
constexpr U globals = 0x8c146230u;

// Resolve whole records only. The slow path handles page crossings, devices
// and watches. Strip input must also be independent of its queued output.
struct Ram {
    std::uint8_t* base;
    U begin = 0, end = 0;

    // The projection buffer often starts near the top of RAM. Only actual
    // indices need to fit, including the extra lookahead after a strip.
    // Stop before a pending stack store even through another RAM alias.
    U position_count(U address) const {
        const U off = address & mask;
        if (!Memory::is_ram(address) || (off >= begin && off < end)) return 0;
        const U limit = end && off < begin ? begin : mask + 1;
        return (limit - off) / 28;
    }

    const std::uint8_t* span(U addr, U size) const {
        const U off = addr & mask;
        if (!Memory::is_ram(addr) || off > 0x1000000u - size ||
            (off < end && begin < off + size)) return nullptr;
        return base + off;
    }
};

// XF and FPSCR cannot change until the next guest poll. Widen the matrix
// once per run, preserving FTRV's double intermediates and operation order.
struct ProjectionMatrix {
#if defined(__ANDROID__) && defined(__aarch64__)
    float64x2_t pairs[8];

    explicit ProjectionMatrix(const Ctx& c) {
        for (unsigned i = 0; i < 8; ++i)
            pairs[i] = vcvt_f64_f32(vld1_f32(c.xf + 2 * i));
    }
    void transform(Ctx& c, const std::uint8_t* in) const {
        const double x = load<float>(in), y = load<float>(in + 4), z = load<float>(in + 8);
        for (unsigned i = 0; i < 2; ++i) {
            auto v = vmulq_n_f64(pairs[i], x);
            v = vaddq_f64(v, vmulq_n_f64(pairs[2 + i], y));
            v = vaddq_f64(v, vmulq_n_f64(pairs[4 + i], z));
            v = vaddq_f64(v, vmulq_n_f64(pairs[6 + i], 1.0));
            vst1_f32(c.fr + 2 * i, vcvt_f32_f64(v));
        }
    }
#else
    explicit ProjectionMatrix(const Ctx&) {}
    void transform(Ctx& c, const std::uint8_t* in) const {
        std::memcpy(c.fr, in, 12);
        c.fr[3] = 1.f;
        dream::sh4::ftrv(c, 0);
    }
#endif
};
}  // namespace

[[gnu::always_inline]] static inline void project_one(Ctx& c, const Ram& ram, const std::uint8_t* in,
                               std::uint8_t* out, const ProjectionMatrix& matrix) {
    auto& r = c.r;
    auto& f = c.fr;
    const U dst = r[10];
    const auto constant = [&](U address) { return load<float>(ram.base + (address & mask)); };
    matrix.transform(c, in);
    std::memcpy(out + 4, f, 12);
    c.pr = 0x0c0207f8u;
    c.pc = 0x0c0207f4u;
    f[4] = f[2];
    f[0] = constant(0x8c145840u);
    c.t = f[0] > f[4];
    if (c.t) {
        r[0] = 0x4000;
        r[1] = dst + 12;
        r[4] = dst + 4;
        r[5] = r[9] + 16;
        c.cycles += 26;
    } else {
        f[4] *= constant(0x8c1458f4u);
        f[3] = 1.f / f[4];
        const float x = -constant(0x8c1458c8u) * load<float>(out + 4) * f[3] + constant(0x8c145810u);
        std::memcpy(out + 16, &x, 4);
        f[1] = load<float>(out + 8);
        f[0] = constant(0x8c145808u);
        f[2] = -constant(0x8c1458dcu) * f[1] * f[3] + f[0];
        std::memcpy(out + 20, &f[2], 4);
        f[0] = constant(0x0c0208d8u);
        f[3] *= f[0];
        std::memcpy(out + 24, &f[3], 4);
        r[0] = 1;
        r[1] = dst + 24;
        r[3] = dst + 8;
        r[4] = dst + 20;
        r[5] = dst + 16;
        c.cycles += 66;
    }
    const H flag = static_cast<H>(r[0]);
    std::memcpy(out, &flag, 2);
}

// The call at 0207f4 polls interrupts on entry, six cycles after the
// beginning of the block. The normal back-edge poll remains in guest code.
bool project(Ctx& c, Memory& m) {
    if (!m.fast_stores || !m.fast_ram || c.cycles + 6 >= c.next_event ||
        (c.fpscr & (dream::sh4::FPSCR_SZ | dream::sh4::FPSCR_PR))) return false;
    const Ram ram{m.fast_ram};
    const auto* in = ram.span(c.r[9] + 4, 12);
    if (!in || !ram.span(c.r[10], 28)) return false;
    project_one(c, ram, in, ram.base + (c.r[10] & mask), ProjectionMatrix(c));
    return true;
}

// Process adjacent vertices while both buffers stay in their starting
// mirrors. Leave the last loop test in the translated code. Reread the
// count after each write because the model and output may alias.
bool project_run(Ctx& c, Memory& m) {
    auto& r = c.r;
    if (!m.fast_stores || !m.fast_ram || c.cycles + 6 >= c.next_event ||
        (c.fpscr & (dream::sh4::FPSCR_SZ | dream::sh4::FPSCR_PR))) return false;
    const Ram ram{m.fast_ram};
    const auto* count = ram.span(r[8] + 42, 2);
    const auto* in = ram.span(r[9] + 4, 12);
    if (!in || !ram.span(r[10], 28)) return false;
    auto* out = ram.base + (r[10] & mask);
    const ProjectionMatrix matrix(c);
    for (;;) {
        project_one(c, ram, in, out, matrix);
        // A taken back edge charges 10 cycles. The next call polls six
        // cycles later. The call overwrites both the count in R0 and T.
        if (!count || c.cycles + 16 >= c.next_event ||
            static_cast<std::int32_t>(r[11] + 1) >= load<H>(count) ||
            ((r[9] + 4) & mask) > mask + 1 - 28 || (r[10] & mask) > mask + 1 - 56)
            return true;
        c.cycles += 10;
        ++r[11];
        r[9] += 16;
        r[10] += 28;
        in += 16;
        out += 28;
    }
}

// Resolve the face once and stop at the first clipped corner. Return 0
// to use the original instructions, 1 for visible or 2 for clipping.
int visibility(Ctx& c, Memory& m) {
    if (!m.fast_ram) return 0;
    auto& r = c.r;
    const Ram ram{m.fast_ram};
    const auto* list = ram.span(r[14] + 4, 4);
    const auto* model = ram.span(r[8] + 36, 4);
    if (!list || !model) return 0;
    const auto* index = ram.span(load<U>(list) + 2 * r[13], 2);
    if (!index) return 0;
    const U offset = 26 * load<H>(index);
    const U face = load<U>(model) + offset;
    const auto* fields = ram.span(face, 26);
    if (!fields) return 0;
    const U points = load<U>(ram.base + (globals & mask) + 12);
    U delta = 0, i = 0;
    for (; i < 3; ++i) {
        delta = 28 * load<H>(fields + 2 + 8 * i);
        const auto* flag = ram.span(points + delta, 2);
        if (!flag) return 0;
        if (!(load<H>(flag) & 1)) break;
    }
    c.macl = offset;
    r[0] = i == 3;
    r[1] = face;
    r[3] = delta;
    r[4] = points;
    c.t = i != 3;
    c.cycles += i == 3 ? 54 : 27 + 14 * i;
    return i == 3 ? 1 : 2;
}

// The 020a4a loop builds two opening vertices, then emits a third vertex
// for each face until the next one is clipped or the strip ends. For RAM
// destinations the PREFs have no device callbacks. Stage a short strip,
// commit it only on success and retain the final contents of both queues.
bool submit_strip(Ctx& c, Memory& m) {
    constexpr U capacity = 34;
    auto& r = c.r;
    const U dest = r[12], start = dest & mask;
    if (!m.fast_sq || !m.fast_ram || !m.fast_stores ||
        (dest & 0xfc00001fu) != 0xe0000000u || r[13] >= 65535 ||
        start > 0x1000000u - capacity * 32) return false;
    const Ram ram{m.fast_ram, start, m.queues_to_ram ? start + capacity * 32 : 0u};
    const auto* strip = ram.span(r[14], 8);
    const auto* model = ram.span(r[8] + 36, 4);
    const auto* table = ram.span(globals + 12, 20);
    if (!strip || !model || !table) return false;
    const U count = load<H>(strip);
    U cursor = r[13];
    if (cursor >= count) return false;
    const U list = load<U>(strip + 4);
    const U faces = load<U>(model);
    const U points = load<U>(table), tex = load<U>(table + 8);
    const U colors = load<U>(table + 12), extra = load<U>(table + 16);
    U packets[capacity * 8];
    U xyz, uv, color, face_offset, next_offset;
    auto cycles = c.cycles + 138;
    U n = 2;
    // All face, UV and color indices are unsigned 16-bit values. Validate
    // these arrays once and check the shorter position buffer per index.
    const U positions = ram.position_count(points);
    const bool whole = !m.queues_to_ram && positions && ram.span(list, (count + 1) * 2) &&
        ram.span(faces, 65536 * 26) &&
        ram.span(tex, 65536 * 8) && ram.span(colors, 65536 * 4) && ram.span(extra, 65536 * 4);
    const auto assemble = [&]<bool checked>() {
        const auto input = [&](U address, U size) -> const std::uint8_t* {
            if constexpr (checked) return ram.span(address, size);
            return ram.base + (address & mask);
        };
        const auto lookup = [&](U at, U& offset) -> const std::uint8_t* {
            const auto* index = input(list + 2 * at, 2);
            if (!index) return nullptr;
            offset = 26 * load<H>(index);
            return input(faces + offset, 26);
        };
        const auto emit = [&](const std::uint8_t* fields, U slot) {
            const U i = load<H>(fields);
            if constexpr (!checked)
                if (i >= positions) return false;
            xyz = points + 28 * i + 16;
            uv = tex + 8 * load<H>(fields + 4);
            color = colors + 4 * load<H>(fields + 6);
            const auto* position = input(xyz, 12);
            const auto* texture = input(uv, 8);
            const auto* base = input(color, 4);
            const auto* offset = input(extra + 4 * i, 4);
            if (!position || !texture || !base || !offset) return false;
            auto* packet = packets + 8 * slot;
            packet[0] = 0xe0000000u;
            std::memcpy(packet + 1, position, 12);
            std::memcpy(packet + 4, texture, 8);
            packet[6] = load<U>(base);
            packet[7] = load<U>(offset);
            return true;
        };
        auto* face = lookup(cursor, face_offset);
        if (!face || !emit(face + 2, 0) || !emit(face + 10, 1)) return false;
        for (;;) {
            if (n == capacity || !emit(face + 18, n++)) return false;
            // The guest reads one index past the last face before testing count.
            const auto* next = lookup(++cursor, next_offset);
            if (!next) return false;
            const U vertex = load<H>(next + 18);
            // Lookahead only reads a flag. The sentinel may be in a
            // different RAM mirror even when all emitted positions fit.
            const auto addr = points + 28 * vertex;
            const auto* flag = !checked && vertex < positions ?
                ram.base + (addr & mask) : ram.span(addr, 2);
            if (!flag) return false;
            if (!(load<H>(flag) & 1)) { cycles += 27 + 71; break; }
            if (cursor >= count) { cycles += 31 + 71; break; }
            cycles += 30 + 68;
            if (cycles >= c.next_event) return false;
            face = next;
            face_offset = next_offset;
        }
        return true;
    };
    if (!(whole ? assemble.operator()<false>() : assemble.operator()<true>())) return false;
    packets[(n - 1) * 8] = 0xf0000000u;
    if (m.queues_to_ram) {
        std::memcpy(ram.base + start, packets, 32 * n);
    } else {
#ifdef ARMY_SUBMISSION_STANDALONE
        return false;
#else
        // The last packet is flushed before the closing 71-cycle charge.
        auto* sys = dynamic_cast<dream::System*>(dream::sh4::hooks());
        if (!sys || &sys->ctx != &c || &sys->memory != &m ||
            !sys->try_ta_vertices(dest, packets, n, cycles - 71)) return false;
#endif
    }
    for (U i = n - 2; i < n; ++i)
        std::memcpy(m.fast_sq + (((dest >> 5) + i) & 1u) * 8, packets + 8 * i, 32);
    c.cycles = cycles;
    c.t = 0;
    c.macl = face_offset;
    std::memcpy(&c.fr[0], packets + 8 * (n - 1) + 1, 4);
    r[0] = xyz + 4;
    r[1] = faces + next_offset;
    r[3] = xyz + 8;
    r[4] = uv + 4;
    r[5] = points;
    r[6] = color;
    r[7] = xyz;
    r[9] = uv;
    r[10] = faces + face_offset + 18;
    r[11] = 0xf0000000u;
    r[12] += 32 * n;
    r[13] = cursor;
    return true;
}

// At the outer strip loop, combine consecutive fully visible strips sharing
// the active polygon header. Stop before the first material change, clipping
// call, memory alias or interrupt. Each strip retains its own end marker.
int submit_group(Ctx& c, Memory& m) {
#ifdef ARMY_SUBMISSION_STANDALONE
    (void)c; (void)m;
    return 0;
#else
    auto& r = c.r;
    if (!m.fast_ram || !m.fast_stores || !m.fast_sq || m.queues_to_ram ||
        (r[12] & 0xff80001fu) != 0xe0000000u || c.cycles + 249 >= c.next_event)
        return 0;
    const auto* stack = Ram{m.fast_ram}.span(r[15], 20);
    if (!stack || load<U>(stack + 12)) return 0;
    // Only the loop index on the stack is written between strips. Reject
    // inputs that could see one of these stores before the batch commits.
    const U index_off = (r[15] & mask) + 8;
    const Ram ram{m.fast_ram, index_off, index_off + 4};
    const auto* model = ram.span(r[8], 40);
    const auto* table = ram.span(globals + 12, 20);
    if (!model || !table) return 0;
    const U first = load<U>(stack + 8), total = load<H>(model + 12);
    const U material = load<U>(stack + 16);
    const U face_base = load<U>(model + 36);
    const U points = load<U>(table), tex = load<U>(table + 8);
    const U colors = load<U>(table + 12), extra = load<U>(table + 16);
    const auto* faces = ram.span(face_base, 26 * 65536);
    const U positions = ram.position_count(points);
    const auto* pos = ram.base + (points & mask);
    const auto* uv = ram.span(tex, 8 * 65536);
    const auto* rgba = ram.span(colors, 4 * 65536);
    const auto* add = ram.span(extra, 4 * 65536);
    const auto* materials = ram.span(load<U>(model + 32), 4 * 256);
    if (first >= total || !faces || !positions || !uv || !rgba || !add || !materials) return 0;

    constexpr U capacity = 64;
    U packets[capacity * 8];
    U n = 0, strips = 0, last_count = 0, last_face = 0, next_face = 0;
    auto cycles = c.cycles;
    while (first + strips < total && n + 3 <= capacity) {
        const auto* strip = ram.span(r[14] + strips * 8, 8);
        if (!strip) break;
        const U count = load<H>(strip);
        if (!count || count + 2 > capacity - n) break;
        const auto* indices = ram.span(load<U>(strip + 4), (count + 1) * 2);
        if (!indices) break;
        const auto face_at = [&](U i) { return 26u * load<H>(indices + 2 * i); };
        const auto initial_face = face_at(0);
        const auto* face = faces + initial_face;
        const U active = load<U>(materials + 4 * face[0]);
        if (active != material) {
            if (strips) break;
            // We already resolved this material. Finish 0208fc..020924
            // once, leaving the real header copy and its PREFs to guest code.
            r[0] = 16;
            r[1] = 1;
            r[3] = active;
            r[4] = face_base;
            c.macl = initial_face;
            c.t = 0;
            c.cycles += 21;
            std::memcpy(m.fast_ram + index_off + 8, &active, 4);
            std::memcpy(m.fast_ram + index_off + 4, &r[1], 4);
            return 2;
        }
        // Includes setup, visibility and two opening packets. Taken inner
        // back edges cost 98 cycles. The last lookahead precedes the count
        // test, even for a one-face strip.
        const auto end = cycles + 222 + 98 * count;
        if (end - 71 >= c.next_event) break;
        const auto emit = [&](const std::uint8_t* corner, U slot) {
            const U v = load<H>(corner);
            if (v >= positions || !(load<H>(pos + v * 28) & 1)) return false;
            U* out = packets + 8 * slot;
            out[0] = 0xe0000000u;
            std::memcpy(out + 1, pos + v * 28 + 16, 12);
            std::memcpy(out + 4, uv + load<H>(corner + 4) * 8, 8);
            out[6] = load<U>(rgba + load<H>(corner + 6) * 4);
            out[7] = load<U>(add + v * 4);
            return true;
        };
        if (!emit(face + 2, n) || !emit(face + 10, n + 1)) break;
        U i = 0;
        while (i < count && emit(faces + face_at(i) + 18, n + 2 + i)) ++i;
        if (i != count) break;
        const U lookahead = face_at(count);
        const U next = load<H>(faces + lookahead + 18);
        const auto* flag = next < positions ? pos + next * 28 :
            ram.span(points + next * 28, 2);
        if (!flag) break;
        // Commit the register offsets only after every check on this strip.
        last_face = face_at(count - 1);
        next_face = lookahead;
        cycles = end + ((load<H>(flag) & 1) ? 4 : 0);
        n += count + 2;
        packets[8 * (n - 1)] = 0xf0000000u;
        last_count = count;
        ++strips;
        // Count check, index updates and the outer loop back edge.
        cycles += 22;
    }
    if (!strips) return 0;
    cycles -= 22;  // leave the final loop bookkeeping to the translated code
    auto* sys = dynamic_cast<dream::System*>(dream::sh4::hooks());
    if (!sys || &sys->ctx != &c || &sys->memory != &m ||
        !sys->try_ta_vertices(r[12], packets, n, cycles - 71)) return 0;
    for (U i = n - 2; i < n; ++i)
        std::memcpy(m.fast_sq + (((r[12] >> 5) + i) & 1) * 8, packets + i * 8, 32);
    const auto* corner = faces + last_face + 18;
    const U index = first + strips - 1;
    std::memcpy(m.fast_ram + index_off, &index, 4);
    c.cycles = cycles;
    c.t = 0;
    c.macl = last_face;
    std::memcpy(&c.fr[0], packets + 8 * (n - 1) + 1, 4);
    r[7] = points + 28 * load<H>(corner) + 16;
    r[0] = r[7] + 4;
    r[1] = face_base + next_face;
    r[3] = r[7] + 8;
    r[9] = tex + 8 * load<H>(corner + 4);
    r[4] = r[9] + 4;
    r[5] = points;
    r[6] = colors + 4 * load<H>(corner + 6);
    r[10] = face_base + last_face + 18;
    r[11] = 0xf0000000u;
    r[12] += n * 32;
    r[13] = last_count;
    r[14] += (strips - 1) * 8;
    return 1;
#endif
}
}  // namespace army
