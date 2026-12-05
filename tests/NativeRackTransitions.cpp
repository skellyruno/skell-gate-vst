#include "dsp/native/NativeRack.h"
#include "dsp/native/filter/core/SilenceCountdown.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace {
thread_local bool observing = false;
thread_local std::size_t allocations = 0;
struct Observe {
    Observe() noexcept { observing = true; }
    ~Observe() { observing = false; }
};
}
void* operator new(std::size_t n) {
    if (observing) ++allocations;
    if (auto* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
using Rack = skell::dsp::NativeRack;
constexpr std::array<int, 5> blockSizes{1, 17, 127, 257, 512};
constexpr std::array<double, 9> tempos{120., 20., 400., 96., 96., 140., 140., 120., 120.};
constexpr int latency = 47;
static_assert(Rack::latency == latency, "Native dry latency contract changed");
float input(int at, int channel) noexcept {
    // Exact binary fractions: repeatable without platform libm differences.
    auto x = static_cast<std::uint32_t>(at) * 1664525u + 1013904223u + static_cast<std::uint32_t>(channel) * 2246822519u;
    x ^= x >> 16;
    x *= 2246822519u;
    x ^= x >> 13;
    return static_cast<float>(static_cast<int>(x & 0xffffu) - 32768) * (1.f / 131072.f);
}
void fail(const char* what, int rate, int phase, int frame) {
    std::fprintf(stderr, "%s rate=%d phase=%d frame=%d\n", what, rate, phase, frame);
}
bool dryTransitions(int rate) {
    Rack rack;
    if (!rack.prepare(rate)) return false;
    std::array<float, 512> l{}, r{};
    std::array<std::array<float, latency>, 2> history{};
    int cursor = 0, partition = 0, global = 0;
    std::int64_t valid = 0;
    double ppq = 0.;
    for (int phase = 0; phase < static_cast<int>(tempos.size()); ++phase) {
        const bool playing = phase != 4;
        const bool enabled = phase != 6;
        // Seek at 400 BPM, stop, resume, disable and re-enable, then seek again.
        const bool reset = phase == 0 || phase == 2 || phase == 4 || phase == 5 || phase == 6 || phase == 7 || phase == 8;
        if (phase == 2) ppq = 17.25;
        if (phase == 8) ppq = .125;
        if (reset) { for (auto& h : history) h.fill(0.f); cursor = 0; valid = 0; }
        const auto tempo = tempos[static_cast<std::size_t>(phase)];
        const int frames = rate / 12 + phase * 13 + 17;
        for (int at = 0; at < frames;) {
            const int n = std::min(frames - at, blockSizes[static_cast<std::size_t>(partition++ % 5)]);
            for (int i = 0; i < n; ++i) { l[i] = input(global + i, 0); r[i] = input(global + i, 1); }
            { Observe scope; rack.process(l.data(), r.data(), n, enabled, playing, ppq, tempo, 0.f, 0.f, 170.f, 32.f); }
            for (int i = 0; i < n; ++i) {
                const auto xl = input(global + i, 0), xr = input(global + i, 1);
                const float el = enabled ? history[0][static_cast<std::size_t>(cursor)] : xl;
                const float er = enabled ? history[1][static_cast<std::size_t>(cursor)] : xr;
                if (l[i] != el || r[i] != er) { fail("dry latency/history mismatch", rate, phase, global + i); return false; }
                if (enabled) {
                    history[0][static_cast<std::size_t>(cursor)] = xl;
                    history[1][static_cast<std::size_t>(cursor)] = xr;
                    cursor = (cursor + 1) % latency;
                }
            }
            valid = enabled ? valid + n : 0;
            if (rack.validHistory() != valid) { fail("history count mismatch", rate, phase, global); return false; }
            if (playing) ppq += n * tempo / (60. * rate);
            at += n; global += n;
        }
    }
    return true;
}
bool wetTransitions(int rate) {
    Rack mono, stereo;
    if (!mono.prepare(rate) || !stereo.prepare(rate)) return false;
    std::array<float, 512> l{}, r{}, m{};
    int partition = 0, global = 0;
    double ppq = 0.;
    float peak = 0.f;
    std::uint64_t hash = 14695981039346656037ULL;
    for (int phase = 0; phase < static_cast<int>(tempos.size()); ++phase) {
        const bool playing = phase != 4, enabled = phase != 6;
        if (phase == 2) ppq = 17.25;
        if (phase == 8) ppq = .125;
        const auto tempo = tempos[static_cast<std::size_t>(phase)];
        const int frames = rate / 3 + phase * 13 + 17;
        for (int at = 0; at < frames;) {
            const int n = std::min(frames - at, blockSizes[static_cast<std::size_t>(partition++ % 5)]);
            const double bpm = phase == 3 ? 120. + 60. * std::sin(static_cast<double>(global) / rate) : tempo;
            const float beat = phase == 5 ? 0.f : 1.f;
            const float filter = phase == 7 ? 0.f : 1.f;
            const float cut = static_cast<float>((global / 31) % 256);
            const float res = static_cast<float>((global / 67) % 49);
            for (int i = 0; i < n; ++i) l[i] = r[i] = m[i] = phase == 5 ? 0.f : input(global + i, 0);
            {
                Observe scope;
                mono.process(m.data(), nullptr, n, enabled, playing, ppq, bpm, beat, filter, cut, res);
                stereo.process(l.data(), r.data(), n, enabled, playing, ppq, bpm, beat, filter, cut, res);
            }
            for (int i = 0; i < n; ++i) {
                if (!std::isfinite(m[i]) || !std::isfinite(l[i]) || !std::isfinite(r[i]) || m[i] != l[i]) {
                    fail("wet mono/stereo mismatch or nonfinite output", rate, phase, global + i); return false;
                }
                peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
                std::uint32_t bits = 0;
                std::memcpy(&bits, &m[i], sizeof(bits));
                hash = (hash ^ bits) * 1099511628211ULL;
            }
            if (playing) ppq += n * bpm / (60. * rate);
            at += n; global += n;
        }
    }
    std::printf("native wet rate=%d frames=%d peak=%.9g trace=%016llx\n", rate, global, peak, static_cast<unsigned long long>(hash));
    return peak > .00001f && peak < 8.f;
}
}
// A multi-hour idle run without actually rendering billions of audio samples.
// Compare the old, defined part of the countdown against the new one, including
// non-divisible last blocks, then prove idle stays idle past the old overflow.
static bool silenceCountdownRegression() {
    using skelly::philter::detail::advanceSilenceCountdown;
    for (const int rate : {44100, 48000, 96000, 192000}) {
        const int reset = rate / 5;
        int remaining = 0;
        std::int64_t reference = 0;
        for (int i = 0; i < 10000; ++i) {
            const int n = blockSizes[static_cast<std::size_t>(i % blockSizes.size())];
            const bool silent = i % 2000 != 0;
            reference = silent ? reference - n : reset;
            if (advanceSilenceCountdown(remaining, reset, n, silent) != (-n < reference) ||
                remaining != std::max<std::int64_t>(0, reference)) return false;
        }
        remaining = 0;
        // Every supported rate crosses INT_MIN in a sufficiently long session.
        constexpr int n = 512;
        const std::int64_t frames = static_cast<std::int64_t>(rate) * 60 * 60 * 16;
        for (std::int64_t done = 0; done < frames; done += n)
            if (advanceSilenceCountdown(remaining, reset, n, true) || remaining != 0) return false;
        if (!advanceSilenceCountdown(remaining, reset, n, false) || remaining != reset) return false;
        if (!advanceSilenceCountdown(remaining, reset, reset + 1, true) || remaining != 0) return false;
        if (advanceSilenceCountdown(remaining, reset, 1, true)) return false;
    }
    std::puts("silence countdown: four rates, 16-hour idle, exact final block and wake-up passed");
    return true;
}

int main() {
#if defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040u);
#endif
    if (!silenceCountdownRegression()) return 3;
    int cases = 0;
    for (int rate : {44100, 48000, 96000, 192000}) {
        if (!dryTransitions(rate) || !wetTransitions(rate)) return 1;
        cases += 2;
    }
    std::printf("native rack transition cases=%d observed_new=%zu\n", cases, allocations);
    return allocations == 0 ? 0 : 2;
}
