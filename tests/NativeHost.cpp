#include "../PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <numeric>
#if defined(__linux__)
#include <time.h>
#endif
static double threadCpu(){
#if defined(__linux__)
 timespec t{}; if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)==0)return double(t.tv_sec)+1.e-9*double(t.tv_nsec);
#endif
 return 0.;
}
static thread_local bool countNew=false;
static thread_local size_t allocs=0;
void* operator new(size_t n){if(countNew)++allocs; if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{std::free(p);} void operator delete[](void* p) noexcept{std::free(p);}
void operator delete(void* p,size_t) noexcept{std::free(p);} void operator delete[](void* p,size_t) noexcept{std::free(p);}
struct Head final : juce::AudioPlayHead {
    PositionInfo pos;
    juce::Optional<PositionInfo> getPosition()const override{return pos;}
    void at(int64_t sample,int rate,double tempo=120.,bool playing=true){pos.setBpm(tempo);pos.setIsPlaying(playing);pos.setTimeInSamples(sample);pos.setPpqPosition(double(sample)*tempo/(60.*rate));}
};
static void param(SkellGlitchAudioProcessor& p,const char* id,float v){auto* q=p.apvts.getParameter(id);if(!q)std::abort();q->setValueNotifyingHost(q->convertTo0to1(v));}
static float signal(int64_t n,int rate,int c){const double t=double(n)/rate;return float((.1+.45*std::exp(-10.*std::fmod(t,.125)))*(.6*std::sin((c?1193.:1382.3)*t)+.25*std::sin((c?3130.2:4310.265)*t)));}
static bool setup(SkellGlitchAudioProcessor& p,int rate,int channels,bool rack,int mode,bool sidechain=true) {
    auto layout=p.getBusesLayout();const auto main=channels==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo();
    layout.getChannelSet(true,0)=main;layout.getChannelSet(false,0)=main;
    layout.getChannelSet(true,1)=sidechain?juce::AudioChannelSet::stereo():juce::AudioChannelSet::disabled();
    if(!p.setBusesLayout(layout))return false;
    p.loadFactoryPreset(2);param(p,"mode",float(mode));param(p,"nativeRack",rack?1.f:0.f);p.prepareToPlay(rate,512);
    return p.getLatencySamples()==(rack?47:0);
}
static int parity(){
    int cases=0; double error=0,wetMin=1.; size_t observed=0;juce::MidiBuffer midi;
    for(int rate:{44100,48000,96000,192000})for(int mode=0;mode<3;++mode)for(int channels:{1,2}){
        SkellGlitchAudioProcessor base,merged;
        if(!setup(base,rate,channels,false,mode)||!setup(merged,rate,channels,true,mode))return 1;
        Head host;base.setPlayHead(&host);merged.setPlayHead(&host);
        juce::AudioBuffer<float> a(channels+2,512),b(channels+2,512);
        const int total=rate*2;std::vector<float> history(size_t(total*channels));
        int stage=-1,stageStart=0,block=0;double wetSum=0;int wetN=0;const auto startNew=allocs;
        constexpr int parts[]={1,17,127,257,512};
        for(int p=0;p<total;){
            const int next=std::min(3,2*p/rate);
            if(next!=stage){stage=next;stageStart=p;param(merged,"glitchMix",stage==1||stage==2?100:0);param(merged,"nativeFilterMix",stage==2?100:0);}
            const int n=std::min({parts[block++%5],total-p,std::max(1,(stage+1)*rate/2-p)});
            a.setSize(channels+2,n,false,false,true);b.setSize(channels+2,n,false,false,true);host.at(p,rate);
            for(int c=0;c<channels+2;++c)for(int i=0;i<n;++i){auto v=c<channels?signal(p+i,rate,c):.125f;a.setSample(c,i,v);b.setSample(c,i,v);}
            countNew=true;base.processBlock(a,midi);merged.processBlock(b,midi);countNew=false;
            for(int c=channels;c<channels+2;++c)for(int i=0;i<n;++i)if(b.getSample(c,i)!=.125f)return 2;
            for(int i=0;i<n;++i)for(int c=0;c<channels;++c){const auto j=size_t((p+i)*channels+c);history[j]=a.getSample(c,i);const float dry=p+i<47?0:history[j-size_t(47*channels)];const auto v=b.getSample(c,i);if(!std::isfinite(v))return 3;const auto e=double(v)-dry;
                if(stage==0||(stage==3&&p+i-stageStart>rate/50+47))error=std::max(error,std::abs(e));
                if(stage==1||stage==2){wetSum+=e*e;++wetN;}}
            p+=n;
        }
        wetMin=std::min(wetMin,std::sqrt(wetSum/std::max(wetN,1)));observed+=allocs-startNew;++cases;
        base.setPlayHead(nullptr);merged.setPlayHead(nullptr);
    }
    std::printf("native_processor_cases=%d max_dry_error=%.9g min_wet_delta=%.9g observed_new=%zu\n",cases,error,wetMin,observed);
    return error>1e-7||wetMin<1.e-5||observed!=0?4:0;
}
static int latencyAndSeek(){
    juce::MidiBuffer midi;int cases=0;
    for(int rate:{44100,48000,96000,192000})for(int aligned:{0,1}){
        SkellGlitchAudioProcessor p;p.loadFactoryPreset(2);param(p,"nativeRack",1);param(p,"glitchMix",100);param(p,"nativeFilterMix",100);param(p,"latencyMode",float(aligned));p.prepareToPlay(rate,127);
        const int latency=p.getLatencySamples();if(latency!=47+(aligned?int(std::round(rate*.25)):0))return 5;
        Head host;p.setPlayHead(&host);juce::AudioBuffer<float> b(2,127);int peak=-1;
        const int total=latency+512;
        for(int at=0;at<total;){const int n=std::min(127,total-at);b.setSize(2,n,false,false,true);b.clear();if(at==0)b.setSample(0,0,.5f);host.at(at,rate);p.processBlockBypassed(b,midi);
            for(int i=0;i<n;++i){const float x=b.getSample(0,i);if(x!=0){if(x!=.5f||peak>=0)return 6;peak=at+i;}if(b.getSample(1,i)!=0)return 7;}at+=n;}
        if(peak!=latency)return 8;
        // Wet processing first, then hard host bypass must use the ORIGINAL dry history immediately.
        for(int at=total;at<total+1024;){const int n=std::min(127,total+1024-at);b.setSize(2,n,false,false,true);host.at(at,rate);for(int i=0;i<n;++i)for(int c=0;c<2;++c)b.setSample(c,i,signal(at+i,rate,c));p.processBlock(b,midi);at+=n;}
        if(!aligned){const int at=total+1024;host.at(at,rate);b.setSize(2,127,false,false,true);for(int i=0;i<127;++i)for(int c=0;c<2;++c)b.setSample(c,i,signal(at+i,rate,c));p.processBlockBypassed(b,midi);for(int i=0;i<127;++i)for(int c=0;c<2;++c)if(b.getSample(c,i)!=signal(at+i-47,rate,c))return 9;}
        // Seek clears the native queues and raw bypass validity. No stale impulse/old program.
        host.at(rate*20,rate);b.clear();p.processBlockBypassed(b,midi);for(int i=0;i<b.getNumSamples();++i)for(int c=0;c<2;++c)if(b.getSample(c,i)!=0.f)return 10;
        // New session state and legacy defaults.
        juce::MemoryBlock state;p.getStateInformation(state);SkellGlitchAudioProcessor restored;restored.setStateInformation(state.getData(),int(state.getSize()));
        if(restored.apvts.getRawParameterValue("nativeRack")->load()!=1.f||restored.apvts.getRawParameterValue("glitchMix")->load()!=100.f)return 11;
        p.setPlayHead(nullptr);++cases;
    }
    std::printf("native_pdc_bypass_seek_state_cases=%d passed\n",cases);return 0;
}
static int stress(int rate){
    int count=rate==192000?2:4;constexpr int block=256,seconds=30;std::vector<std::unique_ptr<SkellGlitchAudioProcessor>> instances;
    Head host;juce::MidiBuffer midi;juce::AudioBuffer<float> b(2,block),input(2,block);std::vector<double> times;times.reserve(size_t(rate*seconds/block));
    for(int i=0;i<count;++i){auto p=std::make_unique<SkellGlitchAudioProcessor>();p->loadFactoryPreset(2);param(*p,"nativeRack",1);param(*p,"glitchMix",100);param(*p,"nativeFilterMix",100);p->prepareToPlay(rate,block);p->setPlayHead(&host);instances.push_back(std::move(p));}
    int misses=0,cpuMisses=0,warmupMisses=0;double peak=0,cpuMax=0;const auto startNew=allocs;
    for(int at=0;at+block<=rate*seconds;at+=block){host.at(at,rate);for(int i=0;i<block;++i)for(int c=0;c<2;++c)input.setSample(c,i,signal(at+i,rate,c));double elapsed=0,cpu=0;
        for(auto& p:instances){for(int c=0;c<2;++c)b.copyFrom(c,0,input,c,0,block);auto start=std::chrono::steady_clock::now();auto cpuStart=threadCpu();countNew=true;p->processBlock(b,midi);countNew=false;cpu+=threadCpu()-cpuStart;elapsed+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();for(int c=0;c<2;++c)for(int i=0;i<block;++i){const auto v=b.getSample(c,i);if(!std::isfinite(v))return 12;peak=std::max(peak,double(std::abs(v)));}}
        // Include startup in the deadline gate. The first 16 callbacks may
        // be reported separately, but must not be silently excluded.
        times.push_back(elapsed*1000);
        if(elapsed>double(block)/rate){++misses;if(at<16*block)++warmupMisses;}
        if(cpu>double(block)/rate)++cpuMisses;
        cpuMax=std::max(cpuMax,cpu*1000);
    }
    for(auto& p:instances)p->setPlayHead(nullptr);std::sort(times.begin(),times.end());
    std::printf("merged_stress rate=%d instances=%d seconds=%d callbacks=%zu median_ms=%.6f p95_ms=%.6f max_ms=%.6f misses=%d peak=%.7f observed_new=%zu cpu_misses=%d cpu_max_ms=%.6f warmup_misses=%d p99_ms=%.6f\n",rate,count,seconds,times.size(),times[times.size()/2],times[times.size()*95/100],times.back(),misses,peak,allocs-startNew,cpuMisses,cpuMax,warmupMisses,times[times.size()*99/100]);
    if(allocs!=startNew)return 13;
    // A failed deadline gate is a test failure, even if every sample is finite.
    return (misses>0||cpuMisses>0)?14:0;
}
int main(int argc,char**argv){juce::ScopedJuceInitialiser_GUI gui;if(argc>1)return stress(std::atoi(argv[1]));if(auto r=parity())return r;return latencyAndSeek();}
