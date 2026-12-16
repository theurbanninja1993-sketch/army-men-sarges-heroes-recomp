// USA-only experiment. Fold complete passes of the translated wait loop only
// after it has settled, with slot 7 bound to the stock two-instruction return.
#include "dream/runtime/sh4/abi.h"
#include <algorithm>

using dream::Memory;
using dream::sh4::Ctx;

extern "C" void real_indirect(Ctx&, Memory&, std::uint32_t)
    asm("__real__ZN5dream3sh413call_indirectERNS0_3CtxERNS_6MemoryEj");
extern "C" void wrapped_indirect(Ctx&, Memory&, std::uint32_t)
    asm("__wrap__ZN5dream3sh413call_indirectERNS0_3CtxERNS_6MemoryEj");

static void batch_wait(Ctx& c, Memory& m) {
    constexpr std::uint32_t slot = 0x8c20e0c8;
    constexpr std::uint32_t counter = 0x8c20cd68;
    constexpr std::uint32_t empty_callback = 0x8c1121a0;
    constexpr std::uint64_t cycles_per_pass = 34;
    const auto sp = c.r[15];
    if (!m.fast_ram || !m.fast_stores || sp < 0x8c00000c || sp > 0x8cfffff4 ||
        (sp & 3) || sp + 8 == counter || sp + 8 == slot || sp + 8 == empty_callback ||
        c.r[3] > 0x100000 || c.next_event <= c.cycles || c.t || c.r[0] != 0 ||
        c.r[1] != sp + 8 || c.r[2] != c.r[14] || c.r[3] <= 1 || c.r[4] != 7 ||
        c.pr != 0x0c10cd1e || c.r[13] != 0x8c114120)
        return;
    const auto passes = std::min<std::uint64_t>(c.r[3] - 1,
                                               (c.next_event - c.cycles - 1) / cycles_per_pass);
    if (!passes || m.read32(slot) != empty_callback || m.read32(empty_callback) != 0x0009000b ||
        m.read32(counter) != c.r[14] || m.read32(sp) != sp + 8 || m.read32(sp + 4) != counter ||
        m.read32(sp + 8) != c.r[3] || m.read32(sp - 4) != c.pr ||
        m.read32(sp - 8) != slot || m.read32(sp - 12) != 7)
        return;
    // Across one complete pass only r3, its stack countdown and cycles change.
    // Leave the pass that reaches an event or exhausts the timeout to guest code.
    c.r[3] -= static_cast<std::uint32_t>(passes);
    m.write32(sp + 8, c.r[3]);
    c.cycles += passes * cycles_per_pass;
}

extern "C" void wrapped_indirect(Ctx& c, Memory& m, std::uint32_t target) {
    if (c.pc == 0x0c10cd1a && target == 0x8c114120)
        batch_wait(c, m);
    real_indirect(c, m, target);
}

#ifdef DREAM_GUEST_RETURNS
extern "C" void real_guest(Ctx&, Memory&, std::uint32_t)
    asm("__real__ZN5dream3sh419call_guest_indirectERNS0_3CtxERNS_6MemoryEj");
extern "C" void wrapped_guest(Ctx&, Memory&, std::uint32_t)
    asm("__wrap__ZN5dream3sh419call_guest_indirectERNS0_3CtxERNS_6MemoryEj");
extern "C" void wrapped_guest(Ctx& c, Memory& m, std::uint32_t target) {
    if (c.pc == 0x0c10cd1a && target == 0x8c114120) batch_wait(c, m);
    real_guest(c, m, target);
}
#endif
