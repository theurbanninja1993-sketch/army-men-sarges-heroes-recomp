#include <string>
#include <vector>

#include "dream/translator/emit.h"

#include "doctest.h"

using dream::translator::emit_unit;
using dream::translator::EmitOptions;
using dream::translator::FunctionSpec;
using dream::translator::Image;

// The entry interrupt poll runs before the resume switch. On a resumed entry the guest is at
// resume_pc, so that is what SPC must record: with the function entry instead, a task switch taken
// at this poll came back to the entry and re-ran the prologue on the resumed frame's stack
// (Soulcalibur, docs/emitter-design.md "Non-local returns").
TEST_CASE("emit: the entry poll records resume_pc on a resumed entry") {
    Image image;
    image.base = 0x8C010000u;
    // mov #1,r0 ; rts ; nop
    image.bytes = {0x01, 0xE0, 0x0B, 0x00, 0x09, 0x00};
    FunctionSpec f;
    f.entry = 0x8C010000u;
    f.end = 0x8C010006u;
    const auto r = emit_unit(image, {f}, EmitOptions{});
    CHECK(r.source.find("c.pc = resume_pc ? resume_pc : 0x8c010000u; deliver_irq(c, m);") !=
          std::string::npos);
    CHECK(r.source.find("c.pc = 0x8c010000u; deliver_irq(c, m);") == std::string::npos);
}

TEST_CASE("emit: a cached RAM switch pointer branches within its physical-address function") {
    Image image;
    image.base = 0x0c010000u;
    // mova table,r0 ; mov.l @(r0,r1),r0 ; jmp @r0 ; nop
    // Two cached pointers, each targeting an rts with a nop delay slot.
    image.bytes = {0x01, 0xc7, 0x1e, 0x00, 0x2b, 0x40, 0x09, 0x00,
                   0x10, 0x00, 0x01, 0x8c, 0x14, 0x00, 0x01, 0x8c,
                   0x0b, 0x00, 0x09, 0x00, 0x0b, 0x00, 0x09, 0x00};
    FunctionSpec f;
    f.entry = image.base;
    f.end = image.base + image.bytes.size();
    EmitOptions options;
    CHECK(emit_unit(image, {f}, options).source.find("case 0x8c010010u:") == std::string::npos);
    options.cached_ram_switches = true;
    const auto result = emit_unit(image, {f}, options);
    CHECK(result.source.find("case 0x8c010010u: goto L_0c010010;") != std::string::npos);
    CHECK(result.source.find("case 0x8c010014u: goto L_0c010014;") != std::string::npos);
    CHECK(result.source.find("default: c.pc = 0x0c010004u; call_indirect(c, m, target);") !=
          std::string::npos);
}

TEST_CASE("emit: a deferred RTS propagates past a call and bypasses an exit hook") {
    Image image;
    image.base = 0x0c010000;
    // jsr @r1 ; nop ; rts ; nop
    image.bytes = {0x0b, 0x41, 0x09, 0x00, 0x0b, 0x00, 0x09, 0x00};
    FunctionSpec f;
    f.entry = image.base;
    f.end = image.base + 8;
    f.hook = "example";
    f.hook_exit = true;
    EmitOptions options;
    CHECK(emit_unit(image, {f}, options).source.find("guest_return_pending") == std::string::npos);
    options.guest_returns = true;
    const auto src = emit_unit(image, {f}, options).source;
    CHECK(src.find("call_guest_indirect(c, m, target); if (m.guest_return_pending) return;") != std::string::npos);
    CHECK(src.find("c.pc = rts_target; m.guest_return_pending = true; return;") != std::string::npos);
    CHECK(src.find("if (!m.guest_return_pending) dream_hook_exit_example") != std::string::npos);
}
