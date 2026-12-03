#pragma once
#include "NativeStackPreview.h"
#include <memory>
namespace skell::dsp {
// Prepared processor-owned native stages. No allocations or state parsing in render.
class NativeRack {
public:
    static constexpr int latency = research::NativeStackPreview::dryDelay;
    bool prepare(int sampleRate) {
        rate=sampleRate;
        // Only the vetted single-unit, 1x native configuration is enabled.
        skelly::philter::Doc d; d.version=12; d.versionWord=12;
        d.head.resize(24+33+5+1); d.tail={0};
        const int globals[]={128,128,128,4096,8192,1};
        for(int i=0;i<6;++i) d.setGlobal(i,globals[i]);
        d.setOption(4,-1); d.setOption(6,0); d.setOptionByte(28,1); d.setOptionByte(29,0);
        for(int k=0;k<8;++k) {
            auto& u=d.u[static_cast<std::size_t>(k)]; u.p={128,128,32,128,0,0,128,0,0,128,128,0};
            for(int j=0;j<8;++j) {
                auto& a=u.art[static_cast<std::size_t>(j)]; a.lfoKnobs={40000,0,0,0,0};
                for(auto& map:a.maps) map.pts={{0,(j==0||j==2||j==3)?.5:1.,0,0,{}}};
            }
            u.art[1].base=1; u.art[4].base=1; u.enabled=k==0; u.type=0; u.mode=1;
        }
        auto state=skelly::philter::parseRawState(skelly::philter::writeRawDoc(d));
        if(!state) return false;
        filter=std::make_unique<skelly::philter::Engine>(state);
        filter->setRate(rate); filter->setTempo(120); filter->setPlaying(true,0);
        filter->reserveHostFrames(research::NativeStackPreview::capacity);
        auto bank=lynx::grossbeat::factoryState(); bank.params[0]=1; bank.params[1]=15;
        beat=std::make_unique<lynx::grossbeat::Engine>();
        if(!beat->load(bank,96)) { filter.reset(); beat.reset(); return false; }
        beat->prepare(rate,research::NativeStackPreview::capacity,20.f); beat->setTempo(120); beat->start(0);
        stack.prepare(rate,0,0); stack.setFilterTarget(0,170,32); positioned=false; active=false; freePosition=0.; lastTempo=120.; validSamples=0;
        return true;
    }
    bool ready() const noexcept { return bool(filter) && bool(beat); }
    int64_t validHistory() const noexcept {return validSamples;}
    void invalidate() noexcept {active=false; positioned=false; validSamples=0;}
    void process(float* l,float* r,int frames,bool enabled,bool hostPlaying,double ppq,double bpm,
                 float beatMix,float filterMix,float cutoff,float resonance) noexcept {
        if(!ready() || frames<=0) return;
        if(!enabled) { invalidate(); return; }
        bpm=std::isfinite(bpm)?std::clamp(bpm,20.,400.):120.;
        const bool synced=hostPlaying&&std::isfinite(ppq)&&std::abs(ppq)<=1.e6;
        const double position=synced?ppq:freePosition;
        const double increment=bpm/(60.*rate);
        if(!active||!positioned||synced!=lastSynced||(synced&&std::abs(position-expected)>std::max(.0001,increment*2.))) {
            // Restart Beat history logically, rather than clearing its large ring in the callback.
            beat->resetHistory(position*96.);
            filter->resetHistory(position);
            stack.jump(*beat,*filter,position); validSamples=0;
        }
        active=true; positioned=true; lastSynced=synced; expected=position+frames*increment;
        freePosition=expected;
        if(std::abs(bpm-lastTempo)>1.e-7) { filter->setTempo(bpm); lastTempo=bpm; }
        stack.setBeatMix(beatMix); stack.setFilterMix(filterMix);
        stack.setFilterTarget(0,cutoff,resonance);
        for(int offset=0;offset<frames;) {
            const int n=std::min(research::NativeStackPreview::capacity,frames-offset);
            float* right=r?r+offset:mono.data();
            if(!r) std::copy_n(l+offset,n,right);
            stack.process(*beat,*filter,l+offset,right,n,position+offset*increment,bpm,1);
            offset+=n;
        }
        validSamples=std::min<int64_t>(validSamples+frames,1000000000LL);
    }
private:
    int rate=48000; bool active=false,positioned=false,lastSynced=false;
    double expected=0,freePosition=0,lastTempo=120;
    std::unique_ptr<skelly::philter::Engine> filter;
    std::unique_ptr<lynx::grossbeat::Engine> beat;
    research::NativeStackPreview stack;
    std::array<float,research::NativeStackPreview::capacity> mono{};
    int64_t validSamples=0;
};
}
