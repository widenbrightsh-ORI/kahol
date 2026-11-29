// Renders factory presets through the C++ engine, using the guitar demo as the input. Output: 32-bit float stereo WAV.
#include "../../Source/KaholDSP.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
using namespace kahol;

static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    std::ofstream o (path, std::ios::binary);
    const uint32_t n = (uint32_t) L.size(), dataBytes = n * 2 * 4;
    auto u32 = [&] (uint32_t v) { o.write ((const char*) &v, 4); };
    auto u16 = [&] (uint16_t v) { o.write ((const char*) &v, 2); };
    o.write ("RIFF", 4); u32 (36 + dataBytes); o.write ("WAVE", 4);
    o.write ("fmt ", 4); u32 (16); u16 (3); u16 (2); u32 (sr); u32 (sr * 2 * 4); u16 (8); u16 (32);
    o.write ("data", 4); u32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i) { o.write ((const char*) &L[i], 4); o.write ((const char*) &R[i], 4); }
}

int main (int argc, char** argv)
{
    const char* outDir = argc > 1 ? argv[1] : ".";
    const char* wanted[] = { "Lift Push", "Tremolo Clean" };
    const double sr = 48000;
    std::ifstream f ("dev/lab/demo.f32", std::ios::binary | std::ios::ate);
    std::vector<float> demo ((size_t) f.tellg() / 4); f.seekg (0); f.read ((char*) demo.data(), (std::streamsize) (demo.size() * 4));
    for (const char* name : wanted)
    {
        const Preset* found = nullptr;
        for (const auto& pr : presets()) if (std::strcmp (pr.name, name) == 0) found = &pr;
        if (! found) { std::printf ("missing %s\n", name); continue; }
        Params p = applyPreset (*found, Params());
        Rig rig; rig.prepare (sr, 1); rig.setParams (p);
        const int n = (int) demo.size();
        std::vector<float> mono (demo), L ((size_t) n), R ((size_t) n);
        const int blk = 256;
        for (int i = 0; i < n; i += blk)
        {
            const int m = std::min (blk, n - i);
            rig.processFront (mono.data() + i, m);
            rig.processBack (mono.data() + i, L.data() + i, R.data() + i, m);
            rig.processMaster (L.data() + i, R.data() + i, m);
        }
        std::string file = std::string (outDir) + "/" + name + ".wav";
        for (auto& c : file) if (c == ' ') c = '_';
        writeWav (file, L, R, (int) sr);
        double peak = 0; for (int i = 0; i < n; ++i) peak = std::max (peak, (double) std::fabs (L[(size_t) i]));
        std::printf ("%s: %d samples, peak %.1f dBFS -> %s\n", name, n, 20 * std::log10 (peak + 1e-12), file.c_str());
    }
    return 0;
}
