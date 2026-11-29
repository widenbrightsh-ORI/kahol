#include "../Source/KaholDSP.h"
#include <chrono>
int main(){ for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) { auto t0=std::chrono::steady_clock::now(); kahol::Rig r; r.prepare(sr,2); auto t1=std::chrono::steady_clock::now(); kahol::Rig r2; r2.prepare(sr,2); auto t2=std::chrono::steady_clock::now(); std::printf("%.0f Hz: first prepare %.0f ms, next %.1f ms\n", sr, std::chrono::duration<double,std::milli>(t1-t0).count(), std::chrono::duration<double,std::milli>(t2-t1).count()); } }
