#include "../src/dsp/TruePeakMonitor.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <algorithm>
using ocr::rupture::TruePeakMonitor;
int main(){
  constexpr double pi=3.14159265358979323846;
  TruePeakMonitor m;m.prepare();
  for(int i=0;i<2500;++i)m.process(.125f,.125f);
  assert(std::abs(m.peak()-.125f)<.0008f);
  m.reset();for(int i=0;i<300;++i)m.process(0,0);assert(m.peak()<1e-10f);
  // A high-frequency sine whose continuous-time peak falls between samples.
  m.prepare();
  float samplePeak=0;
  for(int n=0;n<16384;++n){float y=.9f*std::sin(float(2*pi*12000*n/48000.+.7853981633974483));
    samplePeak=std::max(samplePeak,std::abs(y));m.process(y,y);}
  assert(m.peak()>samplePeak+.05f);
  std::printf("12kHz sample peak %.6f / approx 4x peak %.6f\n",samplePeak,m.peak());
  assert(std::isfinite(m.peak())&&m.peak()<1.2f);
  // Monotone DC normalization and zero signal after reset.
  m.prepare();for(int i=0;i<4000;++i)m.process(-.25f,.15f);
  assert(std::abs(m.peak()-.25f)<.002f);
  std::puts("TruePeakMonitor Phase 06: PASS");
}
