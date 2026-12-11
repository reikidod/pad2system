#pragma once
#include <algorithm>
#include <cstdint>
namespace pad2::metrics {
struct LoopMetrics {
 double loopAvg=0.0,loopMax=0.0,sendAvg=0.0,sendMax=0.0; int rate=0;
 double loopSum=0.0,loopMaxAcc=0.0,sendSum=0.0,sendMaxAcc=0.0; int loopN=0,sendN=0;
 std::int64_t lastTick=0,winStart=0;
 void onLoopTick(std::int64_t nowTicks,std::int64_t frequency) noexcept {
  if(frequency<=0)return;
  if(lastTick&&nowTicks>=lastTick){const double dt=static_cast<double>(nowTicks-lastTick)*1000.0/static_cast<double>(frequency);loopSum+=dt;loopMaxAcc=(std::max)(loopMaxAcc,dt);++loopN;}
  lastTick=nowTicks;if(!winStart)winStart=nowTicks;
  if(nowTicks>=winStart&&nowTicks-winStart>=frequency){rate=loopN;loopAvg=loopN?loopSum/loopN:0.0;loopMax=loopMaxAcc;sendAvg=sendN?sendSum/sendN:0.0;sendMax=sendMaxAcc;loopSum=loopMaxAcc=sendSum=sendMaxAcc=0.0;loopN=sendN=0;winStart=nowTicks;}
 }
 void onSend(double ms) noexcept{sendSum+=ms;sendMaxAcc=(std::max)(sendMaxAcc,ms);++sendN;}
};
} // namespace pad2::metrics
