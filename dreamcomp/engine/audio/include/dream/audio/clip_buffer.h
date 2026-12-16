#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace dream::audio {

// Optional safety net for short prerecorded clips at 44.1 kHz. Keep two
// original blocks (23 ms) for waveform matching. Never feed the extended
// output back into history or carry a sample across a clip boundary.
class ClipBuffer {
public:
    static constexpr unsigned frames = 512;
    using Sample = std::int16_t;
    using Stereo = std::array<Sample, 4 * frames>;

    void reset() {
        valid_ = 0;
        silent_ = 0;
        armed_ = true;
    }

    // Inspect a complete stereo block. On the first note we may still
    // have an audible tail queued. Only pause when the queue is silent.
    bool prime(const Sample* block, unsigned queued) {
        if (!armed_) return false;
        if (silent(block)) {
            silent_ = std::min(silent_ + frames, 65536u);
            return false;
        }
        armed_ = false;
        return silent_ >= 4 * frames && queued <= silent_;
    }

    // When the producer falls behind, overlap the upcoming sound with
    // the closest matching part of its recent history. Then play the
    // original block in full. The shared offset keeps stereo in phase.
    unsigned prepare(const Sample* block, unsigned queued, Stereo& extra) {
        unsigned n = 0;
        // Below 58 ms, add 9–15 ms. Below 35 ms, add 17–23 ms.
        // At most one extension per input block, only while depleted.
        if (queued < 2560 && valid_ == 2 * frames && !silent(block))
            n = extend(block, queued < 1536 ? 768 : 384, extra);
        std::copy_n(history_.data() + frames * 2, frames * 2, history_.data());
        std::copy_n(block, frames * 2, history_.data() + frames * 2);
        valid_ = std::min(valid_ + frames, 2 * frames);
        return n;
    }

private:
    static bool silent(const Sample* block) {
        return std::all_of(block, block + 2 * frames, [](Sample v) { return v == 0; });
    }

    unsigned extend(const Sample* block, unsigned minimum, Stereo& extra) const {
        constexpr unsigned overlap = 192;
        // Search a 5.8 ms range. Compare every fourth stereo frame,
        // using 64-bit error to handle opposite full-scale samples.
        std::uint64_t best = UINT64_MAX;
        unsigned length = minimum;
        for (unsigned n = minimum; n <= minimum + 256; ++n) {
            const auto* tail = history_.data() + (2 * frames - n) * 2;
            std::uint64_t error = 0;
            for (unsigned i = 0; i < overlap * 2; i += 8) {
                for (unsigned channel = 0; channel < 2; ++channel) {
                    const std::int64_t delta = block[i + channel] - tail[i + channel];
                    error += static_cast<std::uint64_t>(delta * delta);
                }
                if (error >= best) break;
            }
            if (error < best) {
                best = error;
                length = n;
            }
        }
        const auto* tail = history_.data() + (2 * frames - length) * 2;
        std::copy_n(tail, length * 2, extra.data());
        constexpr int end = static_cast<int>(overlap) - 1;
        for (int i = 0; i <= end; ++i) {
            for (int ch = 0; ch < 2; ++ch) {
                const int j = 2 * i + ch;
                const int mix = block[j] * (end - i) + tail[j] * i;
                extra[j] = static_cast<Sample>(mix / end);
            }
        }
        return length;
    }

    Stereo history_{};
    unsigned valid_ = 0, silent_ = 0;
    bool armed_ = false;
};
}  // namespace dream::audio
