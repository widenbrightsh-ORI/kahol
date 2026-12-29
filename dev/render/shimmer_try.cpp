// Plays a guitar (48 kHz stereo raw float) through one character of the SHIMMER pedal and writes the wet part alone as raw float
// stereo, for mixing and measuring. BLOOM and TONE are 0 to 1.
//   shimmer_try strings|airy|dark in.f32 out.f32 [bloom] [tone] [character to change to half way]
// Build: g++ -std=c++17 -O2 -I Source dev/render/shimmer_try.cpp -o /tmp/shimmer_try
#include "KaholDSP.h"
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
using namespace kahol;
static int named (const std::string& s) { return s == "airy" ? BloomAiry : s == "dark" ? BloomDark : BloomStrings; }
int main (int argc, char** argv)
{
    if (argc < 4) return 1;
    std::vector<float> in, out; float f[2];
    FILE* a = std::fopen (argv[2], "rb"); if (a == nullptr) return 1;
    while (std::fread (f, 4, 2, a) == 2) in.push_back (0.5f * (f[0] + f[1]));
    std::fclose (a); out.reserve (in.size() * 2);
    const float bloom = argc > 4 ? (float) std::atof (argv[4]) : 0.5f, tone = argc > 5 ? (float) std::atof (argv[5]) : 0.5f;
    auto s = std::make_unique<ShimmerPedal>(); s->prepare (48000); s->set (named (argv[1]), bloom, tone);
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (argc > 6 && i == in.size() / 2) s->set (named (argv[6]), bloom, tone);
        float l, r; s->tick (in[i], l, r); out.push_back (l); out.push_back (r);
    }
    const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("%s %.1f%% of a core\n", argv[1], 100 * took * 48000 / (double) in.size());
    FILE* b = std::fopen (argv[3], "wb"); std::fwrite (out.data(), 4, out.size(), b); std::fclose (b); return 0;
}
