#include "dream/runtime/sched/scheduler.h"

#include <bit>
#include <chrono>
#include <utility>

namespace dream::sched {

int Scheduler::add(std::string name, Callback cb) {
    events_.push_back(Event{std::move(name), std::move(cb), {}});
    deadlines_.push_back(kNever);
    first_valid_ = false;
    return static_cast<int>(events_.size() - 1);
}

void Scheduler::request(int id, std::uint64_t cycles) {
    const auto i = static_cast<std::size_t>(id);
    const auto old = deadlines_[i];
    const auto next = cycles == kNever ? kNever : now_ + cycles;
    deadlines_[i] = next;
    if (old == next) return;
    if (i < 64) {
        const auto bit = std::uint64_t{1} << i;
        if (next == kNever) armed_mask_ &= ~bit;
        else armed_mask_ |= bit;
    }
    if (!first_valid_) return;
    if (i == first_ && next > old) {
        first_valid_ = false;
    } else if (next != kNever && (first_ == deadlines_.size() ||
               next < deadlines_[first_] || (next == deadlines_[first_] && i < first_))) {
        first_ = i;
    }
}

std::uint64_t Scheduler::next_deadline() const noexcept {
    if (!first_valid_) {
        std::uint64_t best = kNever;
        first_ = deadlines_.size();
        // Visit set bits in id order, including when two callbacks tie.
        auto active = armed_mask_;
        while (active) {
            const auto i = static_cast<std::size_t>(std::countr_zero(active));
            if (deadlines_[i] < best) {
                first_ = i;
                best = deadlines_[i];
            }
            active &= active - 1;
        }
        for (std::size_t i = 64; i < deadlines_.size(); ++i) {
            if (deadlines_[i] < best) {
                first_ = i;
                best = deadlines_[i];
            }
        }
        first_valid_ = true;
    }
    return first_ == deadlines_.size() ? kNever : deadlines_[first_];
}

void Scheduler::advance_to(std::uint64_t target) {
    // Most store queue flushes advance the clock without firing a device.
    if (first_valid_ && (first_ == deadlines_.size() || deadlines_[first_] > target)) {
        if (target > now_) now_ = target;
        return;
    }
    for (;;) {
        const auto best = next_deadline();
        const auto idx = first_;
        if (best == kNever || best > target)
            break;
        const std::uint64_t late = now_ > best ? now_ - best : 0;
        if (now_ < best)
            now_ = best;
        first_valid_ = false;
        if (idx < 64) armed_mask_ &= ~(std::uint64_t{1} << idx);
        deadlines_[idx] = kNever;  // the callback may re-arm
        // Callbacks may throw (a closed window stops the run from the vblank event): the guard
        // keeps the nesting depth right whatever leaves the callback.
        struct Depth {
            int& d;
            explicit Depth(int& v) : d(++v) {}
            ~Depth() { --d; }
        } depth(depth_);
        if (profile && depth_ == 1) {
            const auto t0 = std::chrono::steady_clock::now();
            struct Time {
                Stat& st;
                std::chrono::steady_clock::time_point t0;
                ~Time() {
                    st.ns += static_cast<std::uint64_t>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now() - t0)
                            .count());
                    ++st.calls;
                }
            } time{events_[idx].stat, t0};
            events_[idx].cb(now_, late);
        } else {
            events_[idx].cb(now_, late);
        }
    }
    if (target > now_)
        now_ = target;
}

}  // namespace dream::sched
