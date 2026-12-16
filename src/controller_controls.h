#pragma once
#include "dream/render/input.h"
#include <algorithm>
#include <cmath>

// The native game walks along the actor's heading. Express a free stick
// as one heading relative to the view plus one analog speed. While firing,
// keep the actor facing the view and use the original strafe animation.
struct ArmyMove {
    float right = 0, forward = 0;
    bool firing = false, aiming = false;
    bool moving() const { return right != 0 || forward != 0; }
    bool aligned() const { return firing || aiming; }
    float offset() const {
        return aligned() || !moving() ? 0.f : std::atan2(right, forward) * 57.295779513f;
    }
};

inline ArmyMove army_free_move(dream::render::GamepadSample& pad) {
    using C = dream::render::PadControl;
    auto key = [&](C k) -> float& { return pad.controls[static_cast<unsigned>(k)]; };
    ArmyMove move{key(C::StickRight)-key(C::StickLeft), key(C::StickUp)-key(C::StickDown),
                  key(C::X)>0, key(C::LeftTrigger)>0};
    if (move.aiming) {
        key(C::StickLeft) = key(C::StickRight) = 0;
        return move;  // Preserve sniper zoom and quick zoom.
    }
    float speed = std::hypot(move.right, move.forward);
    if (speed < .04f) { move.right = move.forward = speed = 0; }
    key(C::RightTrigger) = move.firing && move.right != 0 ? 1.f : 0.f;
    if (move.firing) {
        const float scale = 1.f / std::max(1.f, speed);
        key(C::StickLeft) = std::max(0.f, -move.right * scale);
        key(C::StickRight) = std::max(0.f, move.right * scale);
        key(C::StickUp) = std::max(0.f, move.forward * scale);
        key(C::StickDown) = std::max(0.f, -move.forward * scale);
    } else {
        key(C::StickLeft) = key(C::StickRight) = key(C::StickDown) = 0;
        key(C::StickUp) = std::min(1.f, speed);
    }
    return move;
}


// Modern physical controller -> the game's original Dreamcast actions.
// Keyboard/mouse input is merged separately by the host.
inline dream::render::GamepadSample army_modern_controls(
    const dream::render::GamepadSample& physical, ArmyMove* motion = nullptr) {
    using dream::render::PadControl;
    auto result = physical;
    const auto input = [&](PadControl c) { return physical.controls[static_cast<unsigned>(c)]; };
    const auto set = [&](PadControl c, float value) { result.controls[static_cast<unsigned>(c)] = value; };
    const bool aiming = input(PadControl::LeftTrigger) > 0;
    set(PadControl::X, input(PadControl::RightTrigger));  // fire
    set(PadControl::B, input(PadControl::X));             // change weapon
    set(PadControl::Y, aiming ? input(PadControl::Up) : input(PadControl::B));
    set(PadControl::A, aiming ? input(PadControl::Down) : input(PadControl::A));
    set(PadControl::RightTrigger, physical.right_bumper ? 1.0f : 0.0f);
    if (aiming) {
        set(PadControl::Up, 0);
        set(PadControl::Down, 0);
    }
    const auto move = army_free_move(result);
    if (motion) *motion = move;
    return result;
}

inline dream::render::GamepadSample army_aim_keyboard(
    const dream::render::KeyboardSample& physical) {
    using dream::render::PadControl;
    dream::render::GamepadSample result;
    result.controls = physical.controls;
    auto& controls = result.controls;
    if (physical.forward) {
        controls[static_cast<unsigned>(PadControl::StickUp)] = 0;
        controls[static_cast<unsigned>(PadControl::Y)] = 1;  // zoom in
    }
    if (physical.backward) {
        controls[static_cast<unsigned>(PadControl::StickDown)] = 0;
        controls[static_cast<unsigned>(PadControl::A)] = 1;  // zoom out
    }
    controls[static_cast<unsigned>(PadControl::RightTrigger)] = physical.shift ? 1.0f : 0.0f;
    return result;
}
