#pragma once
#include "BoundedFilterModulation.h"
#include <array>
#include <cmath>
namespace skell::research {
// Experimental 32-frame latency adapter. Its input/output timeline is invariant
// to the host's callback partition; parameters are sampled on quantum starts.
// Transport messages and engine lifecycle are deliberately not handled here.
class FixedQuantumFilter {
public:
    static constexpr int latencySamples = BoundedFilterModulation::quantum;
    void prepare(int sampleRate) noexcept {
        rate=sampleRate; controller.prepare(sampleRate); used=0;
        input.fill(0.f); output.fill(0.f);
        for (auto& t : targets) t = Target{};
    }
    // Discard queued pre-seek audio; the native jump retains its own filter
    // history. Preserve requested targets, but restart control scheduling.
    void seek(skelly::philter::Engine& engine, double beats) noexcept {
        if (!std::isfinite(beats) || std::abs(beats)>1.e9) return;
        engine.jump(beats);
        controller.prepare(rate);
        used=0; latchedUnits=1; input.fill(0.f); output.fill(0.f);
    }
    void setTarget(int unit, double cutoff, double resonance) noexcept {
        if (unit < 0 || unit >= 8) return;
        auto& t=targets[static_cast<size_t>(unit)];
        if (std::isfinite(cutoff)) t.cutoff=cutoff;
        if (std::isfinite(resonance)) t.resonance=resonance;
    }
    void render(skelly::philter::Engine& engine, const float* in, float* out, int frames, int activeUnits) noexcept {
        activeUnits=std::clamp(activeUnits,1,8);
        for (int i=0;i<frames;++i) {
            if (used==0) {
                latchedUnits=activeUnits;
                for(int k=0;k<latchedUnits;++k) {
                    const auto& t=targets[static_cast<size_t>(k)];
                    controller.setTarget(k,t.cutoff,t.resonance);
                }
            }
            const auto p=static_cast<size_t>(2*used);
            // Read first so in-place stereo operation is safe.
            input[p]=std::isfinite(in[2*i])?in[2*i]:0.f;
            input[p+1]=std::isfinite(in[2*i+1])?in[2*i+1]:0.f;
            out[2*i]=output[p]; out[2*i+1]=output[p+1];
            if (++used==latencySamples) {
                controller.render(engine,input.data(),output.data(),latencySamples,latchedUnits);
                used=0;
            }
        }
    }
private:
    struct Target { double cutoff=64.,resonance=32.; };
    BoundedFilterModulation controller;
    std::array<Target,8> targets{};
    std::array<float,2*latencySamples> input{}, output{};
    int used=0, latchedUnits=1, rate=48000;
};
}
