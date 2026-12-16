// Host test for the same sampling and remapping used by the iOS overlay.
#include "app/mobile_input.h"
#include "../src/controller_controls.h"
#include <cassert>
#include <cstdio>

int main() {
    using C = dream::render::PadControl;
    auto value = [](const dream::render::GamepadSample& pad, C c) {
        return pad.controls[static_cast<unsigned>(c)];
    };
    army::mobile::TouchPad pad;
    assert(!pad.poll().active);
    constexpr C controls[] = {C::A, C::B, C::X, C::Y, C::Start, C::Up, C::Down,
                              C::Left, C::Right, C::LeftTrigger, C::RightTrigger};
    for (unsigned i = 0; i < 11; ++i) {
        pad.update(1u << i, 0, 0, 0, 0);
        pad.update(0, 0, 0, 0, 0);
        auto tap = pad.poll();
        assert(tap.active);
        for (auto c : controls) assert(value(tap.pad, c) == (c == controls[i] ? 1.f : 0.f));
        assert(!pad.poll().active);
    }
    constexpr unsigned lt = 1 << 9, rt = 1 << 10, rb = 1 << 11, up = 1 << 5;
    pad.update(rt, -.65f, .25f, .375f, -.125f);
    auto sample = pad.poll();
    assert(sample.rx == .375f && sample.ry == -.125f);
    assert(value(sample.pad, C::RightTrigger) == 1);
    assert(value(sample.pad, C::StickLeft) == .65f && value(sample.pad, C::StickDown) == .25f);
    auto modern = army_modern_controls(pad.poll().pad);
    assert(value(modern, C::X) == 1 && value(modern, C::StickLeft) == .65f);
    assert(value(modern, C::RightTrigger) == 1);
    pad.update(lt | up, .75f, 0, .1f, .2f);
    modern = army_modern_controls(pad.poll().pad);
    assert(value(modern, C::Y) == 1 && value(modern, C::Up) == 0);
    assert(value(modern, C::RightTrigger) == 0 && value(modern, C::StickRight) == 0);
    pad.update(lt | rb, .75f, 0, 0, 0);
    assert(value(army_modern_controls(pad.poll().pad), C::RightTrigger) == 1);
    pad.update(rt | rb, 1, -1, 1, -1);
    pad.reset(); // focus loss, pause or cancelled gesture, including an unseen tap
    sample = pad.poll();
    assert(!sample.active && !sample.rx && !sample.ry && !sample.pad.right_bumper);
    for (auto v : sample.pad.controls) assert(v == 0);
    std::puts("iOS touch sampling and controller mappings passed");
}
