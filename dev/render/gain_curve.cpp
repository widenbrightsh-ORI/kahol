// Gain curve of a preset: output level against input level at fixed steps. The point where the slope falls below 1 is where the breakup starts.
#include "../../Source/KaholDSP.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <cmath>
using namespace kahol;

static double rmsDb (const std::vector<float>& v, size_t from)
{
    double e = 0; size_t n = 0;
    for (size_t i = from; i < v.size(); ++i) { e += (double) v[i] * v[i]; ++n; }
    return 10 * std::log10 (e / (double) n + 1e-20);
}

int main (int argc, char** argv)
{
    const char* wanted = argc > 1 ? argv[1] : "Lift Push";
    const double sr = 48000;
    std::ifstream f ("dev/lab/demo.f32", std::ios::binary | std::ios::ate);
    std::vector<float> demo ((size_t) f.tellg() / 4); f.seekg (0); f.read ((char*) demo.data(), (std::streamsize) (demo.size() * 4));
    const Preset* found = nullptr;
    for (const auto& pr : presets()) if (std::strcmp (pr.name, wanted) == 0) found = &pr;
    if (! found) { std::printf ("missing preset\n"); return 1; }
    const size_t n = demo.size(), skip = n / 4;   // skip the first quarter so the settle time is out of the measurement
    std::printf ("%s\n in dB    out dB   slope vs previous step\n", wanted);
    double prevIn = 0, prevOut = 0; bool first = true;
    for (int stepDb = -12; stepDb <= 24; stepDb += 6)
    {
        const float g = (float) std::pow (10.0, stepDb / 20.0);
        std::vector<float> mono (n), L (n), R (n);
        for (size_t i = 0; i < n; ++i) mono[i] = demo[i] * g;
        Rig rig; rig.prepare (sr, 1); rig.setParams (applyPreset (*found, Params()));
        const int blk = 256;
        for (size_t i = 0; i < n; i += blk)
        {
            const int m = (int) std::min<size_t> (blk, n - i);
            rig.processFront (mono.data() + i, m);
            rig.processBack (mono.data() + i, L.data() + i, R.data() + i, m);
            rig.processMaster (L.data() + i, R.data() + i, m);
        }
        const double inDb = rmsDb (mono, skip), outDb = rmsDb (L, skip);
        if (first) std::printf (" %6.1f  %7.1f\n", inDb, outDb);
        else std::printf (" %6.1f  %7.1f   %.2f\n", inDb, outDb, (outDb - prevOut) / (inDb - prevIn));
        prevIn = inDb; prevOut = outDb; first = false;
    }
    return 0;
}
