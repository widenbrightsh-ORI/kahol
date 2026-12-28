// Checks on the order of the signal chain, engine only.
//   order_test dump <file>   writes a fingerprint of every factory sound, with knobs moving half way through. Build it against two
//                            versions of KaholDSP.h and compare the files: in the standard order they must not differ.
//   order_test               the checks themselves: the order is heard, a change does not click, a split run equals a whole one.
// Build: g++ -std=c++17 -O2 -I Source dev/render/order_test.cpp -o /tmp/order_test
#include "KaholDSP.h"
#include <cstdio>
#include <fstream>
#include <random>
using namespace kahol;

static const double sr = 48000;

static std::vector<float> plucks (int n)
{
    std::vector<float> out ((size_t) n, 0.0f);
    std::mt19937 rng (5); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const double hz[] = { 82.4, 123.5, 196.0, 110.0, 329.6 };
    for (int e = 0; e * 9600 < n; ++e)
    {
        std::vector<float> s ((size_t) (sr / hz[e % 5])); for (auto& v : s) v = 0.35f * u (rng);
        size_t k = 0; float prev = 0;
        for (int i = e * 9600; i < std::min (n, (e + 2) * 9600); ++i) { const float c = s[k]; s[k] = 0.498f * (c + prev); prev = c; out[(size_t) i] += c; if (++k >= s.size()) k = 0; }
    }
    return out;
}

static void render (Rig& rig, const std::vector<float>& in, size_t from, size_t to, int block, std::vector<float>& L, std::vector<float>& R)
{
    std::vector<float> m (in); L.resize (in.size()); R.resize (in.size());
    for (size_t i = from; i < to; i += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, to - i);
        rig.processFront (m.data() + i, n); rig.processBack (m.data() + i, L.data() + i, R.data() + i, n); rig.processMaster (L.data() + i, R.data() + i, n);
    }
}

int main (int argc, char** argv)
{
    const auto in = plucks (48000);
    if (argc > 2)
    {
        std::ofstream f (argv[2]);
        int index = 0;
        for (const auto& pr : presets())
            for (int all = 0; all < 2; ++all, ++index)
            {
                Params p = applyPreset (pr, Params());
                if (all) for (int b : { octaOn, cryOn, liftOn, sweepOn, amberOn, duoOn, phaseOn, vibeOn, slapOn, compOn, tremOn, springOn, chorusOn, echoOn }) p.b[b] = true;
                Rig rig; rig.prepare (sr, 2); rig.setParams (p);
                std::vector<float> L, R;
                render (rig, in, 0, 24000, 111, L, R);
                std::mt19937 rng ((unsigned) index); std::uniform_real_distribution<float> u (0.0f, 1.0f);
                for (int i = 0; i < NF; ++i) if (i != inGain && i != outMaster && u (rng) < 0.5f) p.f[i] = u (rng);
                for (int i = 0; i < NB; ++i) if (u (rng) < 0.3f) p.b[i] = ! p.b[i];
                rig.setParams (p);
                std::vector<float> L2, R2; render (rig, in, 24000, 48000, 111, L2, R2);
                std::uint64_t h = 1469598103934665603ull;
                auto eat = [&h] (float v) { std::uint32_t w; std::memcpy (&w, &v, 4); h = (h ^ w) * 1099511628211ull; };
                for (size_t i = 0; i < 24000; ++i) { eat (L[i]); eat (R[i]); }
                for (size_t i = 24000; i < 48000; ++i) { eat (L2[i]); eat (R2[i]); }
                f << pr.name << (all ? " +all " : " ") << h << "\n";
            }
        return 0;
    }

   #ifdef KAHOL_BASELINE
    return 0;
   #else
    int failures = 0;
    auto check = [&failures] (const char* what, bool ok, double a = 0, double b = 0) { if (! ok) ++failures; std::printf ("%-64s %s  (%.4g, %.4g)\n", what, ok ? "ok" : "FAILED", a, b); };
    auto rmsDiff = [] (const std::vector<float>& a, const std::vector<float>& b) { double d = 0, s = 1e-20; for (size_t i = 0; i < a.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); s += a[i] * a[i]; } return std::sqrt (d / s); };
    auto run = [&] (const Params& p, std::vector<float>& L, std::vector<float>& R) { Rig rig; rig.prepare (sr, 2); rig.setParams (p); render (rig, in, 0, in.size(), 128, L, R); };

    std::vector<float> aL, aR, bL, bR;
    {   // a wah before and after a drive are different sounds
        Params p; p.b[cryOn] = p.b[duoOn] = true; run (p, aL, aR);
        std::swap (p.pedals[PedalCry], p.pedals[PedalDuo]); run (p, bL, bR);
        const double d = rmsDiff (aL, bL); check ("CRY after DUO sounds different from CRY before DUO", d > 0.05, d);
    }
    {   // pedals that are off change nothing wherever they stand
        Params p; p.b[duoOn] = true; run (p, aL, aR);
        std::swap (p.pedals[PedalOcta], p.pedals[PedalSlap]); std::swap (p.pedals[PedalLift], p.pedals[PedalDuo]); run (p, bL, bR);
        const double d = rmsDiff (aL, bL); check ("moving pedals that are off changes nothing", d == 0.0, d);
    }
    {   // every pair of neighbouring effects in both orders: finite, and in stereo where it should be
        bool finite = true; double least = 1e9; std::mt19937 rng (3);
        for (int t = 0; t < 40; ++t)
        {
            Params p; for (int b : { compOn, tremOn, springOn, chorusOn, echoOn, shimOn, liftOn, sweepOn, slapOn, octaOn, vibeOn, fuzzOn }) p.b[b] = true;
            p.f[echoFb] = p.f[slapFb] = 1.0f;
            std::shuffle (p.effects, p.effects + NumEffects, rng); std::shuffle (p.pedals, p.pedals + NumPedals, rng);
            run (p, bL, bR); double e = 0; for (size_t i = 0; i < bL.size(); ++i) { finite = finite && std::isfinite (bL[i]) && std::isfinite (bR[i]); e += std::fabs (bL[i] - bR[i]); }
            least = std::min (least, e);
        }
        check ("40 random orders stay finite, CHORUS keeps its width", finite && least > 1.0, least);
    }
    {   // the row in two runs, as the wrapper does around ROOM, equals the row in one, with the knobs moving
        double worst = 0;
        for (int cut = 0; cut <= NumEffects; ++cut)
        {
            Params p; for (int b : { compOn, tremOn, chorusOn, echoOn }) p.b[b] = true;
            Rig one, two; for (auto* r : { &one, &two }) { r->prepare (sr, 1); r->setParams (p); }
            for (size_t i = 0; i + 100 <= in.size(); i += 100)
            {
                if (i == 20000) { p.f[echoTime] = 0.2f; p.f[tremDepth] = 1.0f; p.b[springOn] = false; p.f[chorusMix] = 1.0f; one.setParams (p); two.setParams (p); }
                if (i == 30000) { p.b[springOn] = true; p.b[compOn] = false; one.setParams (p); two.setParams (p); }
                float l[100], r[100], l2[100], r2[100];
                one.processBack (in.data() + i, l, r, 100);
                std::copy (in.data() + i, in.data() + i + 100, l2); std::copy (l2, l2 + 100, r2);
                two.beginBack(); two.processEffects (0, cut, l2, r2, 100); two.processEffects (cut, NumEffects - cut, l2, r2, 100);
                for (int k = 0; k < 100; ++k) worst = std::max (worst, (double) std::max (std::fabs (l[k] - l2[k]), std::fabs (r[k] - r2[k])));
            }
        }
        check ("two runs around ROOM equal one run", worst == 0.0, worst);
    }
    {   // changing the order while a note rings: no step in the output bigger than the music itself makes
        for (int row = 0; row < 2; ++row)
        {
            Params p; for (int b : { cryOn, duoOn, compOn, echoOn, tremOn }) p.b[b] = true;
            if (row == 1) p.b[cryOn] = p.b[duoOn] = false;   // the effects alone
            std::vector<float> tone (48000); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.2f * (float) std::sin (2 * kPi * 110.0 * (double) i / sr);
            Rig rig; rig.prepare (sr, 2); rig.setParams (p); render (rig, tone, 0, 30000, 64, aL, aR);
            const Params before = p; (void) before;
            if (row == 0) std::swap (p.pedals[PedalCry], p.pedals[PedalDuo]); else std::reverse (p.effects, p.effects + NumEffects);
            const float last = aL[29999];
            rig.setParams (p); render (rig, tone, 30000, 48000, 64, bL, bR);
            // compare in the second difference, where a click stands out from a tone
            double steady = 0, change = 0;
            for (size_t i = 20000; i < 29990; ++i) steady = std::max (steady, (double) std::fabs (aL[i + 1] - 2 * aL[i] + aL[i - 1]));
            for (size_t i = 30001; i < 32000; ++i) change = std::max (change, (double) std::fabs (bL[i + 1] - 2 * bL[i] + bL[i - 1]));
            double after = 0; for (size_t i = 40000; i < 47990; ++i) after = std::max (after, (double) std::fabs (bL[i + 1] - 2 * bL[i] + bL[i - 1]));
            check (row == 0 ? "a new pedal order does not click" : "a new effects order does not click", change < 1.6 * std::max (steady, after) && std::fabs (bL[30000] - last) < 0.2f, change, std::max (steady, after));
        }
    }
    std::printf (failures ? "%d FAILED\n" : "ALL OK\n", failures);
    return failures;
   #endif
}
