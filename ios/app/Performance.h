#pragma once
#include "game_layout.h"
#include "dream/audio/sink.h"
#include "dream/runtime/gdrom/disc.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>

namespace army::ios {
// The movie hook runs on the same thread as the guest's vblank callback.
inline unsigned logo_poll = 0;

// Use the engine's existing cumulative timing counters. Avoid sampling the
// GPU or waiting for it here. Render, present and fence times can overlap.
struct Performance {
    using Clock = std::chrono::steady_clock;
    using U = unsigned long long;
    struct Snapshot {
        Clock::time_point at{};
        U tick = 0, cpu = 0, render = 0, decode = 0, offscreen = 0, window = 0;
        U disc = 0, queue = 0;
        U acquire = 0, submit = 0, flip = 0;
        U textures = 0, pipelines = 0, decoded = 0, underruns = 0, dropped = 0;
    } prev;
    struct Interval {
        unsigned scale = 0, phase = 0, count = 0, late = 0, severe = 0;
        U vertices = 0, polygons = 0, draws = 0, peak = 0, logo_ticks = 0;
        U calls = 0;
        double guest_ms = 0, hook_ms = 0, input_ms = 0, pace_ms = 0, disc_ms = 0, queue_ms = 0;
        double acquire_ms = 0, submit_ms = 0, flip_ms = 0;
        double offscreen_ms = 0, window_ms = 0;
        Snapshot base;
        double wall = 0, present = 0;
        U worst = 0;
        double max_ms = 0, cpu_ms = 0, render_ms = 0, present_ms = 0, wait_ms = 0;
        std::array<float,120> times{};
    } part;
    const dream::audio::Sink* audio = nullptr;
    U vertices = 0, polygons = 0, peak = 0, draws = 0;

    U calls = 0;
    void draw(U v, U p, U commands) {
        calls += commands;
        vertices += v;
        polygons += p;
        peak = std::max(peak,v);
        ++draws;
    }
    static double ms(U a,U b) { return a >= b ? static_cast<double>(a-b)*1e-6 : 0.; }

    void flush() {
        auto& b = part;
        if (!b.count) return;
        const auto& a = b.base;
        const auto& z = prev;
        const double n = b.count;
        std::sort(b.times.begin(), b.times.begin()+b.count);
        std::printf("iOS perf tick=%llu n=%u scale=%u phase=%u logo_ticks=%llu guest_hz=%.2f "
                    "p95_ms=%.2f over25=%u over33=%u cpu_ms=%.2f render_ms=%.2f present_ms=%.2f "
                    "offscreen_ms=%.2f window_ms=%.2f decode_ms=%.2f textures=%llu pipes=%llu "
                    "draws=%llu vertices=%llu polygons=%llu peak_vertices=%llu fb=%llu "
                    "audio=%d underruns=%llu dropped=%llu worst_tick=%llu worst_ms=%.2f "
                    "worst_cpu=%.2f worst_render=%.2f worst_present=%.2f worst_wait=%.2f "
                    "strip_calls=%llu worst_guest=%.2f worst_hook=%.2f worst_input=%.2f "
                    "worst_pace=%.2f worst_disc=%.2f worst_queue=%.2f "
                    "acquire_ms=%.2f submit_ms=%.2f flip_ms=%.2f "
                    "worst_acquire=%.2f worst_submit=%.2f worst_flip=%.2f "
                    "worst_offscreen=%.2f worst_window=%.2f\n",
                    z.tick,b.count,b.scale,b.phase,b.logo_ticks,n*1000./b.wall,
                    static_cast<double>(b.times[(b.count*95-1)/100]),b.late,b.severe,
                    z.cpu && a.cpu ? ms(z.cpu,a.cpu)/n : -1.,ms(z.render,a.render)/n,b.present/n,
                    ms(z.offscreen,a.offscreen)/n,ms(z.window,a.window)/n,ms(z.decode,a.decode)/n,
                    z.textures-a.textures,z.pipelines-a.pipelines,b.draws,b.vertices,b.polygons,
                    b.peak,z.decoded-a.decoded,audio && audio->is_open() ? 1:0,
                    z.underruns-a.underruns,z.dropped-a.dropped,b.worst,b.max_ms,b.cpu_ms,
                    b.render_ms,b.present_ms,b.wait_ms,
                    b.calls,b.guest_ms,b.hook_ms,b.input_ms,b.pace_ms,b.disc_ms,b.queue_ms,
                    ms(z.acquire,a.acquire)/n,ms(z.submit,a.submit)/n,ms(z.flip,a.flip)/n,
                    b.acquire_ms,b.submit_ms,b.flip_ms,b.offscreen_ms,b.window_ms);
        part = {};
    }
    void boundary() {
        flush();
        prev = {};
        vertices = polygons = peak = draws = calls = logo_poll = 0;
    }
    template<class Pacing, class Window>
    void sample(U tick, unsigned scale, unsigned phase, U decoded, const Pacing& p, const Window& window,
                Clock::time_point guest_end, Clock::time_point hooks_end) {
        Snapshot now{p.last,tick,p.last_cpu_ns,p.last_render_ns,p.last_decode_ns,
                     p.last_offscreen_wait_ns,p.last_window_wait_ns,
#ifdef DREAM_IOS_FAST
                     dream::gdrom::chd_read_ns,audio ? audio->queue_ns : 0,
                     window.acquire_ns,window.submit_ns,window.present_ns,
#else
                     0,0,0,0,0,
#endif
                     p.last_textures,
                     p.last_pipelines,decoded,audio ? audio->underruns : 0,
                     audio ? audio->dropped : 0};
        if (prev.at != Clock::time_point{} && now.at > prev.at && tick == prev.tick+1) {
            if (part.count && (scale != part.scale || phase != part.phase)) flush();
            auto& b = part;
            if (!b.count) { b.base=prev; b.scale=scale; b.phase=phase; }
            const auto dt = std::chrono::duration<double,std::milli>(now.at-prev.at).count();
            b.times[b.count++] = static_cast<float>(dt);
            b.wall += dt;
            b.present += p.present_ms;
            b.late += dt > 25.;
            b.severe += dt > 33.4;
            b.logo_ticks += logo_poll != 0;
            b.vertices += vertices;
            b.polygons += polygons;
            b.draws += draws;
            b.calls += calls;
            b.peak = std::max(b.peak,peak);
            if (dt > b.max_ms) {
                // Partition elapsed wall time. Rendering, disc and audio can overlap
                // the guest span. Residual pacing includes any intentional sleeps.
                b.guest_ms = std::chrono::duration<double,std::milli>(guest_end-prev.at).count();
                b.hook_ms = std::chrono::duration<double,std::milli>(hooks_end-guest_end).count();
                b.input_ms = p.input_ms;
                b.pace_ms = std::max(0.,dt-b.guest_ms-b.hook_ms-b.input_ms-p.present_ms);
                b.disc_ms = ms(now.disc,prev.disc);
                b.queue_ms = ms(now.queue,prev.queue);
                b.worst=tick; b.max_ms=dt; b.present_ms=p.present_ms;
                b.cpu_ms=now.cpu && prev.cpu ? ms(now.cpu,prev.cpu) : -1.;
                b.render_ms=ms(now.render,prev.render);
                b.offscreen_ms=ms(now.offscreen,prev.offscreen);
                b.window_ms=ms(now.window,prev.window);
                b.wait_ms=b.offscreen_ms+b.window_ms;
                b.acquire_ms=ms(now.acquire,prev.acquire);
                b.submit_ms=ms(now.submit,prev.submit);
                b.flip_ms=ms(now.flip,prev.flip);
            }
        } else flush();
        prev = now;
        vertices = polygons = peak = draws = calls = logo_poll = 0;
        if (part.count == part.times.size()) flush();
    }
};
}
