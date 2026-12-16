// Host test for the same sampling and remapping used by the Android overlay.
#include "mobile_input.h"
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
    // A finger cannot reliably stay on precisely X=0 when walking.
    for (float y : {-1.f, 1.f}) for (float x : {-.045f, .045f, .38f, -.38f}) {
        pad.update(0, x, y, .35f, -.20f);
        const auto walk = pad.poll();
        ArmyMove move;
        auto mapped = army_modern_controls(walk.pad, &move);
        assert(move.right == x && move.forward == -y);
        assert(!walk.pad.right_bumper && value(mapped, C::RightTrigger) == 0);
        assert(value(mapped, C::StickUp) == 1);
        assert(value(mapped, C::StickLeft) == 0 && value(mapped, C::StickRight) == 0);
        assert(walk.rx == .35f && walk.ry == -.20f);
    }
    for (float sign : {-1.f, 1.f}) {
        const C direction = sign < 0 ? C::StickLeft : C::StickRight;
        pad.update(0, sign, 0, 0, 0);
        auto raw = pad.poll().pad;
        assert(value(raw, direction) == 1 && !raw.right_bumper); // Classic turn
        assert(value(army_modern_controls(raw), direction) == 0);
        pad.update(rt, sign, 0, 0, 0);
        auto fire = army_modern_controls(pad.poll().pad);
        assert(value(fire, C::X) == 1 && value(fire, C::StickUp) == 1 && value(fire, C::RightTrigger) == 0);
        auto strafe = army_modern_controls(pad.poll().pad, nullptr, ArmyFacing::FireToView);
        assert(value(strafe, direction) == 1 && value(strafe, C::RightTrigger) == 1);
        pad.update(0, sign, 0, 0, 0);
        auto released = army_modern_controls(pad.poll().pad);
        assert(value(released, direction) == 0 && value(released, C::RightTrigger) == 0);
    }
    pad.update(rt, -.65f, .25f, .375f, -.125f);
    auto sample = pad.poll();
    assert(sample.rx == .375f && sample.ry == -.125f);
    assert(value(sample.pad, C::RightTrigger) == 1);
    assert(value(sample.pad, C::StickLeft) == .65f && value(sample.pad, C::StickDown) == .25f);
    auto modern = army_modern_controls(pad.poll().pad, nullptr, ArmyFacing::FireToView);
    assert(value(modern, C::X) == 1 && value(modern, C::StickLeft) == .65f);
    assert(value(modern, C::StickDown) == .25f && value(modern, C::RightTrigger) == 1);
    pad.update(rt | rb, -.65f, .25f, .375f, -.125f);
    modern = army_modern_controls(pad.poll().pad, nullptr, ArmyFacing::FireToView);
    assert(value(modern, C::X) == 1 && value(modern, C::StickLeft) == .65f);
    assert(value(modern, C::RightTrigger) == 1);
    pad.update(lt | up, .75f, 0, .1f, .2f);
    modern = army_modern_controls(pad.poll().pad);
    assert(value(modern, C::Y) == 1 && value(modern, C::Up) == 0);
    assert(value(modern, C::RightTrigger) == 0 && value(modern, C::StickRight) == 0);
    pad.update(lt | rb, .75f, 0, 0, 0);
    modern = army_modern_controls(pad.poll().pad);
    assert(value(modern, C::RightTrigger) == 1 && value(modern, C::StickRight) == 0);
    pad.update(rt | rb, 1, -1, 1, -1);
    pad.reset(); // focus loss, pause or cancelled gesture, including an unseen tap
    sample = pad.poll();
    assert(!sample.active && !sample.rx && !sample.ry && !sample.pad.right_bumper);
    for (auto v : sample.pad.controls) assert(v == 0);
    std::puts("Android touch sampling and controller mappings passed");
}
