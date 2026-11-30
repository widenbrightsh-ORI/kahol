// Fits the level tables of the Dark Side amps (RAZOR, IRON, VELVET) so each sits at the loudness of STACK at its default settings.
// Input: dev/lab/demo.f32 when present, otherwise a synthetic plucked-string riff (power chords and single notes, mixed picking).
// Build: g++ -std=c++17 -O2 -DKAHOL_CALIBRATE dev/render/calib_darkside.cpp -o /tmp/calib && /tmp/calib
// Prints the compDb and sw1Db values to paste into kHiGain in Source/KaholDSP.h, then re-checks the result.
#define private public
#include "../../Source/KaholDSP.h"
#undef private
#include <cstdio>
#include <fstream>
#include <random>
using namespace kahol;

static std::vector<float> synthRiff (double sr)
{
    // Karplus-Strong strings. Each event: start time, MIDI notes, pick strength.
    struct Ev { double t; std::vector<int> notes; float vel; };
    std::vector<Ev> evs;
    const int roots[] = { 40, 40, 43, 45, 40, 38, 40, 47 };
    double t = 0.1;
    for (int bar = 0; bar < 4; ++bar)
        for (int k = 0; k < 8; ++k)
        {
            const float vel = (k % 2 == 0 ? 1.0f : 0.55f) * (bar == 3 ? 0.4f : 1.0f);
            if (bar == 2) evs.push_back ({ t, { 52 + (k * 5) % 12 }, vel * 0.9f });             // single-note line
            else evs.push_back ({ t, { roots[k], roots[k] + 7, roots[k] + 12 }, vel });          // power chords
            t += 0.25;
        }
    const size_t n = (size_t) ((t + 1.5) * sr);
    std::vector<float> out (n, 0.0f);
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    for (const auto& e : evs)
        for (int note : e.notes)
        {
            const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
            const int len = (int) (sr / f);
            std::vector<float> buf ((size_t) len);
            for (auto& v : buf) v = u (rng) * e.vel;
            const size_t start = (size_t) (e.t * sr), stop = std::min (n, start + (size_t) (0.6 * sr));
            float prev = 0; int i = 0;
            for (size_t s = start; s < stop; ++s)
            {
                const float cur = buf[(size_t) i];
                const float nxt = 0.996f * 0.5f * (cur + prev);
                prev = cur; buf[(size_t) i] = nxt;
                out[s] += cur;
                if (++i >= len) i = 0;
            }
        }
    float peak = 0; for (float v : out) peak = std::max (peak, std::fabs (v));
    const float g = fromDb (-8.0f) / peak;   // loudest strum at -8 dBFS, as Match input level sets it
    for (auto& v : out) v *= g;
    return out;
}

static std::vector<float> input;

static double levelDb (const Params& p)
{
    const size_t n = input.size();
    std::vector<float> mono (input), L (n), R (n);
    Rig rig; rig.prepare (48000, 1); rig.setParams (p);
    for (size_t i = 0; i < n; i += 256)
    {
        const int m = (int) std::min<size_t> (256, n - i);
        rig.processFront (mono.data() + i, m);
        rig.processBack (mono.data() + i, L.data() + i, R.data() + i, m);
    }
    double e = 0; size_t c = 0;
    for (size_t i = n / 8; i < n; ++i) { e += (double) L[i] * L[i]; ++c; }
    return 10.0 * std::log10 (e / (double) c + 1e-20);
}

static Params withAmp (int amp)
{
    Params p; p.amp = amp;
    p.b[springOn] = false;   // dry: the level of the amp only
    return p;
}

int main()
{
    std::ifstream f ("dev/lab/demo.f32", std::ios::binary | std::ios::ate);
    if (f) { input.resize ((size_t) f.tellg() / 4); f.seekg (0); f.read ((char*) input.data(), (std::streamsize) (input.size() * 4)); std::printf ("input: dev/lab/demo.f32\n"); }
    else { input = synthRiff (48000); std::printf ("input: synthetic riff (%.1f s)\n", input.size() / 48000.0); }

    const double target = levelDb (withAmp (Stack));
    std::printf ("target (STACK at defaults): %.2f dB\n", target);

    const int amps[4] = { Razor, Iron, Velvet, HiStack };
    const char* names[4] = { "RAZOR", "IRON", "VELVET", "HISTACK" };
    for (int k = 0; k < 4; ++k)
    {
        auto& c = Rig::kHiGain[k];
        for (auto& d : c.compDb) d = 0;
        c.sw1Db = 0;
        // tables with the first switch off, then its own correction
        float table[6];
        for (int i = 0; i < 6; ++i)
        {
            Params p = withAmp (amps[k]); p.f[c.gain] = i / 5.0f; p.b[c.sw1] = false;
            table[i] = (float) (target - levelDb (p));
        }
        for (int i = 0; i < 6; ++i) c.compDb[i] = table[i];
        double sw = 0;
        for (float g : { 0.3f, 0.5f, 0.7f })
        {
            Params off = withAmp (amps[k]); off.f[c.gain] = g; off.b[c.sw1] = false;
            Params on = off; on.b[c.sw1] = true;
            sw += levelDb (off) - levelDb (on);
        }
        c.sw1Db = (float) (sw / 3.0);
        std::printf ("%-7s compDb { %.2ff, %.2ff, %.2ff, %.2ff, %.2ff, %.2ff }, sw1Db %.2ff\n", names[k],
                     c.compDb[0], c.compDb[1], c.compDb[2], c.compDb[3], c.compDb[4], c.compDb[5], c.sw1Db);
    }

    std::printf ("\ncheck, dB against target (defaults, then GAIN 0 / 5 / 10 with defaults otherwise):\n");
    for (int k = 0; k < 4; ++k)
    {
        auto& c = Rig::kHiGain[k];
        std::printf ("%-7s default %+.2f", names[k], levelDb (withAmp (amps[k])) - target);
        for (float g : { 0.0f, 0.5f, 1.0f }) { Params p = withAmp (amps[k]); p.f[c.gain] = g; std::printf ("   g%.0f %+.2f", g * 10, levelDb (p) - target); }
        std::printf ("\n");
    }
    std::printf ("BLEND   default %+.2f   (the four side by side, faders at their defaults)\n", levelDb (withAmp (Blend)) - target);
    return 0;
}
