// Local counters for the Android prototype. The last-run log survives closing
// the game, so a slowdown near a mission transition can be inspected later.
#include "dream/render/display_list.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include "../src/game_layout.h"

#include <android/log.h>
#include <algorithm>
#include <chrono>
#include <cstdio>

std::uint64_t thread_cpu_ns();

namespace {
struct Performance final : dream::host::Extension {
    const char* name() const override { return "Android performance log"; }
    using Clock = std::chrono::steady_clock;
    Clock::time_point start{};
    std::uint64_t tick = 0, cpu = 0, vertices = 0, strips = 0, draws = 0;
    std::size_t peak = 0;

    // Track the slowest interval of an ending without logging every tick.
    // Wall time includes pacing and waits. CPU time covers this thread only.
    struct EndingTiming {
        Clock::time_point last{};
        std::uint64_t last_cpu = 0, worst_tick = 0;
        double wall_ms = 0, cpu_ms = 0;
        unsigned over_budget = 0;

        void sample(std::uint64_t current, Clock::time_point now, std::uint64_t used) {
            if (last != Clock::time_point{}) {
                const double elapsed = std::chrono::duration<double, std::milli>(now - last).count();
                if (elapsed > 25.0) ++over_budget;
                if (elapsed > wall_ms) {
                    worst_tick = current;
                    wall_ms = elapsed;
                    cpu_ms = used >= last_cpu ? static_cast<double>(used - last_cpu) * 1e-6 : 0;
                }
            }
            last = now;
            last_cpu = used;
        }
    } ending;

    void on_start(dream::System&) override {
        ending = {};
        start = {};
        tick = cpu = vertices = strips = draws = peak = 0;
    }

    void on_frame(dream::render::Frame& frame) override {
        ++draws;
        vertices += frame.vertices.size();
        strips += frame.polygon_count();
        peak = std::max(peak, frame.vertices.size());
    }

    void on_vblank(dream::System& sys) override {
        const auto current = sys.spg.frames();
        const auto phase = sys.memory.read32(army::layout::mission_phase);
        const bool report = current - tick >= 120 || start == Clock::time_point{};
        if (phase != 1) ending.last = {};
        if (!report && phase != 1) return;
        const auto now = Clock::now();
        const auto used = thread_cpu_ns();
        if (phase == 1) ending.sample(current, now, used);
        if (!report) return;
        if (start != Clock::time_point{} && current > tick) {
            const auto seconds = std::chrono::duration<double>(now - start).count();
            const auto count = static_cast<double>(current - tick);
            char line[256];
            std::snprintf(line, sizeof line,
                "tick=%llu phase=%u guest_hz=%.2f main_ms=%.2f draws=%llu "
                "vertices=%llu polygons=%llu peak_vertices=%zu",
                static_cast<unsigned long long>(current), phase, count / seconds,
                static_cast<double>(used - cpu) * 1e-6 / count,
                static_cast<unsigned long long>(draws),
                static_cast<unsigned long long>(vertices),
                static_cast<unsigned long long>(strips), peak);
            std::printf("RGDS %s\n", line);
            __android_log_write(ANDROID_LOG_INFO, "SargePerf", line);
            if (ending.worst_tick) {
                std::snprintf(line, sizeof line,
                    "tick=%llu worst_tick=%llu wall_ms=%.2f cpu_ms=%.2f over_25ms=%u",
                    static_cast<unsigned long long>(current),
                    static_cast<unsigned long long>(ending.worst_tick),
                    ending.wall_ms, ending.cpu_ms, ending.over_budget);
                std::printf("RGDS ending %s\n", line);
                __android_log_write(ANDROID_LOG_INFO, "SargeEnding", line);
                ending = {ending.last, ending.last_cpu};
            }
        }
        tick = current;
        start = now;
        cpu = used;
        vertices = strips = draws = peak = 0;
    }
};
Performance performance;
dream::host::Register register_performance(performance);
}  // namespace
