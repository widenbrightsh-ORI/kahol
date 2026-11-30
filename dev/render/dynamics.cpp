// Touch and transparency measurements for every amp. Engine only (no ROOM, no master), built-in cabinet on, spring off.
//  - spread: output level difference between soft and hard picking of the same riff, input 18 dB apart (18 = fully linear)
//  - attack: how far the first 15 ms of a plucked note stands above its body (80 to 250 ms), output minus input, dB (0 = attack kept)
//  - THD at sine levels -36..0 dBFS (cabinet off): where the breakup starts and how gradually it grows
// Build: g++ -std=c++17 -O2 -I Source dev/render/dynamics.cpp -o /tmp/dyn && /tmp/dyn
// To compare with an older engine, point -I at a folder holding the older KaholDSP.h.
#include "KaholDSP.h"
#include <cstdio>
#include <random>
using namespace kahol;
static const double sr = 48000;

static std::vector<float> riff()
{
    std::vector<float> out ((size_t) (sr * 4.5), 0.0f);
    std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1, 1);
    const int roots[] = { 40, 43, 45, 47, 40, 38, 45, 52 };
    for (int k = 0; k < 16; ++k)
        for (int d : { 0, 7, 12 })
        {
            const double f = 440.0 * std::pow (2.0, (roots[k % 8] + d - 69) / 12.0);
            const int len = (int) (sr / f); std::vector<float> buf ((size_t) len);
            for (auto& v : buf) v = u (rng);
            const size_t start = (size_t) ((0.1 + k * 0.26) * sr);
            float prev = 0; int i = 0;
            for (size_t s = start; s < std::min (out.size(), start + (size_t) (0.5 * sr)); ++s)
            { const float c = buf[(size_t) i]; buf[(size_t) i] = 0.996f * 0.5f * (c + prev); prev = c; out[s] += c; if (++i >= len) i = 0; }
        }
    float pk = 0; for (float v : out) pk = std::max (pk, std::fabs (v));
    for (auto& v : out) v *= fromDb (-8.0f) / pk;
    return out;
}

static std::vector<float> run (const Params& p, std::vector<float> x)
{
    Rig rig; rig.prepare (sr, 1); rig.setParams (p);
    for (size_t i = 0; i < x.size(); i += 256) rig.processFront (x.data() + i, (int) std::min<size_t> (256, x.size() - i));
    return x;
}
static double rmsDb (const std::vector<float>& v, size_t a, size_t b)
{ double e = 0; for (size_t i = a; i < b; ++i) e += (double) v[i] * v[i]; return 10 * std::log10 (e / (double) (b - a) + 1e-20); }

static double thd (Params p, float levelDb)
{
    p.cabBypass = true;
    const double f = 196.0; const size_t n = (size_t) (sr * 0.6);
    std::vector<float> x (n);
    for (size_t i = 0; i < n; ++i) x[i] = fromDb (levelDb) * (float) std::sin (2 * kPi * f * i / sr);
    const auto y = run (p, x);
    const size_t a = (size_t) (sr * 0.3), b = a + (size_t) (sr * 0.25);   // 49 whole periods
    double e = 0, c1 = 0, s1 = 0;
    for (size_t i = a; i < b; ++i) { e += (double) y[i] * y[i]; c1 += y[i] * std::cos (2 * kPi * f * i / sr); s1 += y[i] * std::sin (2 * kPi * f * i / sr); }
    const double fund = 2 * (c1 * c1 + s1 * s1) / (double) (b - a);
    return 100.0 * std::sqrt (std::max (0.0, e - fund) / std::max (fund, 1e-20));
}

static double attack (const Params& p, float levelDb)
{
    std::vector<float> x ((size_t) (sr * 0.5), 0.0f);
    std::mt19937 rng (5); std::uniform_real_distribution<float> u (-1, 1);
    const int len = (int) (sr / 110.0); std::vector<float> buf ((size_t) len); for (auto& v : buf) v = u (rng);
    float prev = 0; int i = 0;
    for (auto& s : x) { const float c = buf[(size_t) i]; buf[(size_t) i] = 0.997f * 0.5f * (c + prev); prev = c; s = c; if (++i >= len) i = 0; }
    float pk = 0; for (float v : x) pk = std::max (pk, std::fabs (v)); for (auto& v : x) v *= fromDb (levelDb) / pk;
    std::vector<float> pad ((size_t) (sr * 0.2), 0.0f); pad.insert (pad.end(), x.begin(), x.end());
    const auto y = run (p, pad);
    const size_t o = (size_t) (sr * 0.2);
    auto ratio = [&] (const std::vector<float>& v) { return rmsDb (v, o, o + (size_t) (sr * 0.015)) - rmsDb (v, o + (size_t) (sr * 0.08), o + (size_t) (sr * 0.25)); };
    return ratio (y) - ratio (pad);
}

int main()
{
    const auto r = riff();
    struct A { const char* name; int amp; int gain; };
    const A amps[] = { { "GLASS", Glass, glassVol }, { "HEAD", Head, headGain }, { "EDGE", Edge, edgeGain }, { "STACK", Stack, stackGain },
                       { "RAZOR", Razor, razorGain }, { "IRON", Iron, ironGain }, { "VELVET", Velvet, velvetGain }, { "DKSTACK", HiStack, hstackGain } };
    std::printf ("amp     gain  level  spread  attack(soft/hard)   THD%% at -36 -30 -24 -18 -12 -6 0 dBFS\n");
    for (const auto& a : amps)
        for (float g : { 0.3f, 0.5f, 0.7f })
        {
            Params p; p.amp = a.amp; p.b[springOn] = false; p.f[a.gain] = g;
            std::vector<float> soft (r); for (auto& v : soft) v *= fromDb (-18.0f);
            const auto yh = run (p, r), ys = run (p, soft);
            const size_t s0 = r.size() / 8;
            const double lh = rmsDb (yh, s0, r.size()), ls = rmsDb (ys, s0, r.size());
            std::printf ("%-7s %4.1f %6.1f %6.1f   %5.1f / %5.1f      ", a.name, g * 10, lh, lh - ls, attack (p, -26), attack (p, -8));
            for (float l : { -36.f, -30.f, -24.f, -18.f, -12.f, -6.f, 0.f }) std::printf (" %5.1f", thd (p, l));
            std::printf ("\n");
        }
    return 0;
}
