#include "dsp/native/beat/core/GrossBeat.h"
#include <cstdio>
#include <cmath>
#include <array>
#include <chrono>
#include <algorithm>
#include <vector>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
using namespace lynx::grossbeat;
// This compares the original engine's 10 BPM reservation and the rack's
// restricted 20 BPM reservation, including a full wrap and seek.
// Use the same factory Beat slots as NativeRack. No musical algorithm changes.
int main(){
#if defined(__SSE__)
_mm_setcsr(_mm_getcsr() | 0x8040);
#endif
for(int sr:{44100,48000,96000,192000}){
 for(float bpm:{20.f,120.f,400.f}){
  Engine a,b; auto bank=factoryState();bank.params[0]=1;bank.params[1]=15;
  a.load(bank,96);b.load(bank,96);a.prepare(sr,512);b.prepare(sr,512,20.f);a.setTempo(bpm);b.setTempo(bpm);a.start(0);b.start(0);
  std::array<float,512> l{},r{},ll{},rr{};const auto bytesA=a.ringStorageBytes(), bytesB=b.ringStorageBytes();
  if(bytesB>=bytesA || bytesB*100>bytesA*51) return 4;
  double err=0;size_t different=0;std::uint64_t hash=14695981039346656037ull;const int total=sr*78;int64_t position=0;double tA=0,tB=0;
  for(int offset=0;offset<total;){int n=std::min(total-offset, (offset%3==0?127:512));if(offset<sr*40 && offset+n>=sr*40){position=sr*4;a.resetHistory(position*bpm*96./(60.*sr));b.resetHistory(position*bpm*96./(60.*sr));}
   for(int i=0;i<n;++i){l[i]=ll[i]=float(.4*std::sin((offset+i)*.01459));r[i]=rr[i]=float(.37*std::sin((offset+i)*.018731));}
   double ticks=position*bpm*96./(60.*sr);auto t=std::chrono::steady_clock::now();a.process(l.data(),r.data(),n,ticks);tA+=std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count();t=std::chrono::steady_clock::now();b.process(ll.data(),rr.data(),n,ticks);tB+=std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count();
   for(int i=0;i<n;++i){if(!std::isfinite(l[i])||!std::isfinite(ll[i])||!std::isfinite(r[i])||!std::isfinite(rr[i]))return 2;err=std::max({err,double(std::abs(l[i]-ll[i])),double(std::abs(r[i]-rr[i]))});different+=(l[i]!=ll[i])+(r[i]!=rr[i]);
   for(float v:{l[i],r[i]}){std::uint32_t bits=0;std::memcpy(&bits,&v,sizeof(bits));hash=(hash^bits)*1099511628211ull;}}offset+=n;position+=n;
  }std::printf("capacity rate=%d tempo=%.0f samples=%d max_error=%.9g unequal=%zu time_original_s=%.4f time_reduced_s=%.4f original_bytes=%zu reduced_bytes=%zu trace=%016llx\n",sr,bpm,total,err,different,tA,tB,bytesA,bytesB,(unsigned long long)hash);std::fflush(stdout);if(err!=0.0||different!=0)return 3;
 }
}
}
