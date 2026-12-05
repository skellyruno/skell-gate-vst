#pragma once
#include "filter/core/LovePhilter.h"
#include <algorithm>
#include <array>
#include <cmath>

// Experimental host-side control scheduler. Does not alter the native kernel.
// Owner must prepare the engine and reserve enough frames before render.
// Not a full-scale safety guarantee: restricted resonance is a preview policy.
namespace skell::research {
class BoundedFilterModulation {
public:
    static constexpr int quantum = 32;
    void prepare(int sampleRate) noexcept {
        sr = std::clamp(sampleRate, 8000, 384000);
        coefficient = 1.0 - std::exp(-quantum / (sr * .015));
        remaining = 0;
        for (auto& u : units) u = Unit{};
    }
    void setTarget(int unit, double cutoff, double resonance) noexcept {
        if (unit < 0 || unit >= 8) return;
        auto& u = units[static_cast<size_t>(unit)];
        if (std::isfinite(cutoff)) u.tc = std::clamp(cutoff, 0., 255.);
        if (std::isfinite(resonance)) u.tr = std::clamp(resonance, 0., 48.);
    }
    // Advance at fixed sample boundaries, independent of host callback size.
    void render(skelly::philter::Engine& engine, const float* in, float* out, int frames, int activeUnits) noexcept {
        activeUnits = std::clamp(activeUnits, 1, 8);
        while (frames > 0) {
            if (remaining == 0) {
                remaining = quantum;
                for (int k = 0; k < activeUnits; ++k) {
                    auto& u = units[static_cast<size_t>(k)];
                    u.c += (u.tc - u.c) * coefficient;
                    u.r += (u.tr - u.r) * coefficient;
                    const int c = static_cast<int>(std::lround(u.c));
                    const int r = static_cast<int>(std::lround(u.r));
                    if (c != u.lastC) engine.setParam(skelly::philter::flIndexOf(8+5*k), c);
                    if (r != u.lastR) engine.setParam(skelly::philter::flIndexOf(9+5*k), r);
                    u.lastC = c; u.lastR = r;
                }
            }
            const int n = std::min(frames, remaining);
            engine.render(in, out, n);
            in += 2*n; out += 2*n; frames -= n; remaining -= n;
        }
    }
private:
    struct Unit { double c=64.,r=32.,tc=64.,tr=32.; int lastC=-1,lastR=-1; };
    std::array<Unit,8> units{};
    int sr=48000, remaining=0;
    double coefficient=0.;
};
}
