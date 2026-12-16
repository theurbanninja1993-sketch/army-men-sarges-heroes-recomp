// ARM7DI glue around the VisualBoyAdvance/Flycast decode table (arm7_ops.inc). Structure and
// register model follow Flycast's core/hw/arm7/arm7.cpp and arm_mem.cpp (GPL-2.0, ADR 1).
#include "dream/runtime/aica/arm7.h"

#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dream::aica {

namespace {
using u32 = std::uint32_t;
using s32 = std::int32_t;
using u16 = std::uint16_t;
using s16 = std::int16_t;
using u8 = std::uint8_t;
using s8 = std::int8_t;
using u64 = std::uint64_t;
using s64 = std::int64_t;

// Population counts for LDM/STM register lists.
struct BitsSet {
    u8 t[256];
    constexpr BitsSet() : t{} {
        for (unsigned i = 0; i < 256; ++i) {
            unsigned n = 0;
            for (unsigned j = 0; j < 8; ++j)
                if (i & (1u << j))
                    ++n;
            t[i] = static_cast<u8>(n);
        }
    }
};
constexpr BitsSet kBitsSet{};
}  // namespace

Arm7::Arm7(ArmBus& bus) noexcept : bus_(bus) {}

template <typename T>
T Arm7::read(std::uint8_t* aram, std::uint32_t addr) {
    addr &= 0x00FFFFFFu;
    if (addr < 0x800000u) {
        T v;
        std::memcpy(&v, aram + (addr & (kAramMask - (sizeof(T) - 1))), sizeof(T));
        if (sizeof(T) == 4 && (addr & 3u)) {  // unaligned word loads rotate, as on the ARM7
            const unsigned sf = (addr & 3u) * 8;
            const std::uint32_t w = static_cast<std::uint32_t>(v);
            return static_cast<T>((w >> sf) | (w << (32 - sf)));
        }
        return v;
    }
    return static_cast<T>(bus_.arm_reg_read(addr & 0x7FFFu, sizeof(T)));
}

template <typename T>
void Arm7::write(std::uint8_t* aram, std::uint32_t addr, T value) {
    addr &= 0x00FFFFFFu;
    if (addr < 0x800000u) {
        std::memcpy(aram + (addr & (kAramMask - (sizeof(T) - 1))), &value, sizeof(T));
        return;
    }
    bus_.arm_reg_write(addr & 0x7FFFu, static_cast<std::uint32_t>(value), sizeof(T));
}

std::uint32_t Arm7::fetch(std::uint8_t* aram, std::uint32_t addr) {
    std::uint32_t v;
    std::memcpy(&v, aram + (addr & kAramMask & ~3u), 4);
    return v;
}

void Arm7::update_cpsr() {
    std::uint32_t cpsr = r_[RN_CPSR].I & 0x40u;
    cpsr |= (n_flag_ ? 0x80000000u : 0u) | (z_flag_ ? 0x40000000u : 0u) |
            (c_flag_ ? 0x20000000u : 0u) | (v_flag_ ? 0x10000000u : 0u);
    if (!fiq_enable_)
        cpsr |= 0x40u;
    if (!irq_enable_)
        cpsr |= 0x80u;
    cpsr = (cpsr & ~0x1Fu) | (static_cast<std::uint32_t>(mode_) & 0x1Fu);
    r_[RN_CPSR].I = cpsr;
}

std::uint32_t Arm7::cpsr() {
    update_cpsr();
    return r_[RN_CPSR].I;
}

void Arm7::update_flags() {
    const std::uint32_t cpsr = r_[RN_CPSR].I;
    n_flag_ = (cpsr >> 31) & 1u;
    z_flag_ = (cpsr >> 30) & 1u;
    c_flag_ = (cpsr >> 29) & 1u;
    v_flag_ = (cpsr >> 28) & 1u;
    irq_enable_ = !(cpsr & 0x80u);
    fiq_enable_ = !(cpsr & 0x40u);
    update_intc();
}

void Arm7::update_intc() {
    r_[INTR_PEND].I = (e68k_out_ && fiq_enable_) ? 1u : 0u;
}

namespace {
void swap(std::uint32_t& a, std::uint32_t& b) noexcept {
    const std::uint32_t t = b;
    b = a;
    a = t;
}
}  // namespace

void Arm7::switch_mode(int mode, bool save_state) {
    update_cpsr();
    switch (mode_) {
        case 0x10:
        case 0x1F:
            r_[R13_USR].I = r_[13].I;
            r_[R14_USR].I = r_[14].I;
            r_[RN_SPSR].I = r_[RN_CPSR].I;
            break;
        case 0x11:
            swap(r_[R8_FIQ].I, r_[8].I);
            swap(r_[R9_FIQ].I, r_[9].I);
            swap(r_[R10_FIQ].I, r_[10].I);
            swap(r_[R11_FIQ].I, r_[11].I);
            swap(r_[R12_FIQ].I, r_[12].I);
            r_[R13_FIQ].I = r_[13].I;
            r_[R14_FIQ].I = r_[14].I;
            r_[SPSR_FIQ].I = r_[RN_SPSR].I;
            break;
        case 0x12:
            r_[R13_IRQ].I = r_[13].I;
            r_[R14_IRQ].I = r_[14].I;
            r_[SPSR_IRQ].I = r_[RN_SPSR].I;
            break;
        case 0x13:
            r_[R13_SVC].I = r_[13].I;
            r_[R14_SVC].I = r_[14].I;
            r_[SPSR_SVC].I = r_[RN_SPSR].I;
            break;
        case 0x17:
            r_[R13_ABT].I = r_[13].I;
            r_[R14_ABT].I = r_[14].I;
            r_[SPSR_ABT].I = r_[RN_SPSR].I;
            break;
        case 0x1B:
            r_[R13_UND].I = r_[13].I;
            r_[R14_UND].I = r_[14].I;
            r_[SPSR_UND].I = r_[RN_SPSR].I;
            break;
        default:
            break;
    }
    const std::uint32_t cpsr = r_[RN_CPSR].I;
    const std::uint32_t spsr = r_[RN_SPSR].I;
    switch (mode) {
        case 0x10:
        case 0x1F:
            r_[13].I = r_[R13_USR].I;
            r_[14].I = r_[R14_USR].I;
            r_[RN_CPSR].I = spsr;
            break;
        case 0x11:
            swap(r_[8].I, r_[R8_FIQ].I);
            swap(r_[9].I, r_[R9_FIQ].I);
            swap(r_[10].I, r_[R10_FIQ].I);
            swap(r_[11].I, r_[R11_FIQ].I);
            swap(r_[12].I, r_[R12_FIQ].I);
            r_[13].I = r_[R13_FIQ].I;
            r_[14].I = r_[R14_FIQ].I;
            r_[RN_SPSR].I = save_state ? cpsr : r_[SPSR_FIQ].I;
            break;
        case 0x12:
            r_[13].I = r_[R13_IRQ].I;
            r_[14].I = r_[R14_IRQ].I;
            r_[RN_CPSR].I = spsr;
            r_[RN_SPSR].I = save_state ? cpsr : r_[SPSR_IRQ].I;
            break;
        case 0x13:
            r_[13].I = r_[R13_SVC].I;
            r_[14].I = r_[R14_SVC].I;
            r_[RN_CPSR].I = spsr;
            r_[RN_SPSR].I = save_state ? cpsr : r_[SPSR_SVC].I;
            break;
        case 0x17:
            r_[13].I = r_[R13_ABT].I;
            r_[14].I = r_[R14_ABT].I;
            r_[RN_CPSR].I = spsr;
            r_[RN_SPSR].I = save_state ? cpsr : r_[SPSR_ABT].I;
            break;
        case 0x1B:
            r_[13].I = r_[R13_UND].I;
            r_[14].I = r_[R14_UND].I;
            r_[RN_CPSR].I = spsr;
            r_[RN_SPSR].I = save_state ? cpsr : r_[SPSR_UND].I;
            break;
        default:
            // An illegal mode leaves the processor in an unrecoverable state: hold it.
            enabled_ = false;
            break;
    }
    mode_ = mode;
    update_flags();
    update_cpsr();
}

// SWI and undefined-instruction traps happen after the fetch advanced R15_ARM_NEXT to the next
// instruction, which is exactly the return address (LR = pc + 4). Flycast's interpreter adds 4
// again here; its recompiler path, where R15_ARM_NEXT still holds the faulting pc, is the one
// normally exercised, so the table's convention is followed, not the interpreter glue's.
void Arm7::swi() {
    ++swis;
    const std::uint32_t pc = r_[R15_ARM_NEXT].I;
    switch_mode(0x13, true);
    r_[14].I = pc;
    irq_enable_ = false;
    r_[R15_ARM_NEXT].I = 0x08;
}

void Arm7::undefined() {
    ++undefined_ops;
    const std::uint32_t pc = r_[R15_ARM_NEXT].I;
    switch_mode(0x1B, true);
    r_[14].I = pc;
    irq_enable_ = false;
    r_[R15_ARM_NEXT].I = 0x04;
}

// FIQ is taken between instructions: R15_ARM_NEXT is the interrupted instruction, and the ARM
// convention (LR = that address + 4, returned to with `subs pc, lr, #4`) needs the +4 here.
void Arm7::fiq() {
    ++fiqs;
    ++fiqs_by_level[e68k_reg_l_ & 7u];
    const std::uint32_t pc = r_[R15_ARM_NEXT].I + 4;
    switch_mode(0x11, true);
    r_[14].I = pc;
    irq_enable_ = false;
    fiq_enable_ = false;
    update_intc();
    r_[R15_ARM_NEXT].I = 0x1C;
}

void Arm7::reset() {
    aica_interr_ = false;
    aica_reg_l_ = 0;
    e68k_out_ = false;
    e68k_reg_l_ = 0;
    e68k_reg_m_ = 0;
    enabled_ = false;
    std::memset(r_, 0, sizeof r_);
    mode_ = 0x13;
    r_[13].I = 0x03007F00u;
    r_[R13_IRQ].I = 0x03007FA0u;
    r_[R13_SVC].I = 0x03007FE0u;
    irq_enable_ = true;
    fiq_enable_ = false;
    n_flag_ = z_flag_ = c_flag_ = v_flag_ = false;
    update_intc();
    r_[RN_CPSR].I |= 0x40u;
    update_cpsr();
    r_[R15_ARM_NEXT].I = 0;
    r_[15].I = 4;
    ticks_ = 0;
}

void Arm7::set_enabled(bool on) {
    if (!enabled_ && on)
        reset();
    enabled_ = on;
}

void Arm7::interrupt_change(std::uint32_t pending_bits, std::uint32_t level) {
    aica_interr_ = pending_bits != 0;
    if (aica_interr_)
        aica_reg_l_ = level;
    if (!e68k_out_ && aica_interr_) {
        e68k_out_ = true;
        e68k_reg_l_ = aica_reg_l_;
        update_intc();
    }
}

void Arm7::accept_interrupt() {
    e68k_out_ = false;
    if (aica_interr_) {  // the next pending source latches immediately
        e68k_out_ = true;
        e68k_reg_l_ = aica_reg_l_;
    }
    update_intc();
}

namespace {
// DREAM_ARM7_WATCH=pc[,count]: print the registers the first `count` times the core is about to
// execute `pc` (development aid for reading a sound driver's behaviour).
struct Watch {
    std::uint32_t pc = 0xFFFFFFFFu;
    int left = 0;
    Watch() {
        if (const char* v = std::getenv("DREAM_ARM7_WATCH")) {
            pc = static_cast<std::uint32_t>(std::strtoul(v, nullptr, 0));
            const char* comma = std::strchr(v, ',');
            left = comma ? std::atoi(comma + 1) : 8;
        }
    }
};
}  // namespace

void Arm7::run(int cycles) {
    if (!enabled_)
        return;
    // The bus owns the sound RAM backing for this entire execution slice.
    auto* aram = bus_.aram();
    static Watch watch;
    ticks_ -= cycles;
    while (ticks_ < 0 && enabled_) {
        if (r_[INTR_PEND].I)
            fiq();
        if (r_[R15_ARM_NEXT].I == watch.pc && watch.left > 0) {
            --watch.left;
            std::fprintf(stderr, "arm7 @%08x:", watch.pc);
            for (int i = 0; i < 15; ++i) std::fprintf(stderr, " r%d=%08x", i, r_[i].I);
            std::fprintf(stderr, " mode=%02x\n", mode_);
        }
        // Fuse complete taken iterations while the sound RAM and interrupt
        // inputs are stable. Recheck the live instructions on every entry:
        // the SH-4 can replace the driver between slices. Leave partial
        // passes, loop exits, watched instructions and MMIO to the decoder.
        const u32 pc = r_[R15_ARM_NEXT].I;
        const u32 op = fetch(aram, pc);
        if (watch.left <= 0 && ticks_ <= -25 && !(pc & 3u) &&
            (op == 0xe1a00000u || op == 0xe2800001u || op == 0xe2500001u)) {
            const auto word = [&](u32 off) { return fetch(aram, pc + off); };
            const auto budget = static_cast<u32>(-static_cast<s64>(ticks_));
            // A taken branch costs nine cycles. It executes in this slice if
            // even one cycle remains at its start. The next slice inherits
            // the overshoot, exactly as it does after a scalar instruction.
            const u32 through_branch = budget + 8;
            const auto finish = [&](u32 next, u32 ops, int cost) {
                r_[R15_ARM_NEXT].I = next;
                r_[15].I = next + 4;
                instructions += ops;
                ticks_ += cost;
            };
            // A counted delay loop with a balanced push/pop of the counter.
            // Do not collapse self-modifying stack stores, even via a mirror.
            if (op == 0xe1a00000u && through_branch >= 47 && (word(4) >> 16) == 0xe92du) {
                const u32 regs = word(4) & 0xffffu;
                const u32 sp = (r_[13].I - 4) & ~3u;
                const u32 distance = (sp - pc) & kAramMask;
                if (regs < (1u << 13) && std::has_single_bit(regs) &&
                    !(sp & 0x800000u) && distance >= 24 &&
                    word(8) == (0xe8bd0000u | regs) && word(12) == op &&
                    word(20) == 0x5afffff9u) {
                    const auto reg = static_cast<u32>(std::countr_zero(regs));
                    const u32 count = r_[reg].I;
                    if (count <= 0x7fffffffu &&
                        word(16) == (0xe2500001u | reg * 0x11000u)) {
                        // The final pass goes from zero to negative and falls through.
                        if (!count) {
                            r_[reg].I = ~0u;
                            write<u32>(aram, sp, 0);
                            n_flag_ = true;
                            z_flag_ = c_flag_ = v_flag_ = false;
                            finish(pc + 24, 6, 44);
                            continue;
                        }
                        const u32 n = std::min(count, through_branch / 47);
                        r_[reg].I = count - n;
                        write<u32>(aram, sp, count - n + 1);
                        n_flag_ = v_flag_ = false;
                        z_flag_ = count == n;
                        c_flag_ = true;
                        r_[15].I = pc + 4;
                        instructions += 6 * n;
                        ticks_ += static_cast<int>(47 * n);
                        continue;
                    }
                }
            }
            // ADD index,1 / CMP limit / BEQ exit / LDRB / CMP sentinel / BNE.
            // Each successful pass ends with the flags from the byte compare.
            if (op == 0xe2800001u && through_branch >= 43 && (word(4) >> 8) == 0xe35000u &&
                (word(8) >> 24) == 0x0au && (word(12) & 0xfff0ffffu) == 0xe7d01000u &&
                (word(16) >> 8) == 0xe35100u && word(20) == 0x1afffff9u) {
                const auto base = (word(12) >> 16) & 15u;
                const u32 limit = word(4) & 255u, sentinel = word(16) & 255u;
                if (base >= 2 && base < 15) {
                    const u32 i = r_[0].I;
                    const u32 first = i + 1;
                    if (first == limit) {
                        r_[0].I = first;
                        z_flag_ = c_flag_ = true;
                        n_flag_ = v_flag_ = false;
                        const u32 offset = static_cast<u32>(static_cast<s32>(word(8) << 8) >> 6);
                        finish(pc + 16 + offset, 3, 21);
                        continue;
                    }
                    const u32 addr = r_[base].I + first;
                    if (!(addr & 0x800000u)) {
                        // Do not look past the end of this RAM mirror or the
                        // first index where the compare branches before LDRB.
                        const u32 start = addr & kAramMask;
                        const auto cap = std::min({through_branch / 43, limit - first,
                                                   kAramMask + 1 - start});
                        const auto* bytes = aram + start;
                        u32 n = 0;
                        while (n < cap && bytes[n] != sentinel) ++n;
                        const bool found = n < cap;
                        n += found;
                        const u32 value = bytes[n - 1];
                        r_[0].I = i + n;
                        r_[1].I = value;
                        n_flag_ = value < sentinel;
                        c_flag_ = !n_flag_;
                        z_flag_ = found;
                        v_flag_ = false;
                        finish(found ? pc + 24 : pc, 6 * n, static_cast<int>(43 * n) - (found ? 3 : 0));
                        continue;
                    }
                }
            }
            // SUBS count,1 / BMI exit / ROR mask,1 / ANDS / BEQ scan.
            // Unshifted ANDS keeps carry from SUBS. Only batch zero results.
            if (op == 0xe2500001u && (word(4) >> 24) == 0x4au &&
                word(8) == 0xe1a010e1u && (word(12) & 0xffff0fffu) == 0xe0120001u &&
                word(16) == 0x0afffffau && r_[0].I <= 0x7fffffffu) {
                const auto dest = (word(12) >> 12) & 15u;
                if (dest >= 3 && dest < 15) {
                    if (!r_[0].I) {
                        r_[0].I = ~0u;
                        n_flag_ = true;
                        z_flag_ = c_flag_ = v_flag_ = false;
                        const u32 offset = static_cast<u32>(static_cast<s32>(word(4) << 8) >> 6);
                        finish(pc + 12 + offset, 2, 15);
                        continue;
                    }
                    const u32 limit = std::min(r_[0].I, through_branch / 33);
                    u32 mask = r_[1].I, n = 0;
                    if (!r_[2].I) {
                        n = limit;
                        mask = std::rotr(mask, static_cast<int>(n));
                    } else if (std::has_single_bit(mask)) {
                        // Rotate the starting bit to zero. The first tested
                        // position then corresponds to bit 31 of the word.
                        const u32 word_bits = std::rotr(r_[2].I, std::countr_zero(mask));
                        n = std::min(limit, 1u + static_cast<u32>(std::countl_zero(word_bits)));
                        mask = std::rotr(mask, static_cast<int>(n));
                    } else {
                        do {
                            mask = std::rotr(mask, 1);
                            ++n;
                        } while (n < limit && !(mask & r_[2].I));
                    }
                    const auto result = mask & r_[2].I;
                    r_[0].I -= n;
                    r_[1].I = mask;
                    r_[dest].I = result;
                    n_flag_ = (result >> 31) != 0;
                    v_flag_ = false;
                    z_flag_ = result == 0;
                    c_flag_ = true;
                    finish(result ? pc + 20 : pc, 5 * n, static_cast<int>(33 * n) - (result ? 3 : 0));
                    continue;
                }
            }
        }
        r_[15].I = pc + 8;
        ++instructions;
        const auto opcode = op;
        r_[R15_ARM_NEXT].I += 4;
        if (opcode == 0xe1a00000u) {  // MOV r0,r0
            ticks_ += 6;
            continue;
        }
        const auto operation = opcode >> 16;
        const auto registers = opcode & 0xffffu;
        if ((operation == 0xe92du || operation == 0xe8bdu) &&
            registers < (1u << 13) && std::has_single_bit(registers)) {
            const auto reg = std::countr_zero(registers);
            ticks_ += 8;  // fetch and address calculation precede the bus access
            const auto sp = r_[13].I;
            if (operation == 0xe92du) {  // STMDB sp!, {Rn}
                write<u32>(aram, (sp - 4) & ~3u, r_[reg].I);
                r_[13].I = sp - 4;
            } else {                    // LDMIA sp!, {Rn}
                r_[reg].I = read<u32>(aram, sp & ~3u);
                r_[13].I = sp + 4;
            }
            ticks_ += 2;
            continue;
        }
        // Sample boundaries often land inside a scan or delay. Handle the
        // remaining compare/decrement and branch together when the branch
        // starts in this slice. The branch can still finish in the next one.
        // Single-cycle execution deliberately stays on the reference decoder.
        if (cycles > 1 && watch.left <= 0 && !(pc & 3u)) {
            const u32 kind = opcode >> 20;
            const u32 rd = (opcode >> 12) & 15u;
            if ((kind == 0xe25u || kind == 0xe35u) && !(opcode & 0xf00u) &&
                (kind == 0xe25u ? rd < 15 : rd == 0)) {
                const u32 lhs = r_[(opcode >> 16) & 15u].I;
                const u32 rhs = opcode & 255u;
                const u32 result = lhs - rhs;
                if (kind == 0xe25u) r_[rd].I = result;
                n_flag_ = (result >> 31) != 0;
                z_flag_ = result == 0;
                c_flag_ = lhs >= rhs;
                v_flag_ = ((lhs ^ rhs) & (lhs ^ result)) >> 31;
                ticks_ += 6;
                if (ticks_ < 0) {
                    const u32 branch = fetch(aram, pc + 4);
                    const u32 op8 = branch >> 24;
                    if ((op8 & 0xafu) == 0x0au) { // BEQ, BNE, BMI, BPL
                        const bool flag = (op8 & 0x40u) ? n_flag_ : z_flag_;
                        const bool taken = flag != bool(op8 & 0x10u);
                        const u32 offset = static_cast<u32>(static_cast<s32>(branch << 8) >> 6);
                        const u32 target = taken ? pc + 12 + offset : pc + 8;
                        r_[R15_ARM_NEXT].I = target;
                        r_[15].I = target + 4;
                        ++instructions;
                        ticks_ += taken ? 9 : 6;
                    }
                }
                continue;
            }
            // Loads from the driver's register and literal tables. Keep
            // side-effecting device reads and writes to PC on the slow path.
            if (kind == 0xe59u && rd < 15) {
                const u32 src = r_[(opcode >> 16) & 15u].I + (opcode & 4095u);
                if (!(src & 0x800000u)) {
                    r_[rd].I = read<u32>(aram, src);
                    ticks_ += 10;
                    continue;
                }
            }
            if ((opcode & 0xffff0f00u) == 0xe3a00000u && rd < 15) {
                r_[rd].I = opcode & 255u;
                ticks_ += 6;
                continue;
            }
            if ((opcode >> 25) == 0x75u) { // unconditional B/BL
                if (opcode & (1u << 24)) r_[14].I = pc + 4;
                const u32 offset = static_cast<u32>(static_cast<s32>(opcode << 8) >> 6);
                r_[R15_ARM_NEXT].I = pc + 8 + offset;
                r_[15].I = pc + 12 + offset;
                ticks_ += 9;
                continue;
            }
        }
        step(aram, opcode);
    }
}

// The decode table expects the VisualBoyAdvance names; map them onto this object.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wunused-value"
#endif
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4100 4127 4189 4244 4245 4267 4310 4389 4456 4457 4458 4459 4701 4702)
#endif
#define reg r_
#define armNextPC r_[R15_ARM_NEXT].I
#define armMode mode_
#define N_FLAG n_flag_
#define Z_FLAG z_flag_
#define C_FLAG c_flag_
#define V_FLAG v_flag_
#define CPUSwitchMode(m, s) switch_mode((m), (s))
#define CPUSoftwareInterrupt(c) swi()
#define CPUUndefinedException() undefined()
#define CPUUpdateFlags() update_flags()
#define CPUUpdateCPSR() update_cpsr()
#define CPUReadMemoryQuick(a) fetch(aram, a)
#define CPUReadMemory(a) read<u32>(aram, a)
#define CPUReadHalfWord(a) read<u16>(aram, a)
#define CPUReadHalfWordSigned(a) static_cast<s16>(read<u16>(aram, a))
#define CPUReadByte(a) read<u8>(aram, a)
#define CPUWriteMemory(a, v) write<u32>(aram, (a), (v))
#define CPUWriteHalfWord(a, v) write<u16>(aram, (a), static_cast<u16>(v))
#define CPUWriteByte(a, v) write<u8>(aram, (a), static_cast<u8>(v))
#define CPUUpdateTicksAccessSeq32(a) 1
#define CPUUpdateTicksAccess32(a) 1
#define CPUUpdateTicksAccess16(a) 1
#define cpuBitsSet kBitsSet.t
#define verify(x) ((void)0)

#define NO_OPCODE_READ
void Arm7::step(std::uint8_t* aram, std::uint32_t opcode) {
    int& clockTicks = ticks_;
#include "arm7_ops.inc"
}

#undef reg
#undef armNextPC
#undef armMode
#undef N_FLAG
#undef Z_FLAG
#undef C_FLAG
#undef V_FLAG
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

}  // namespace dream::aica
