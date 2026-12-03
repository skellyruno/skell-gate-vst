#pragma once
#include "FixedQuantumFilter.h"
namespace skell::research {
// Experimental dry alignment for the adapter's 32 samples only. Native
// oversampling/group delay must be measured before full plugin integration.
class AlignedFilterPreview {
public:
    static constexpr int latencySamples=FixedQuantumFilter::latencySamples;
    void prepare(int sampleRate, float initialMix=1.f) noexcept {
        wet.prepare(sampleRate); dry.fill(0.f); cursor=0;
        mix=target=std::isfinite(initialMix)?std::clamp(initialMix,0.f,1.f):1.f;
        step=1.f/std::max(1.f, .005f*std::clamp(sampleRate,8000,384000));
    }
    void setMix(float v) noexcept { if(std::isfinite(v)) target=std::clamp(v,0.f,1.f); }
    void setTarget(int unit,double cutoff,double resonance) noexcept { wet.setTarget(unit,cutoff,resonance); }
    void seek(skelly::philter::Engine& e,double beats) noexcept {
        if (!std::isfinite(beats)||std::abs(beats)>1.e9) return;
        wet.seek(e,beats); dry.fill(0.f);cursor=0;
    }
    void render(skelly::philter::Engine& e,const float* in,float* out,int frames,int units) noexcept {
        std::array<float,2*latencySamples> w{};
        while(frames>0) {
            const int n=std::min(frames,latencySamples);
            wet.render(e,in,w.data(),n,units);
            for(int i=0;i<n;++i){
                mix+=std::clamp(target-mix,-step,step);
                auto p=2*cursor;
                float l=std::isfinite(in[2*i])?in[2*i]:0.f;
                float r=std::isfinite(in[2*i+1])?in[2*i+1]:0.f;
                // Endpoints must not leak a nonfinite wet or dry value.
                out[2*i]=mix==0.f?dry[p]:mix==1.f?w[2*i]:dry[p]*(1.f-mix)+w[2*i]*mix;
                out[2*i+1]=mix==0.f?dry[p+1]:mix==1.f?w[2*i+1]:dry[p+1]*(1.f-mix)+w[2*i+1]*mix;
                dry[p]=l;dry[p+1]=r;cursor=(cursor+1)%latencySamples;
            }
            in+=2*n;out+=2*n;frames-=n;
        }
    }
private:
    FixedQuantumFilter wet;
    std::array<float,2*latencySamples> dry{};
    int cursor=0;
    float mix=1.f,target=1.f,step=1.f;
};
}
