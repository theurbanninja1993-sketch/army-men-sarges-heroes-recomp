#pragma once

#include <algorithm>
#include <chrono>

#include "../src/game_layout.h"
#include "dream/runtime/memory.h"

namespace army::rgds {
inline constexpr unsigned gameplay_target = 4096;  // 93 ms at 44.1 kHz
inline constexpr unsigned logo_target = 5632;      // 128 ms
inline constexpr unsigned ending_target = 5632;    // 128 ms
inline constexpr unsigned dialogue_target = 9216;  // 209 ms

// The movie ID and filename persist at the title screen. The player
// handle at +16 is cleared when the decoder is torn down, including skips.
inline unsigned active_logo(dream::Memory& memory) {
    const auto movie = layout::movie_state;
    if (memory.read32(layout::mission_phase) || !memory.read32(movie + 16)) return 0;
    const auto id = memory.read32(movie + 56);
    const auto name = memory.read32(movie + 12);
    if ((id == 1 && name == layout::midway_filename) ||
        (id == 2 && name == layout::saffire_filename)) return id;
    return 0;
}

// Only the first mission has shown two large deficits in the same shot.
// The USA level number immediately follows the mission phase in guest RAM.
inline unsigned audio_target(dream::Memory& memory) {
    if (memory.read32(layout::mission_phase) != 1) return gameplay_target;
    return memory.read32(layout::mission_phase + 4) == 1 ? dialogue_target : ending_target;
}

template<class Sink>
inline void update_audio(dream::Memory& memory, Sink& sink) {
    sink.prime_clip = active_logo(memory);
    sink.target = sink.prime_clip ? logo_target : audio_target(memory);
    const bool dialogue = sink.target == dialogue_target;
    sink.max_skew = (dialogue || sink.prime_clip) ? 0.008f : 0.005f;
    // Keep the larger limit until the extra audio has played. Lowering
    // it at a scene change could throw away a block while still audible.
    if (sink.prime_clip) sink.high_water = logo_target + 4096;
    else if (dialogue) sink.high_water = dialogue_target + 2048;
    else if (sink.high_water > 8192 && sink.queued_samples() <= 7168)
        sink.high_water = 8192;
}

// The normal clock discards a slip over 50 ms. Two such slips can exhaust
// the dialogue queue even when a couple of seconds between them were idle.
// Recover only discarded time, only out of future sleeps. A pause, a long
// stall, or leaving the ending cancels any remaining adjustment.
class EndingClock {
    using Clock = std::chrono::steady_clock;
    Clock::duration pending_{};

public:
    void reset() { pending_ = {}; }

    template<class Sink>
    void adjust(Clock::time_point& due, Clock::time_point now, Clock::duration step,
                const Sink& sink) {
        using namespace std::chrono;
        if (due == Clock::time_point{} || step <= Clock::duration::zero() ||
            now - (due + step) > milliseconds(150)) {
            reset();
            return;
        }
        const auto late = now - (due + step);
        if (late > milliseconds(50)) {
            pending_ = std::min(pending_ + late, duration_cast<Clock::duration>(milliseconds(150)));
        } else if (pending_ > Clock::duration::zero()) {
            if (sink.queued_samples() >= sink.target + 512) {
                reset();
                return;
            }
            if (late < Clock::duration::zero()) {
                const auto recover = std::min({pending_, -late, step / 32});
                due -= recover;
                pending_ -= recover;
            }
        }
    }
};
}  // namespace army::rgds
