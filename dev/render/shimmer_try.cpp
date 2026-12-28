// Plays a guitar (mono or left channel of a 48 kHz stereo raw float file) through the shimmer in the plugin today or one of the
// three trial characters in bloom.h. Writes the wet part alone as raw float stereo, for mixing and measuring.
//   shimmer_try today|strings|air|deep in.f32 out.f32
// Build: g++ -std=c++17 -O2 -I Source -I dev/render dev/render/shimmer_try.cpp -o /tmp/shimmer_try
#include "bloom.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
using namespace kahol;
int main (int argc, char** argv)
{
    if (argc < 4) return 1;
    const std::string which (argv[1]); std::vector<float> in, out; float f[2];
    FILE* a = std::fopen (argv[2], "rb"); if (a == nullptr) return 1;
    while (std::fread (f, 4, 2, a) == 2) in.push_back (0.5f * (f[0] + f[1]));
    std::fclose (a); out.reserve (in.size() * 2);
    const auto t0 = std::chrono::steady_clock::now();
    if (which == "today")
    {
        auto s = std::make_unique<Shimmer>(); s->prepare (48000); s->setDecay (0.65f);
        for (float x : in) { float l, r; s->tick (x, l, r); out.push_back (l); out.push_back (r); }
    }
    else
    {
        auto s = std::make_unique<Bloom>(); s->prepare (48000, which == "air" ? kAirBloom : which == "deep" ? kDeepBloom : kStringsBloom);
        for (float x : in) { float l, r; s->tick (x, l, r); out.push_back (l); out.push_back (r); }
    }
    const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("%s %.1f%% of a core\n", which.c_str(), 100 * took * 48000 / (double) in.size());
    FILE* b = std::fopen (argv[3], "wb"); std::fwrite (out.data(), 4, out.size(), b); std::fclose (b); return 0;
}
