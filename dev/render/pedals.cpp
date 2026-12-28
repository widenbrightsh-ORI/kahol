// Loudness of the pedals in front of the amp, each one alone, by knob position. For the level tables in KaholDSP.h and to see that
// no pedal jumps out or disappears anywhere on a knob.
//   pedals [guitar.f32]    guitar.f32: mono 48 kHz 32-bit float of a dry guitar; without it a plucked riff at -8 dBFS is used
// Build: g++ -std=c++17 -O2 -DKAHOL_TEST_PEDALS_ONLY -I Source dev/render/pedals.cpp -o /tmp/pedals
// Built with -DKAHOL_BASELINE against an older KaholDSP.h it prints the same rows, without what that version did not have.
#include "KaholDSP.h"
#include <cstdio>
#include <array>
#include <ctime>
#include <random>
#include <thread>
using namespace kahol;
static const double base = 48000;
static const int os = 4;

static std::vector<float> riff()
{
    std::vector<float> out ((size_t) (base * 4.5), 0.0f);
    std::mt19937 rng (3); std::uniform_real_distribution<float> u (-1, 1);
    const int roots[] = { 40, 43, 45, 47, 40, 38, 45, 52 };
    for (int k = 0; k < 16; ++k)
        for (int d : { 0, 7, 12 })
        {
            const int len = (int) (base / (440.0 * std::pow (2.0, (roots[k % 8] + d - 69) / 12.0)));
            std::vector<float> buf ((size_t) len); for (auto& v : buf) v = u (rng);
            float prev = 0; int i = 0;
            for (size_t s = (size_t) ((0.1 + k * 0.26) * base), e = std::min (out.size(), s + (size_t) (0.5 * base)); s < e; ++s)
            { const float c = buf[(size_t) i]; buf[(size_t) i] = 0.996f * 0.5f * (c + prev); prev = c; out[s] += c; if (++i >= len) i = 0; }
        }
    float pk = 0; for (float v : out) pk = std::max (pk, std::fabs (v));
    for (auto& v : out) v *= fromDb (-8.0f) / pk;
    return out;
}

// broadcast style weighting: lows out, a shelf on the upper mids
static double loudness (const Params& p, const std::vector<float>& x, double* cpu)
{
    Rig rig; rig.prepare (base, os); rig.setParams (p);
    const double sr = base * os;
    Biquad lp, hp, hs; lp.set (Biquad::LP, sr, 18000, -3); hp.set (Biquad::HP, sr, 60, -6); hs.set (Biquad::HS, sr, 1700, 0, 4);
    std::vector<float> y (x.size() * os);
    for (size_t i = 0; i < y.size(); ++i) y[i] = (float) lp.tick (x[i / os]);
    timespec t0, t1; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t0);
    for (size_t i = 0; i < y.size(); i += 256) rig.processFront (y.data() + i, (int) std::min<size_t> (256, y.size() - i));
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t1);
    if (cpu) *cpu = 100.0 * ((double) (t1.tv_sec - t0.tv_sec) + 1e-9 * (double) (t1.tv_nsec - t0.tv_nsec)) / ((double) x.size() / base);
    double e = 0; for (float v : y) { const double z = hs.tick (hp.tick (v)); e += z * z; }
    return 10 * std::log10 (e / (double) y.size());
}

int main (int argc, char** argv)
{
    std::vector<float> x;
    if (argc > 1) { if (auto* f = std::fopen (argv[1], "rb")) { float v; while (std::fread (&v, 4, 1, f) == 1) x.push_back (v); std::fclose (f); } }
    else x = riff();

    struct Row { std::string name; Params p; int knob; };
    std::vector<Row> rows;
    auto add = [&rows] (const char* name, int on, int knob, std::vector<PresetF> f = {}, std::vector<PresetB> b = {})
    { Row r { name, Params(), knob }; r.p.b[on] = true; for (auto& v : f) r.p.f[v.id] = v.v; for (auto& v : b) r.p.b[v.id] = v.v; rows.push_back (r); };
    rows.push_back ({ "dry", Params(), inGate });
    add ("AMBER gain", amberOn, amberGain); add ("AMBER treble", amberOn, amberTreble);
    add ("MID gain", duoOn, duoGain); add ("MID tone", duoOn, duoTone);
    add ("CRY auto, peak", cryOn, cryPeak, {}, { { cryAuto, true } }); add ("CRY position", cryOn, cryPos);
    add ("SWEEP up, sens", sweepOn, sweepSens); add ("SWEEP up, peak", sweepOn, sweepPeak);
    add ("SWEEP down, sens", sweepOn, sweepSens, {}, { { sweepDown, true } }); add ("SWEEP up HI, sens", sweepOn, sweepSens, {}, { { sweepHi, true } });
    add ("PHASE depth", phaseOn, phaseDepth); add ("PHASE regen", phaseOn, phaseRegen);
    add ("VIBE chorus", vibeOn, vibeInt); add ("VIBE vibrato", vibeOn, vibeInt, {}, { { vibeVib, true } });
    add ("OCTA sub alone", octaOn, octaSub, { { octaDry, 0 } }); add ("OCTA up alone", octaOn, octaUp, { { octaDry, 0 }, { octaSub, 0 } });
    add ("SLAP repeats", slapOn, slapFb); add ("SLAP blend", slapOn, slapBlend);
   #ifndef KAHOL_BASELINE
    add ("SWEEP voice", sweepOn, sweepVoice);
    add ("FUZZ germ, fuzz", fuzzOn, fuzzAmt); add ("FUZZ germ, bias", fuzzOn, fuzzBias);
    add ("FUZZ sil, fuzz", fuzzOn, fuzzAmt, {}, { { fuzzSi, true } }); add ("FUZZ sil, bias", fuzzOn, fuzzBias, {}, { { fuzzSi, true } });
   #endif
    std::vector<std::array<double, 7>> out (rows.size());
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < 4; ++t) pool.emplace_back ([&, t] { for (size_t r = t; r < rows.size(); r += 4) for (int g = 0; g < 6; ++g)
    { Params p = rows[r].p; p.f[rows[r].knob] = g / 5.0f; out[r][(size_t) g] = loudness (p, x, &out[r][6]); } });
    for (auto& t : pool) t.join();
    for (size_t r = 0; r < rows.size(); ++r)
    { std::printf ("%-20s", rows[r].name.c_str()); for (int g = 0; g < 6; ++g) std::printf (" %7.2f", out[r][(size_t) g]); std::printf ("   cpu %.1f%%\n", out[r][6]); }
    return 0;
}
