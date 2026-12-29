// Loudness of every amp over GAIN 0 to 10, so a voicing change can be given back in kTouchLevelDb and saved sounds stay as loud as they were.
// Build it twice and compare: once with -I at a folder holding the older KaholDSP.h (prints the old levels), once with -I Source:
//   /tmp/lv_old > old.txt && /tmp/lv_new old.txt
// The second run prints, per amp, the level tables to paste (current table plus the difference). The last row is kTouchStackLeadDb.
#define private public
#include "KaholDSP.h"
#undef private
#include <cstdio>
#include <random>
using namespace kahol;
static const double sr = 48000;

static std::vector<float> riff()
{
    std::vector<float> out ((size_t) (sr * 6), 0.0f);
    std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1, 1);
    const int roots[] = { 40, 43, 45, 47, 52, 50, 45, 55 };
    for (int k = 0; k < 20; ++k)
        for (int d : { 0, 7, 12 })
        {
            if (k % 4 == 3 && d != 12) continue;                                   // some single notes between the chords
            const double f = 440.0 * std::pow (2.0, (roots[k % 8] + d - 69) / 12.0);
            const int len = (int) (sr / f); std::vector<float> buf ((size_t) len);
            float z = 0; for (auto& v : buf) { z += 0.35f * (u (rng) - z); v = z; }
            const float vel = k % 3 == 0 ? 1.0f : 0.5f; float prev = 0; int i = 0;
            for (size_t s = (size_t) ((0.05 + k * 0.29) * sr); s < std::min (out.size(), (size_t) ((0.05 + k * 0.29 + 0.6) * sr)); ++s)
            { const float c = buf[(size_t) i]; buf[(size_t) i] = 0.998f * (0.8f * c + 0.2f * prev); prev = c; out[s] += vel * c; if (++i >= len) i = 0; }
        }
    float pk = 0; for (float v : out) pk = std::max (pk, std::fabs (v));
    for (auto& v : out) v *= fromDb (-8.0f) / pk;
    return out;
}
// broadcast style loudness weighting: lows out, a shelf on the upper mids
static double loudness (const Params& p, std::vector<float> x)
{
    Rig rig; rig.prepare (sr, 1); rig.setParams (p);
    for (size_t i = 0; i < x.size(); i += 256) rig.processFront (x.data() + i, (int) std::min<size_t> (256, x.size() - i));
    Biquad hp, hs; hp.set (Biquad::HP, sr, 60, -6); hs.set (Biquad::HS, sr, 1700, 0, 4);
    double e = 0; for (float v : x) { const double y = hs.tick (hp.tick (v)); e += y * y; }
    return 10 * std::log10 (e / (double) x.size());
}
int main (int argc, char** argv)
{
    std::FILE* old = argc > 1 ? std::fopen (argv[1], "r") : nullptr;
    struct A { const char* name; int amp, gain; bool lead; };
    const A amps[] = { { "GLASS", Glass, glassVol, false }, { "HEAD", Head, headGain, false }, { "EDGE", Edge, edgeGain, false }, { "STACK", Stack, stackGain, false },
                       { "RAZOR", Razor, razorGain, false }, { "IRON", Iron, ironGain, false }, { "VELVET", Velvet, velvetGain, false }, { "DKSTACK", HiStack, hstackGain, false },
                       { "STKLEAD", Stack, stackGain, true } };
    const auto x = riff();
    float crunch[6] {};
    for (const auto& a : amps)
    {
        std::printf ("%-8s", a.name);
        for (int g = 0; g < 6; ++g)
        {
            Params p; p.amp = a.amp; p.b[springOn] = false; p.b[stackLead] = a.lead; p.f[a.gain] = g / 5.0f;
            const double l = loudness (p, x);
            if (! old) { std::printf (" %7.2f", l); continue; }
            double was = 0; if (g == 0) (void) ! std::fscanf (old, "%*s"); (void) ! std::fscanf (old, "%lf", &was);
            const float d = (float) (was - l);
            if (a.amp == Stack && ! a.lead) crunch[g] = d;
            const float now = a.lead ? Rig::kTouchStackLeadDb[g] - crunch[g] : Rig::kTouchLevelDb[voxOf (a.amp)][g];
            std::printf (" %6.2ff,", now + d);
            if (std::getenv ("DIFF")) std::printf ("(%+.2f)", -d);
        }
        std::printf ("\n");
    }
    return 0;
}
