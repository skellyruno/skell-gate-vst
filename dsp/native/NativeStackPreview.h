#pragma once
#include "beat/core/GrossBeat.h"
#include "AlignedFilterPreview.h"
#include <array>
#include <algorithm>
#include <cmath>
namespace skell::research {
// Research-only stacked native time/volume and filter stages. Caller loads
// and prepares both engines outside the callback, PPQ=96, Beat running.
// Nominal aligned dry delay, NOT total wet filter group delay.
class NativeStackPreview {
public:
 static constexpr int beatDelay=15, filterDelay=AlignedFilterPreview::latencySamples;
 static constexpr int dryDelay=beatDelay+filterDelay, capacity=512;
 void prepare(int sr,float beatMix=0.f,float filterMix=0.f) noexcept {
  rate=std::clamp(sr,8000,384000); filter.prepare(rate,filterMix);
  dry.fill(0);cursor=0; mix=target=sanitise(beatMix); step=1.f/std::max(1.f,.005f*rate);
 }
 void setBeatMix(float value) noexcept {if(std::isfinite(value))target=sanitise(value);}
 void setFilterMix(float value) noexcept {filter.setMix(value);}
 void setFilterTarget(int unit,double cutoff,double res) noexcept {filter.setTarget(unit,cutoff,res);}
 // Native Beat and filter history is not a cold reset. This clears only
 // wrapper latency queues; never allocate or re-prepare on the audio thread.
 void jump(lynx::grossbeat::Engine& beat,skelly::philter::Engine& philter,double ppq) noexcept {
  if(!std::isfinite(ppq)||std::abs(ppq)>1.e6)return;
  beat.jump(ppq*96.);filter.seek(philter,ppq);dry.fill(0);cursor=0;
 }
 void process(lynx::grossbeat::Engine& beat,skelly::philter::Engine& philter,float* l,float* r,int frames,double ppq,double bpm,int units) noexcept {
  if(!l||!r||frames<=0)return;
  if(!std::isfinite(ppq)||std::abs(ppq)>1.e6)ppq=0;
  bpm=std::isfinite(bpm)?std::clamp(bpm,10.,1000.):120.;
  beat.setTempo(static_cast<float>(bpm));
  for(int pos=0;pos<frames;){int n=std::min(capacity,frames-pos);
   for(int i=0;i<n;i++){
    const auto dl=finite(l[pos+i]),dr=finite(r[pos+i]);
    wetL[i]=dl;wetR[i]=dr;
    const int p=2*cursor;
    input[2*i]=dry[p];input[2*i+1]=dry[p+1];dry[p]=dl;dry[p+1]=dr;
    cursor=(cursor+1)%beatDelay;
   }
   beat.process(wetL.data(),wetR.data(),n,(ppq+pos*bpm/(60.*rate))*96.);
   for(int i=0;i<n;i++){
    mix+=std::clamp(target-mix,-step,step);
    input[2*i]=mix==0.f?input[2*i]:mix==1.f?finite(wetL[i]):input[2*i]*(1.f-mix)+finite(wetL[i])*mix;
    input[2*i+1]=mix==0.f?input[2*i+1]:mix==1.f?finite(wetR[i]):input[2*i+1]*(1.f-mix)+finite(wetR[i])*mix;
   }
   filter.render(philter,input.data(),output.data(),n,units);
   for(int i=0;i<n;i++){l[pos+i]=finite(output[2*i]);r[pos+i]=finite(output[2*i+1]);}
   pos+=n;
  }
 }
private:
 static float sanitise(float v) noexcept {return std::isfinite(v)?std::clamp(v,0.f,1.f):0.f;}
 static float finite(float v) noexcept {return std::isfinite(v)?v:0.f;}
 AlignedFilterPreview filter;
 std::array<float,2*beatDelay> dry{};
 std::array<float,capacity> wetL{},wetR{};
 std::array<float,2*capacity> input{},output{};
 int rate=48000,cursor=0;float mix=0,target=0,step=0;
};
}
