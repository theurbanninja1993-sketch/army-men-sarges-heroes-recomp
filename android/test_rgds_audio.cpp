// Host regression checks for RG DS scene selection and real-time pacing.
// No SDL device, game image or generated translation is needed.
#include "rgds_audio.h"
#include <cassert>
#include <chrono>
#include <cstdio>

namespace {
struct Queue {
    unsigned prime_clip = 0, target = 0, high_water = 8192, queued = 0;
    float max_skew = 0.005f;
    unsigned queued_samples() const { return queued; }
};
}

int main() {
    using namespace army::rgds;
    using namespace std::chrono;
    dream::BareMemory memory;
    Queue sink;
    const auto phase = army::layout::mission_phase;
    memory.write32(phase + 4, 1);
    for (unsigned state : {0, 3, 7, 8, 10}) {
        memory.write32(phase, state);
        update_audio(memory, sink);
        assert(sink.target == gameplay_target && sink.high_water == 8192);
    }
    const auto movie = army::layout::movie_state;
    memory.write32(phase, 0);
    for (unsigned id : {1, 2}) {
        const auto name = id == 1 ? army::layout::midway_filename : army::layout::saffire_filename;
        memory.write32(movie + 56, id);
        memory.write32(movie + 12, name);
        memory.write32(movie + 16, 0x8c210000);
        update_audio(memory, sink);
        assert(sink.prime_clip == id && sink.target == logo_target);
        assert(sink.max_skew == 0.008f && sink.high_water > sink.target);
        memory.write32(movie + 12, name + 1);
        update_audio(memory, sink);
        assert(!sink.prime_clip && sink.target == gameplay_target);
        memory.write32(movie + 12, name);
        memory.write32(movie + 16, 0); // Player closed, ID and filename retained.
        update_audio(memory, sink);
        assert(!sink.prime_clip && sink.target == gameplay_target);
    }
    memory.write32(movie + 16, 0x8c210000);
    memory.write32(phase, 3);
    update_audio(memory, sink);
    assert(!sink.prime_clip && sink.target == gameplay_target);
    memory.write32(phase, 1);
    for (unsigned level : {2, 3, 8}) {
        memory.write32(phase + 4, level);
        update_audio(memory, sink);
        assert(sink.target == ending_target && sink.max_skew == 0.005f);
    }
    memory.write32(phase + 4, 1);
    update_audio(memory, sink);
    assert(sink.target == dialogue_target && sink.max_skew == 0.008f);
    assert(sink.high_water > dialogue_target);

    // No adjustment before a missed deadline. A 64 ms loss can only
    // consume subsequent idle time, at most 0.5 ms per 16 ms step.
    EndingClock clock;
    auto due = steady_clock::time_point{} + 1s;
    const auto original = due;
    const auto step = 16ms;
    clock.adjust(due, due, step, sink);
    clock.adjust(due, due + step + 50ms, step, sink);
    clock.adjust(due, due, step, sink);
    assert(due == original);
    clock.adjust(due, due + step + 64ms, step, sink);
    clock.adjust(due, due + step + 2ms, step, sink);
    assert(due == original);
    clock.adjust(due, due + step - 200us, step, sink);
    assert(due == original - 200us);
    for (int i = 0; i < 130; ++i) {
        const auto before = due;
        clock.adjust(due, due, step, sink);
        assert(due <= before && before - due <= 500us);
    }
    assert(due == original - 64ms);

    // A pause, a long stall, a full queue or leaving the scene cancels recovery.
    for (int reason = 0; reason < 4; ++reason) {
        due = original;
        clock.adjust(due, due + step + 60ms, step, sink);
        if (reason == 0) due = {};
        if (reason == 1) clock.adjust(due, due + step + 151ms, step, sink);
        if (reason == 2) sink.queued = dialogue_target + 512;
        if (reason == 3) clock.reset();
        clock.adjust(due, due, step, sink);
        sink.queued = 0;
        due = original;
        clock.adjust(due, due, step, sink);
        assert(due == original);
    }
    memory.write32(phase, 8);
    sink.queued = dialogue_target;
    update_audio(memory, sink);
    assert(sink.target == gameplay_target && sink.max_skew == 0.005f);
    assert(sink.high_water > sink.queued);
    sink.queued = 7000;
    update_audio(memory, sink);
    assert(sink.high_water == 8192);
    std::puts("RG DS mission audio and pacing checks passed");
}
