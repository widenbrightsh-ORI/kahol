// Gain build-up and clarity of every amp, engine only, at the plugin's real internal rate (4 x 48 kHz), built-in cabinet on.
//  - build-up: distortion (THD %, cabinet off) of a 196 Hz sine at GAIN 0 to 10, for soft, medium and hard playing
//  - own:   two notes a major third apart, each with a string-like series of partials. How far the two notes' own harmonics stand
//           above everything the amp adds between them (intermodulation), dB. Higher is clearer: the notes stay separate.
//  - low:   the same intermodulation below the lower note only, dB relative to the notes (lower is less mud)
//  - alias: energy of a 1.3 kHz sine that lands off its harmonics below 16 kHz, dB relative to the sine's output
//  - hold:  level a plucked note loses between 0.2 s and 2 s, output, dB (smaller is more sustain; the input loses the number in the title)
//  - cpu:   share of one core for this amp alone, input to cabinet
// Build: g++ -std=c++17 -O2 -I Source dev/render/clarity.cpp -o /tmp/clarity && /tmp/clarity
// To compare with an older engine, point -I at a folder holding the older KaholDSP.h.
#include "KaholDSP.h"
#include <chrono>
#include <cstdio>
#include <random>
using namespace kahol;
static const int kOs = 4;
static const double sr = 48000.0 * kOs;
static const int N = 1 << 17;                    // analysis length, 1.46 Hz per bin
static const double binHz = sr / N;
static int binOf (double f) { return (int) std::lround (f / binHz); }

static std::vector<float> run (const Params& p, std::vector<float> x)
{
    Rig rig; rig.prepare (48000, kOs); rig.setParams (p);
    for (size_t i = 0; i < x.size(); i += 256) rig.processFront (x.data() + i, (int) std::min<size_t> (256, x.size() - i));
    return x;
}
// power per bin of the last N samples (the tones sit on exact bins, so no window is needed)
static std::vector<double> spectrum (const std::vector<float>& y)
{
    std::vector<float> re (y.end() - N, y.end()), im ((size_t) N, 0.0f);
    fftInPlace (re, im, false);
    std::vector<double> e ((size_t) N / 2);
    for (size_t i = 0; i < e.size(); ++i) e[i] = (double) re[i] * re[i] + (double) im[i] * im[i];
    return e;
}
static double thd (Params p, float levelDb)
{
    p.cabBypass = true;
    const int k = binOf (196.0);
    std::vector<float> x ((size_t) (N * 2));
    for (size_t i = 0; i < x.size(); ++i) x[i] = fromDb (levelDb) * (float) std::sin (2 * kPi * k * (double) (i % N) / N);
    const auto e = spectrum (run (p, x));
    double h = 0; for (int m = 2; m * k < binOf (20000); ++m) h += e[(size_t) (m * k)];
    return 100.0 * std::sqrt (h / e[(size_t) k]);
}
static double alias (const Params& p, float levelDb)
{
    const int k = binOf (1318.5) | 1;
    std::vector<float> x ((size_t) (N * 2));
    for (size_t i = 0; i < x.size(); ++i) x[i] = fromDb (levelDb) * (float) std::sin (2 * kPi * k * (double) (i % N) / N);
    const auto e = spectrum (run (p, x));
    double off = 0, on = 0;
    for (int b = binOf (40); b < binOf (16000); ++b) { const int r = b % k; if (r < 2 || r > k - 2) on += e[(size_t) b]; else off += e[(size_t) b]; }
    return 10 * std::log10 (off / on + 1e-20);
}
static void clarity (const Params& p, float levelDb, double rootHz, double& own, double& low)
{
    const int k1 = binOf (rootHz), k2 = binOf (rootHz * 1.2599);
    std::vector<float> one ((size_t) N, 0.0f), x ((size_t) (N * 2));
    float pk = 0;
    for (size_t i = 0; i < one.size(); ++i)
    {
        double s = 0;
        for (int k : { k1, k2 }) for (int m = 1; m <= 12; ++m) s += std::pow (m, -1.2) * std::sin (2 * kPi * (double) (((long long) k * m * (long long) i) % N) / N + m * m * 0.7 + k);
        one[i] = (float) s; pk = std::max (pk, std::fabs (one[i]));
    }
    for (size_t i = 0; i < x.size(); ++i) x[i] = one[i % (size_t) N] * fromDb (levelDb) / pk;
    const auto e = spectrum (run (p, x));
    double on = 0, off = 0, sub = 0;
    for (int b = binOf (40); b < binOf (8000); ++b)
    {
        const auto near = [b] (int k) { const int r = b % k; return b >= k - 1 && (r <= 1 || r >= k - 1); };
        if (near (k1) || near (k2)) on += e[(size_t) b]; else { off += e[(size_t) b]; if (b < k1) sub += e[(size_t) b]; }
    }
    own = 10 * std::log10 (on / (off + 1e-20)); low = 10 * std::log10 (sub / on + 1e-20);
}
static std::vector<float> pluck (double f, double seconds, float peakDb)
{
    const int len = (int) (sr / f), lead = (int) (sr * 0.3);
    std::mt19937 rng (5); std::uniform_real_distribution<float> u (-1, 1);
    std::vector<float> buf ((size_t) len), out ((size_t) lead, 0.0f);
    float z = 0; for (auto& v : buf) { z += 0.12f * (u (rng) - z); v = z; }      // picked, not noisy
    float prev = 0, pk = 0; int i = 0;
    for (size_t s = 0; s < (size_t) (sr * seconds); ++s)
    { const float c = buf[(size_t) i]; buf[(size_t) i] = 0.9985f * (0.85f * c + 0.15f * prev); prev = c; out.push_back (c); pk = std::max (pk, std::fabs (c)); if (++i >= len) i = 0; }
    for (auto& v : out) v *= fromDb (peakDb) / pk;
    return out;
}
static double fall (const std::vector<float>& y)
{
    const auto lv = [&y] (double t) { double e = 0; const size_t a = (size_t) (sr * (0.3 + t)), n = (size_t) (sr * 0.1); for (size_t i = a; i < a + n; ++i) e += (double) y[i] * y[i]; return 10 * std::log10 (e + 1e-20); };
    return lv (0.2) - lv (2.0);
}

int main (int argc, char** argv)
{
    const int only = argc > 1 ? std::atoi (argv[1]) : -1;   // one amp (0 to 8) by index, so the list can run in parallel
    struct A { const char* name; int amp; int gain; };
    const A amps[] = { { "GLASS", Glass, glassVol }, { "HEAD", Head, headGain }, { "EDGE", Edge, edgeGain }, { "STACK", Stack, stackGain }, { "STK LEAD", Stack, stackGain },
                       { "RAZOR", Razor, razorGain }, { "IRON", Iron, ironGain }, { "VELVET", Velvet, velvetGain }, { "DKSTACK", HiStack, hstackGain } };
    std::printf ("Build-up: THD %% over GAIN 0 to 10\n");
    for (const auto& a : amps)
        if (only < 0 || &a == &amps[only])
        for (float l : { -30.f, -20.f, -10.f })
        {
            std::printf ("%-9s %4.0f dBFS ", a.name, l);
            for (int g = 0; g <= 10; ++g) { Params p; p.amp = a.amp; p.b[stackLead] = a.name[3] == ' '; p.f[a.gain] = g / 10.0f; std::printf (" %5.1f", thd (p, l)); }
            std::printf ("\n");
        }
    const auto note = pluck (196.0, 2.3, -10);
    std::printf ("\nClarity (dB)      E3 third, hard   E3 soft   A2 third, hard\namp     gain     own    low       own       own    low    alias   hold (in %.1f)   cpu %%\n", fall (note));
    for (const auto& a : amps)
        if (only < 0 || &a == &amps[only])
        for (float g : { 0.3f, 0.5f, 0.7f, 1.0f })
        {
            Params p; p.amp = a.amp; p.b[stackLead] = a.name[3] == ' '; p.f[a.gain] = g;
            double o, l, o2, l2, o3, l3; clarity (p, -10, 164.8, o, l); clarity (p, -24, 164.8, o3, l3); clarity (p, -10, 110, o2, l2);
            const auto t0 = std::chrono::steady_clock::now(); const auto y = run (p, note);
            const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            std::printf ("%-8s %4.0f  %6.1f %6.1f    %6.1f    %6.1f %6.1f   %6.1f   %5.1f            %4.1f\n", a.name, g * 10, o, l, o3, o2, l2, alias (p, -10), fall (y), 100 * s / (note.size() / sr));
        }
    return 0;
}
