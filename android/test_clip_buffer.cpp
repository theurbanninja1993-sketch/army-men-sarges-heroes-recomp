// Host checks for clip boundaries, reserve thresholds and stereo overlap.
#include "dream/audio/clip_buffer.h"

#include <cassert>
#include <cstdio>

using dream::audio::ClipBuffer;
using Block = std::array<short, 2 * ClipBuffer::frames>;

int main() {
    ClipBuffer clip;
    ClipBuffer::Stereo extra{};
    Block zeros{}, tone{};
    // A 64-frame periodic stereo wave has exact matches at both search minima.
    for (unsigned i = 0; i < ClipBuffer::frames; ++i) {
        tone[2 * i] = static_cast<short>(int(i % 64) * 1000 - 32000);
        tone[2 * i + 1] = static_cast<short>(-tone[2 * i]);
    }
    for (unsigned silence : {0, 3, 4, 8}) {
        clip.reset();
        for (unsigned i = 0; i < silence; ++i) assert(!clip.prime(zeros.data(), 128));
        assert(clip.prime(tone.data(), 128) == (silence >= 4));
        for (unsigned i = 0; i < 5; ++i) assert(!clip.prime(zeros.data(), 0));
        assert(!clip.prime(tone.data(), 0));
    }
    clip.reset();
    for (unsigned i = 0; i < 4; ++i) assert(!clip.prime(zeros.data(), 0));
    assert(!clip.prime(tone.data(), 2049)); // Still playing the previous clip.
    assert(!clip.prepare(tone.data(), 0, extra));
    assert(!clip.prepare(tone.data(), 0, extra));
    assert(!clip.prepare(tone.data(), 2560, extra));
    for (unsigned q : {2559, 1536, 1535, 0}) {
        const auto n = clip.prepare(tone.data(), q, extra);
        assert(n == (q < 1536 ? 768 : 384));
        for (unsigned i = 0; i < 2 * n; ++i) assert(extra[i] == tone[i % tone.size()]);
    }
    assert(!clip.prepare(zeros.data(), 0, extra));
    clip.reset();
    assert(!clip.prepare(tone.data(), 0, extra));
    assert(!clip.prepare(tone.data(), 0, extra));
    Block extremes{};
    extremes.fill(-32768);
    tone.fill(32767);
    clip.prepare(extremes.data(), 3000, extra);
    clip.prepare(extremes.data(), 3000, extra);
    const unsigned n = clip.prepare(tone.data(), 0, extra);
    assert(n >= 768 && n <= 1024);
    assert(extra[0] == 32767 && extra[2 * n - 1] == -32768);
    std::puts("Clip boundary and stereo overlap checks passed");
}
