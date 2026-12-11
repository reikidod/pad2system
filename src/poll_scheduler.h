#pragma once
#include <algorithm>
#include <cstdint>
namespace pad2::timing {
struct WaitPlan { std::int64_t deadlineTicks=0; double waitMicroseconds=0.0; bool limited=false; };
class PollScheduler {
public:
 static constexpr double spinWindowMicroseconds=50.0;
 WaitPlan schedule(std::int64_t nowTicks,std::int64_t frequency,int hz) noexcept {
  if(hz<=0||frequency<=0){nextTick_=0;previousHz_=hz;return{};}
  if(hz!=previousHz_){nextTick_=0;previousHz_=hz;}
  const std::int64_t period=(std::max)(std::int64_t{1},frequency/hz);
  if(nextTick_==0||(nowTicks>nextTick_&&nowTicks-nextTick_>period*4))nextTick_=nowTicks;
  nextTick_+=period;
  const std::int64_t remaining=nextTick_-nowTicks;
  const double waitUs=remaining>0?static_cast<double>(remaining)*1000000.0/static_cast<double>(frequency):0.0;
  return{nextTick_,waitUs,true};
 }
 void reset() noexcept{nextTick_=0;previousHz_=0;}
private: std::int64_t nextTick_=0; int previousHz_=0;
};
} // namespace pad2::timing
