#pragma once
#include "dream/render/input.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>

namespace army::mobile {

struct Sample {
    dream::render::GamepadSample pad;
    float rx = 0, ry = 0;
    bool active = false;
};

// The native UI owns pointer IDs. Keep a press until one guest
// poll has seen it, even if the touch ended between two frames.
class TouchPad {
    std::mutex mutex_;
    std::atomic<bool> pending_{false};
    unsigned held_ = 0, taps_ = 0;
    float x_ = 0, y_ = 0, rx_ = 0, ry_ = 0;
public:
    void update(unsigned mask, float x, float y, float rx, float ry) {
        std::lock_guard lock(mutex_);
        taps_ |= mask & ~held_;
        held_ = mask;
        x_ = x; y_ = y; rx_ = rx; ry_ = ry;
        pending_ = true;
    }
    void reset() {
        std::lock_guard lock(mutex_);
        held_ = taps_ = 0;
        x_ = y_ = rx_ = ry_ = 0;
        pending_ = false;
    }
    Sample poll() {
        using C = dream::render::PadControl;
        Sample s;
        if (!pending_) return s;
        std::lock_guard lock(mutex_);
        const auto mask = held_ | taps_;
        taps_ = 0;
        const bool deflected = x_ != 0 || y_ != 0 || rx_ != 0 || ry_ != 0;
        s.active = mask != 0 || deflected;
        pending_ = held_ != 0 || deflected;
        // Mobile button IDs, independent of the underlying PadControl values.
        constexpr C keys[] = {C::A, C::B, C::X, C::Y, C::Start, C::Up, C::Down,
                              C::Left, C::Right, C::LeftTrigger, C::RightTrigger};
        auto set = [&](C c, float v) { s.pad.controls[static_cast<unsigned>(c)] = std::clamp(v, 0.f, 1.f); };
        for (unsigned i = 0; i < 11; ++i) if (mask & (1u << i)) set(keys[i], 1);
        set(C::StickLeft, -x_); set(C::StickRight, x_);
        set(C::StickUp, -y_); set(C::StickDown, y_);
        // Match physical controllers. Only the RB button enables strafe or
        // quick zoom. Keep the raw stick intact for Classic and game menus.
        s.pad.right_bumper = (mask & (1u << 11)) != 0;
        s.rx = rx_; s.ry = ry_;
        return s;
    }
};

// The port applies the touch profile independently of the connected pad.
dream::render::GamepadSample map_touch(const dream::render::GamepadSample& raw);

inline TouchPad touch;
inline Sample current; // game thread only
inline std::atomic<bool> paused{false};
} // namespace army::mobile
