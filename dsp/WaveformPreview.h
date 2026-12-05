#pragma once
#include "SliceCapture.h"
#include <array>
#include <atomic>

namespace skell::dsp {
// Audio-thread-owned visual work. A complete snapshot is published only
// after all its bins have been evaluated, at most 40 bins per host block.
// No extra copy of the capture history, locks or allocations are needed.
class WaveformPreview {
public:
    static constexpr size_t bins = 160;
    static constexpr size_t binsPerBlock = 40;
    void reset() noexcept { active = false; queued = false; attached = false; next = 0; }
    void invalidate() noexcept { active = false; queued = true; next = 0; }
    void boundary() noexcept { queued = true; }
    void process(const SliceCapture& capture, bool visible,
                 std::array<std::atomic<float>, bins>& output) noexcept {
        if (!visible) { reset(); return; }
        if (!attached) { attached = true; queued = true; }
        if (active && !capture.previewAvailable(start, length)) { active = false; queued = true; }
        if (!active) {
            if (!queued) return;
            queued = false;
            start = capture.finishedStartPosition();
            length = capture.length();
            next = 0;
            if (length < 5) {
                for (auto& v : output) v.store(0.f, std::memory_order_relaxed);
                return;
            }
            if (!capture.previewAvailable(start, length)) return;
            active = true;
        }
        const auto end = std::min(bins, next + binsPerBlock);
        for (; next < end; ++next) {
            float peak = 0.f;
            for (int k = 0; k < 8; ++k) {
                const double idx = 3.0 + (length - 6.0) * (static_cast<double>(next) + k / 8.0) / bins;
                const auto position = start + std::clamp(idx, 2.0, static_cast<double>(length - 3));
                peak = std::max(peak, std::abs(capture.read(0, position)));
            }
            pending[next] = peak;
        }
        if (next == bins) {
            for (size_t i = 0; i < bins; ++i) output[i].store(pending[i], std::memory_order_relaxed);
            active = false;
        }
    }
private:
    std::array<float, bins> pending{};
    int64_t start = 0;
    int length = 0;
    size_t next = 0;
    bool active = false, queued = false, attached = false;
};
}
